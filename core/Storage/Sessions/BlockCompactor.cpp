/*
 * Serial Studio
 * https://serial-studio.com/
 *
 * Copyright (C) 2020-2026 Alex Spataru
 *
 * This file is licensed under the Serial Studio Commercial License.
 *
 * For commercial terms, see LICENSES/LicenseRef-SerialStudio-Commercial.txt.
 *
 * SPDX-License-Identifier: LicenseRef-SerialStudio-Commercial
 */

#include "Sessions/BlockCompactor.h"

#include <algorithm>
#include <atomic>
#include <bit>
#include <chrono>
#include <cmath>
#include <limits>
#include <QJsonDocument>
#include <QJsonObject>
#include <QString>
#include <span>

#include "Core/DataModel/FrameKeys.h"
#include "Core/SSAssert.h"
#include "Sessions/StreamBlockCodec.h"

// The run-wide --session-storage override: -1 none, else bit 0 fold, bit 1 float32
static std::atomic<int> s_storageOverride{-1};

//--------------------------------------------------------------------------------------------------
// Command-line value
//--------------------------------------------------------------------------------------------------

/**
 * @brief Parses the `--session-storage` value. `plain` stands alone; any other text is a comma
 *        list of `fold` and `float32`, and one unknown or empty entry refuses the whole value so
 *        a typo never records in a layout the operator did not ask for.
 */
std::optional<Sessions::StorageOptions> Sessions::parseStorageOptions(QStringView text)
{
  const QString value = text.trimmed().toString().toLower();
  if (value.isEmpty())
    return std::nullopt;

  StorageOptions options;
  if (value == QLatin1String("plain"))
    return options;

  const auto tokens = value.split(QLatin1Char(','));
  for (const auto& token : tokens) {
    const QString name = token.trimmed();
    const bool fold    = name == QLatin1String("fold");
    const bool narrow  = name == QLatin1String("float32");
    if (!fold && !narrow)
      return std::nullopt;

    options.foldRepeats    = options.foldRepeats || fold;
    options.float32Samples = options.float32Samples || narrow;
  }

  return options;
}

/**
 * @brief The `--session-storage` override, or nothing when the project decides.
 */
std::optional<Sessions::StorageOptions> Sessions::storageOverride()
{
  const int packed = s_storageOverride.load(std::memory_order_relaxed);
  if (packed < 0)
    return std::nullopt;

  StorageOptions options;
  options.foldRepeats    = (packed & 1) != 0;
  options.float32Samples = (packed & 2) != 0;
  return options;
}

/**
 * @brief Sets or clears the run-wide override. An atomic because the recorder's worker reads it
 *        on its own thread when a session opens.
 */
void Sessions::setStorageOverride(const std::optional<StorageOptions>& options)
{
  int packed = -1;
  if (options)
    packed = (options->foldRepeats ? 1 : 0) | (options->float32Samples ? 2 : 0);

  s_storageOverride.store(packed, std::memory_order_relaxed);
}

/**
 * @brief Resolves a new session's options: the override wins in both directions, so a launcher
 *        can force the layout on for a project that has it off and off for one that has it on.
 */
Sessions::StorageOptions Sessions::resolveStorageOptions(const QByteArray& projectSnapshot)
{
  if (const auto forced = storageOverride())
    return *forced;

  StorageOptions options;
  if (projectSnapshot.isEmpty())
    return options;

  const auto project     = QJsonDocument::fromJson(projectSnapshot).object();
  options.foldRepeats    = project.value(Keys::SessionFoldRepeats).toBool(false);
  options.float32Samples = project.value(Keys::SessionFloat32Samples).toBool(false);
  return options;
}

//--------------------------------------------------------------------------------------------------
// Row encoding
//--------------------------------------------------------------------------------------------------

/**
 * @brief Whether the first @p used entries of @p values share one bit pattern. Compared as bits so
 *        NaN equals NaN and -0 differs from +0: a folded row must decode to the exact samples.
 */
static bool sameBits(const std::vector<double>& values, std::size_t used)
{
  if (values.size() < used || used == 0)
    return false;

  const auto first = std::bit_cast<quint64>(values[0]);
  for (std::size_t i = 1; i < used; ++i)
    if (std::bit_cast<quint64>(values[i]) != first)
      return false;

  return true;
}

/**
 * @brief Whether the first @p used entries of @p strings are the same text.
 */
static bool sameText(const std::vector<QString>& strings, std::size_t used)
{
  if (strings.size() < used || used == 0)
    return false;

  for (std::size_t i = 1; i < used; ++i)
    if (strings[i] != strings[0])
      return false;

  return true;
}

/**
 * @brief The numeric flag every sample of @p column shares: 1, 0, or -1 when they differ. The
 *        stored flag is one per row and readers apply it to every sample, so a row may only ever
 *        hold samples that agree.
 */
static qint8 sharedNumericFlag(const DataModel::BlockColumn& column, qsizetype samples)
{
  if (samples <= 0)
    return -1;

  if (!column.numeric.empty() && column.numeric.size() < static_cast<std::size_t>(samples))
    return -1;

  const bool first = DataModel::sample_is_numeric(column, 0);
  for (qsizetype i = 1; i < samples; ++i)
    if (DataModel::sample_is_numeric(column, i) != first)
      return -1;

  return first ? 1 : 0;
}

/**
 * @brief Whether every sample of @p column is identical in value, pre-transform twin, both texts
 *        and numeric flag. Text is compared too: a dataset whose text changes while its number
 *        does not must keep every text.
 */
static bool columnIsConstant(const DataModel::BlockColumn& column, qsizetype samples)
{
  const auto used = static_cast<std::size_t>(samples);
  if (!sameBits(column.values, used))
    return false;

  if (column.hasRaw && !sameBits(column.rawValues, used))
    return false;

  if (!column.hasText)
    return true;

  if (!sameText(column.text, used) || sharedNumericFlag(column, samples) < 0)
    return false;

  return !column.hasRaw || sameText(column.rawText, used);
}

/**
 * @brief Whether every finite sample fits the float32 range. One that does not keeps the whole
 *        row at full width: narrowing it would store an infinity the source never produced.
 */
static bool fitsFloat32(std::span<const double> values)
{
  constexpr double kLimit = static_cast<double>(std::numeric_limits<float>::max());
  for (const double value : values)
    if (std::isfinite(value) && std::abs(value) > kLimit)
      return false;

  return true;
}

/**
 * @brief Whether every array @p column declares holds at least @p used samples, which is what the
 *        encoder reads. An absent numeric array means every sample is numeric.
 */
static bool columnReadable(const DataModel::BlockColumn& column, std::size_t used)
{
  if (column.values.size() < used || (column.hasRaw && column.rawValues.size() < used))
    return false;

  if (column.hasText && column.text.size() < used)
    return false;

  if (!column.numeric.empty() && column.numeric.size() < used)
    return false;

  return !(column.hasText && column.hasRaw) || column.rawText.size() >= used;
}

/**
 * @brief Picks the row layout: folded for a constant run on an irregular block, float32 for a
 *        dense numeric column that fits, plain for everything else.
 */
static int chooseEncoding(const DataModel::DataBlock& block,
                          const DataModel::BlockColumn& column,
                          const Sessions::StorageOptions& options)
{
  const bool uniform = DataModel::uniform_grid(block);
  if (options.foldRepeats && !uniform && block.samples >= 2
      && columnIsConstant(column, block.samples))
    return Sessions::kEncodingFolded;

  if (!options.float32Samples || !uniform || column.hasText || column.hasRaw)
    return Sessions::kEncodingPlain;

  const std::span<const double> values(column.values.data(),
                                       static_cast<std::size_t>(block.samples));
  return fitsFloat32(values) ? Sessions::kEncodingFloat32 : Sessions::kEncodingPlain;
}

/**
 * @brief Fills the row's aggregates from the values it will decode to: a float32 row uses the
 *        narrowed samples, so a report and a decode of the same row agree.
 */
static void accumulateRow(std::span<const double> values, bool narrowed, Sessions::EncodedRow& row)
{
  for (const double sample : values) {
    const double value = narrowed ? static_cast<double>(static_cast<float>(sample)) : sample;
    if (!std::isfinite(value))
      continue;

    row.minValue  = row.finiteCount == 0 ? value : std::min(row.minValue, value);
    row.maxValue  = row.finiteCount == 0 ? value : std::max(row.maxValue, value);
    row.sumValue += value;
    ++row.finiteCount;
  }
}

/**
 * @brief Encodes @p column of @p block as one row. A folded row is the plain packers applied to
 *        its first sample alone, so the two layouts share every byte rule.
 */
Sessions::EncodedRow Sessions::encodeBlockRow(const DataModel::DataBlock& block,
                                              const DataModel::BlockColumn& column,
                                              const StorageOptions& options)
{
  SS_ASSERT(block.samples > 0, return EncodedRow{});

  const auto used = static_cast<std::size_t>(block.samples);
  SS_ASSERT(columnReadable(column, used), return EncodedRow{});

  const std::span<const double> values(column.values.data(), used);

  EncodedRow row;
  row.encoding = chooseEncoding(block, column, options);

  if (column.hasText)
    for (qsizetype i = 0; i < block.samples && row.numeric; ++i)
      row.numeric = DataModel::sample_is_numeric(column, i);

  const std::size_t stored = row.encoding == kEncodingFolded ? 1 : used;
  if (row.encoding == kEncodingFloat32)
    row.values = packStreamSamplesFloat32(values);
  else
    row.values = packStreamSamples({column.values.data(), stored});

  if (column.hasRaw)
    row.rawValues = packStreamSamples({column.rawValues.data(), stored});

  if (column.hasText)
    row.texts = packStreamText({column.text.data(), stored});

  if (column.hasText && column.hasRaw)
    row.rawTexts = packStreamText({column.rawText.data(), stored});

  accumulateRow(values, row.encoding == kEncodingFloat32, row);
  return row;
}

//--------------------------------------------------------------------------------------------------
// Merge rules
//--------------------------------------------------------------------------------------------------

/**
 * @brief Whether @p block may take part in a merge at all: irregular, within the cap, and with
 *        every array it declares actually holding its samples. Anything else is written as it is.
 */
static bool mergeable(const DataModel::DataBlock& block)
{
  if (DataModel::uniform_grid(block) || block.samples <= 0)
    return false;

  if (block.samples > Sessions::kMergedBlockSampleCap)
    return false;

  const auto used = static_cast<std::size_t>(block.samples);
  if (block.times.size() < used)
    return false;

  for (const auto& column : block.columns)
    if (!columnReadable(column, used) || (column.hasText && column.numeric.size() < used))
      return false;

  return true;
}

/**
 * @brief Whether two blocks carry the same datasets in the same shape under one structure.
 */
static bool layoutMatches(const DataModel::DataBlock& a, const DataModel::DataBlock& b)
{
  if (a.structureGeneration != b.structureGeneration || a.columns.size() != b.columns.size())
    return false;

  for (std::size_t c = 0; c < a.columns.size(); ++c) {
    const auto& left  = a.columns[c];
    const auto& right = b.columns[c];
    if (left.uniqueId != right.uniqueId || left.hasText != right.hasText
        || left.hasRaw != right.hasRaw)
      return false;
  }

  return true;
}

/**
 * @brief Whether @p block may join the open block @p current: same layout, room under the cap,
 *        not earlier than the open block's last sample (readers assume a row's offsets never go
 *        backwards), and every column's numeric flag equal to the open block's.
 */
static bool joins(const DataModel::DataBlock& current,
                  const std::vector<qint8>& flags,
                  const DataModel::DataBlock& block)
{
  SS_ASSERT(current.samples > 0, return false);
  SS_ASSERT(current.times.size() >= static_cast<std::size_t>(current.samples), return false);

  if (!mergeable(block) || !layoutMatches(current, block))
    return false;

  if (current.samples + block.samples > Sessions::kMergedBlockSampleCap)
    return false;

  const qint64 delta =
    std::chrono::duration_cast<std::chrono::nanoseconds>(block.t0 - current.t0).count();
  const qint64 last = current.times[static_cast<std::size_t>(current.samples - 1)];
  if (delta + block.times[0] < last)
    return false;

  if (flags.size() != block.columns.size())
    return false;

  for (std::size_t c = 0; c < block.columns.size(); ++c)
    if (flags[c] < 0 || sharedNumericFlag(block.columns[c], block.samples) != flags[c])
      return false;

  return true;
}

/**
 * @brief Reserves the merge cap on every array of @p block, so a drain's appends grow each column
 *        once instead of once per joining block.
 */
static void reserveForMerge(DataModel::DataBlock& block)
{
  const auto room = static_cast<std::size_t>(Sessions::kMergedBlockSampleCap);
  block.times.reserve(room);
  for (auto& column : block.columns) {
    column.values.reserve(room);
    if (column.hasText) {
      column.text.reserve(room);
      column.numeric.reserve(room);
    }

    if (column.hasRaw)
      column.rawValues.reserve(room);

    if (column.hasRaw && column.hasText)
      column.rawText.reserve(room);
  }
}

/**
 * @brief Appends the first @p used samples of @p src to @p dst, array by array.
 */
static void appendColumn(DataModel::BlockColumn& dst,
                         const DataModel::BlockColumn& src,
                         std::ptrdiff_t used)
{
  SS_ASSERT(used > 0, return);
  SS_ASSERT(src.values.size() >= static_cast<std::size_t>(used), return);

  dst.values.insert(dst.values.end(), src.values.begin(), src.values.begin() + used);
  if (src.hasText) {
    dst.text.insert(dst.text.end(), src.text.begin(), src.text.begin() + used);
    dst.numeric.insert(dst.numeric.end(), src.numeric.begin(), src.numeric.begin() + used);
  }

  if (src.hasRaw)
    dst.rawValues.insert(dst.rawValues.end(), src.rawValues.begin(), src.rawValues.begin() + used);

  if (src.hasRaw && src.hasText)
    dst.rawText.insert(dst.rawText.end(), src.rawText.begin(), src.rawText.begin() + used);
}

//--------------------------------------------------------------------------------------------------
// BlockCompactor
//--------------------------------------------------------------------------------------------------

/**
 * @brief Starts with no open block; one entry per source is created on demand within a drain.
 */
Sessions::BlockCompactor::BlockCompactor() : m_open() {}

/**
 * @brief Returns the blocks to write for one drain, in per-source order: dense and unmergeable
 *        blocks unchanged, slow blocks merged up to the cap. Every open block is closed before
 *        returning, so nothing outlives the drain's transaction.
 */
std::vector<DataModel::DataBlockPtr> Sessions::BlockCompactor::compact(
  const std::vector<DataModel::DataBlockPtr>& items)
{
  SS_ASSERT(m_open.empty(), m_open.clear());

  std::vector<DataModel::DataBlockPtr> out;
  out.reserve(items.size());

  for (const auto& item : items) {
    if (!item || item->samples <= 0)
      continue;

    OpenBlock* entry = findOpen(item->sourceId);
    const bool held  = entry != nullptr && entry->first != nullptr;
    if (held && joins(entry->merged ? *entry->merged : *entry->first, entry->flags, *item)) {
      append(*entry, *item);
      continue;
    }

    if (held)
      close(*entry, out);

    if (mergeable(*item))
      open(item);
    else
      out.push_back(item);
  }

  for (auto& entry : m_open)
    close(entry, out);

  m_open.clear();
  SS_ASSERT_LOG(out.size() <= items.size());
  return out;
}

/**
 * @brief Returns @p sourceId's entry for this drain, or null when it has none yet.
 */
Sessions::BlockCompactor::OpenBlock* Sessions::BlockCompactor::findOpen(int sourceId)
{
  for (auto& entry : m_open)
    if (entry.sourceId == sourceId)
      return &entry;

  return nullptr;
}

/**
 * @brief Holds @p block as its source's open block without copying it: the copy is made only if a
 *        second block joins, so a source that publishes once per drain costs nothing extra.
 */
void Sessions::BlockCompactor::open(const DataModel::DataBlockPtr& block)
{
  SS_ASSERT(block != nullptr, return);
  SS_ASSERT(block->samples > 0, return);

  OpenBlock* entry = findOpen(block->sourceId);
  if (!entry)
    entry = &m_open.emplace_back();

  entry->sourceId = block->sourceId;
  entry->first    = block;
  entry->merged.reset();
  entry->flags.clear();
  entry->flags.reserve(block->columns.size());
  for (const auto& column : block->columns)
    entry->flags.push_back(sharedNumericFlag(column, block->samples));
}

/**
 * @brief Appends @p block to the open block, rebasing its offsets onto the open block's t0 with
 *        integer arithmetic on the stamps the pipeline gave it: source owns time.
 */
void Sessions::BlockCompactor::append(OpenBlock& entry, const DataModel::DataBlock& block)
{
  SS_ASSERT(entry.first != nullptr, return);
  SS_ASSERT(block.samples > 0, return);

  if (!entry.merged) {
    entry.merged = DataModel::clone_block_trimmed(*entry.first);
    reserveForMerge(*entry.merged);
  }

  auto& into = *entry.merged;
  SS_ASSERT(into.columns.size() == block.columns.size(), return);

  const qint64 delta =
    std::chrono::duration_cast<std::chrono::nanoseconds>(block.t0 - into.t0).count();

  for (qsizetype i = 0; i < block.samples; ++i)
    into.times.push_back(delta + block.times[static_cast<std::size_t>(i)]);

  const auto used = static_cast<std::ptrdiff_t>(block.samples);
  for (std::size_t c = 0; c < into.columns.size(); ++c)
    appendColumn(into.columns[c], block.columns[c], used);

  into.samples += block.samples;
}

/**
 * @brief Hands the entry's block to @p out and empties the entry; a no-op on an empty entry.
 */
void Sessions::BlockCompactor::close(OpenBlock& entry, std::vector<DataModel::DataBlockPtr>& out)
{
  if (!entry.first)
    return;

  if (entry.merged)
    out.push_back(entry.merged);
  else
    out.push_back(entry.first);

  entry.first.reset();
  entry.merged.reset();
  entry.flags.clear();
}
