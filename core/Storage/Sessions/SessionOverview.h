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

#pragma once

#include <algorithm>
#include <cmath>
#include <functional>
#include <limits>
#include <memory>
#include <QList>
#include <QPointF>
#include <QSqlDatabase>
#include <QSqlError>
#include <QSqlQuery>
#include <QString>
#include <span>
#include <vector>

#include "Sessions/BlockReader.h"

namespace Sessions {

inline constexpr int kMaxOverviewColumns     = 4096;
inline constexpr int kMaxOverviewBlocks      = 500'000;
inline constexpr int kMaxOverviewEvents      = 10'000;
inline constexpr int kMaxOverviewDatasets    = 4096;
inline constexpr int kMaxEdgeDecodes         = 8;
inline constexpr qint64 kMaxWindowSamples    = 1 << 20;
inline constexpr qint64 kOverviewGapFactor   = 8;
inline constexpr double kOverviewNsPerSecond = 1e9;

/**
 * @brief Why an overview request has nothing to show (spec 0147).
 */
enum class OverviewStatus : int {
  Ok           = 0,
  NotOpen      = 1,
  LegacyFormat = 2,
  NoData       = 3,
  Damaged      = 4,
  BadRequest   = 5,
};

/**
 * @brief The stored name of an overview status, for the API and the view's message lookup.
 */
[[nodiscard]] constexpr const char* overviewStatusName(OverviewStatus status) noexcept
{
  constexpr const char* kNames[6] = {
    "ok", "not-open", "legacy-format", "no-data", "damaged", "bad-request"};
  const int index = static_cast<int>(status);
  return (index >= 0 && index < 6) ? kNames[index] : "bad-request";
}

/**
 * @brief What the file already stores about one block of one dataset: its time span and the
 *        minimum, maximum, sum and count of its finite samples. The overview is drawn from
 *        these; the sample blobs are read only below block resolution.
 */
struct BlockSummary {
  qint64 t0Ns;
  qint64 tEndNs;
  double minValue;
  double maxValue;
  double sumValue;
  qint64 count;
};

/**
 * @brief Every block summary of one dataset of one session, in time order. @c intervalNs is the
 *        mean spacing of samples inside a block (0 when no block holds two), which is what a
 *        gap is measured against; @c maxSpanNs bounds a window query on its early side.
 */
struct DatasetSummary {
  OverviewStatus status = OverviewStatus::NotOpen;
  qint64 samples        = 0;
  qint64 intervalNs     = 0;
  qint64 maxSpanNs      = 0;
  int mergeFactor       = 1;
  std::vector<BlockSummary> blocks;

  [[nodiscard]] qint64 firstNs() const noexcept { return blocks.empty() ? 0 : blocks.front().t0Ns; }

  [[nodiscard]] qint64 lastNs() const noexcept { return blocks.empty() ? 0 : blocks.back().tEndNs; }
};

/**
 * @brief A loaded summary, shared read-only between the worker that built it and the view.
 */
using DatasetSummaryPtr = std::shared_ptr<const DatasetSummary>;

/**
 * @brief One column of a reduced trace. @c min above @c max means nothing was drawn in it;
 *        @c count holds the samples attributed to it, which is zero for a column a longer block
 *        only passes through. @c firstNs and @c lastNs are data times, -1 when empty, and
 *        @c stepNs the longest sample spacing inside a block drawn here (0 when unknown).
 */
struct OverviewColumn {
  qint64 tNs;
  qint64 firstNs;
  qint64 lastNs;
  qint64 stepNs;
  double min;
  double max;
  double sum;
  qint64 count;

  [[nodiscard]] bool empty() const noexcept { return firstNs < 0; }
};

/**
 * @brief One decoded finite sample.
 */
struct OverviewSample {
  qint64 tNs;
  double value;
};

/**
 * @brief The decoded samples of a time window, in time order.
 */
using SampleWindow = std::vector<OverviewSample>;

/**
 * @brief A read-only run of decoded samples: a whole window or the part of one in view.
 */
using SampleSpan = std::span<const OverviewSample>;

/**
 * @brief A decoded window, shared read-only between the worker and the view.
 */
using SampleWindowPtr = std::shared_ptr<const SampleWindow>;

/**
 * @brief Minimum, maximum, mean and count of the samples in a time range. @c count is -1 when
 *        the range could not be read.
 */
struct RangeStatistics {
  qint64 count;
  double min;
  double max;
  double mean;
};

/**
 * @brief Reads the finite samples of a time window, inclusive on both ends. Returns false when
 *        the window cannot be read, which a caller reports and never treats as empty.
 */
using SampleSource = std::function<bool(qint64 fromNs, qint64 toNs, SampleWindow& out)>;

/**
 * @brief One dataset a session holds, as the view lists it.
 */
struct OutlineDataset {
  int uniqueId;
  QString title;
  QString group;
  QString units;
  QString sourceTitle;
};

/**
 * @brief One loss record on the session's time base (spec 0144).
 */
struct LossEvent {
  qint64 noticedNs;
  QString site;
  QString unit;
  qint64 amount;
};

/**
 * @brief What the view needs before any trace is chosen: the session's time span, its numeric
 *        datasets, and the marks and loss records on its time axis.
 */
struct SessionOutline {
  OverviewStatus status = OverviewStatus::NotOpen;
  int sessionId         = -1;
  qint64 firstNs        = 0;
  qint64 lastNs         = 0;
  QString startedAt;
  std::vector<OutlineDataset> datasets;
  std::vector<SessionMark> marks;
  std::vector<LossEvent> losses;
};

//--------------------------------------------------------------------------------------------------
// Reading the file
//--------------------------------------------------------------------------------------------------

/**
 * @brief Whether @p sessionId's samples sit in a pre-block table, which stores no summaries.
 */
[[nodiscard]] inline bool sessionHasLegacyRows(const QSqlDatabase& db, int sessionId)
{
  for (const auto* table : {"readings", "stream_blocks"}) {
    if (!archiveHasTable(db, QLatin1String(table)))
      continue;

    QSqlQuery q(db);
    q.prepare(
      QStringLiteral("SELECT 1 FROM %1 WHERE session_id = ? LIMIT 1").arg(QLatin1String(table)));
    q.addBindValue(sessionId);
    if (q.exec() && q.next())
      return true;
  }

  return false;
}

/**
 * @brief Why a session cannot be summarised, or Ok. The summary columns are probed: a `blocks`
 *        table without them is as unreadable here as a session with no blocks at all.
 */
[[nodiscard]] inline OverviewStatus sessionOverviewStatus(const QSqlDatabase& db, int sessionId)
{
  if (!db.isOpen() || sessionId < 0)
    return OverviewStatus::NotOpen;

  if (!sessionUsesBlocks(db, sessionId))
    return sessionHasLegacyRows(db, sessionId) ? OverviewStatus::LegacyFormat
                                               : OverviewStatus::NoData;

  const bool summarised =
    archiveHasColumn(db, QStringLiteral("blocks"), QStringLiteral("finite_count"))
    && archiveHasColumn(db, QStringLiteral("blocks"), QStringLiteral("t_end_ns"));
  return summarised ? OverviewStatus::Ok : OverviewStatus::LegacyFormat;
}

/**
 * @brief Folds @p next into @p into: two summaries become the summary of both.
 */
inline void mergeBlockSummary(BlockSummary& into, const BlockSummary& next) noexcept
{
  into.tEndNs    = std::max(into.tEndNs, next.tEndNs);
  into.minValue  = std::min(into.minValue, next.minValue);
  into.maxValue  = std::max(into.maxValue, next.maxValue);
  into.sumValue += next.sumValue;
  into.count    += next.count;
}

/**
 * @brief Whether @p next may be folded into @p open when a long session is thinned: never across
 *        a hole, which is a pause longer than eight sample intervals of the open summary.
 */
[[nodiscard]] inline bool blocksAdjoin(const BlockSummary& open, const BlockSummary& next) noexcept
{
  if (open.count < 2)
    return true;

  const qint64 interval = (open.tEndNs - open.t0Ns) / (open.count - 1);
  return (next.t0Ns - open.tEndNs) <= kOverviewGapFactor * std::max<qint64>(interval, 1);
}

/**
 * @brief Loads the block summaries of one numeric dataset in time order. A session with more
 *        blocks than the budget is thinned exactly: consecutive summaries are merged, so the
 *        minimum, maximum, sum and count of every stretch stay those of its samples.
 */
[[nodiscard]] inline DatasetSummary loadDatasetSummary(const QSqlDatabase& db,
                                                       int sessionId,
                                                       int uniqueId,
                                                       int budget = kMaxOverviewBlocks)
{
  DatasetSummary out;
  out.status = sessionOverviewStatus(db, sessionId);
  if (out.status != OverviewStatus::Ok)
    return out;

  QSqlQuery count(db);
  count.prepare(
    QStringLiteral("SELECT COUNT(*) FROM blocks WHERE session_id = ? AND unique_id = ?"));
  count.addBindValue(sessionId);
  count.addBindValue(uniqueId);
  const qint64 rows  = (count.exec() && count.next()) ? count.value(0).toLongLong() : 0;
  const qint64 limit = std::max(1, budget);
  out.mergeFactor    = static_cast<int>(std::max<qint64>(1, (rows + limit - 1) / limit));

  QSqlQuery q(db);
  q.setForwardOnly(true);
  q.prepare(QStringLiteral("SELECT t0_ns, t_end_ns, min_value, max_value, sum_value, finite_count "
                           "FROM blocks WHERE session_id = ? AND unique_id = ? AND is_numeric = 1 "
                           "AND finite_count > 0 ORDER BY t0_ns, block_id"));
  q.addBindValue(sessionId);
  q.addBindValue(uniqueId);
  if (!q.exec()) {
    qWarning() << "[Sessions] overview summary query failed:" << q.lastError().text();
    out.status = OverviewStatus::Damaged;
    return out;
  }

  qint64 spanSum = 0;
  qint64 steps   = 0;
  int merged     = 0;
  out.blocks.reserve(static_cast<std::size_t>(std::min(rows, limit)));
  while (q.next()) {
    const BlockSummary row{q.value(0).toLongLong(),
                           std::max(q.value(0).toLongLong(), q.value(1).toLongLong()),
                           SerialStudio::toDouble(q.value(2)),
                           SerialStudio::toDouble(q.value(3)),
                           SerialStudio::toDouble(q.value(4)),
                           q.value(5).toLongLong()};
    spanSum       += row.tEndNs - row.t0Ns;
    steps         += row.count - 1;
    out.samples   += row.count;
    out.maxSpanNs  = std::max(out.maxSpanNs, row.tEndNs - row.t0Ns);

    const bool fold =
      merged > 0 && merged < out.mergeFactor && blocksAdjoin(out.blocks.back(), row);
    if (fold)
      mergeBlockSummary(out.blocks.back(), row);
    else
      out.blocks.push_back(row);

    merged = fold ? merged + 1 : 1;
  }

  if (out.blocks.empty()) {
    out.status = OverviewStatus::NoData;
    return out;
  }

  const qint64 between = static_cast<qint64>(out.blocks.size()) - 1;
  if (steps > 0)
    out.intervalNs = spanSum / steps;
  else if (between > 0)
    out.intervalNs = (out.lastNs() - out.firstNs()) / between;

  return out;
}

/**
 * @brief Decodes the finite samples of one dataset between @p fromNs and @p toNs, inclusive.
 *        @p columns is blockColumns(db) and @p maxSpanNs the dataset's longest block: the block
 *        start is bounded on both sides, since a one-sided bound scans half the dataset's index.
 */
[[nodiscard]] inline bool decodeSampleWindow(const QSqlDatabase& db,
                                             const QString& columns,
                                             int sessionId,
                                             int uniqueId,
                                             qint64 fromNs,
                                             qint64 toNs,
                                             qint64 maxSpanNs,
                                             SampleWindow& out)
{
  if (!db.isOpen() || toNs < fromNs || maxSpanNs < 0)
    return false;

  QSqlQuery q(db);
  q.setForwardOnly(true);
  q.prepare(blockWindowSql(columns));
  q.addBindValue(sessionId);
  q.addBindValue(uniqueId);
  q.addBindValue(fromNs - maxSpanNs);
  q.addBindValue(toNs);
  q.addBindValue(fromNs);
  if (!q.exec())
    return false;

  std::vector<ReadingRow> rows;
  while (q.next()) {
    rows.clear();
    if (!decodeBlockRow(q, rows))
      return false;

    for (const auto& row : rows) {
      const bool wanted = row.isNumeric && row.timestampNs >= fromNs && row.timestampNs <= toNs;
      if (wanted && std::isfinite(row.finalNumeric))
        out.push_back({row.timestampNs, row.finalNumeric});
    }

    if (static_cast<qint64>(out.size()) > kMaxWindowSamples)
      return false;
  }

  return true;
}

/**
 * @brief The numeric datasets of a session, in the order the project listed them.
 */
[[nodiscard]] inline std::vector<OutlineDataset> sessionNumericDatasets(const QSqlDatabase& db,
                                                                        int sessionId)
{
  std::vector<OutlineDataset> datasets;
  QSqlQuery q(db);
  q.prepare(QStringLiteral("SELECT unique_id, title, group_title, units, source_title "
                           "FROM columns WHERE session_id = ? ORDER BY column_id LIMIT %1")
              .arg(kMaxOverviewDatasets));
  q.addBindValue(sessionId);
  if (!q.exec())
    return datasets;

  QSqlQuery numeric(db);
  numeric.prepare(QStringLiteral("SELECT is_numeric FROM blocks WHERE session_id = ? AND "
                                 "unique_id = ? ORDER BY t0_ns LIMIT 1"));
  while (q.next()) {
    numeric.bindValue(0, sessionId);
    numeric.bindValue(1, q.value(0).toInt());
    if (!numeric.exec() || !numeric.next() || numeric.value(0).toInt() == 0)
      continue;

    datasets.push_back({q.value(0).toInt(),
                        q.value(1).toString(),
                        q.value(2).toString(),
                        q.value(3).toString(),
                        q.value(4).toString()});
  }

  return datasets;
}

/**
 * @brief The loss records of a session in time order, behind the table probe (spec 0144).
 */
[[nodiscard]] inline std::vector<LossEvent> sessionLossEvents(const QSqlDatabase& db, int sessionId)
{
  std::vector<LossEvent> events;
  if (!archiveHasTable(db, QStringLiteral("session_losses")))
    return events;

  QSqlQuery q(db);
  q.prepare(QStringLiteral("SELECT noticed_ns, site, unit, amount FROM session_losses "
                           "WHERE session_id = ? ORDER BY noticed_ns LIMIT %1")
              .arg(kMaxOverviewEvents));
  q.addBindValue(sessionId);
  if (!q.exec())
    return events;

  while (q.next())
    events.push_back({q.value(0).toLongLong(),
                      q.value(1).toString(),
                      q.value(2).toString(),
                      q.value(3).toLongLong()});

  return events;
}

/**
 * @brief Loads a session's outline. A session in a pre-block format is refused by status, so
 *        the view can say it must be opened with the replay.
 */
[[nodiscard]] inline SessionOutline loadSessionOutline(const QSqlDatabase& db, int sessionId)
{
  SessionOutline out;
  out.sessionId = sessionId;
  out.status    = sessionOverviewStatus(db, sessionId);
  if (out.status != OverviewStatus::Ok)
    return out;

  QSqlQuery span(db);
  span.prepare(QStringLiteral("SELECT MIN(t0_ns), MAX(t_end_ns) FROM blocks WHERE session_id = ?"));
  span.addBindValue(sessionId);
  if (!span.exec() || !span.next() || span.value(0).isNull()) {
    out.status = OverviewStatus::NoData;
    return out;
  }

  out.firstNs = span.value(0).toLongLong();
  out.lastNs  = std::max(out.firstNs, span.value(1).toLongLong());

  QSqlQuery started(db);
  started.prepare(QStringLiteral("SELECT started_at FROM sessions WHERE session_id = ?"));
  started.addBindValue(sessionId);
  if (started.exec() && started.next())
    out.startedAt = started.value(0).toString();

  out.datasets = sessionNumericDatasets(db, sessionId);
  out.marks    = sessionMarks(db, sessionId);
  out.losses   = sessionLossEvents(db, sessionId);
  if (out.datasets.empty())
    out.status = OverviewStatus::NoData;

  return out;
}

//--------------------------------------------------------------------------------------------------
// Reduction to columns
//--------------------------------------------------------------------------------------------------

/**
 * @brief The index range [first, last) of the summaries that touch [@p fromNs, @p toNs].
 */
[[nodiscard]] inline std::pair<std::size_t, std::size_t> blocksTouching(
  const std::vector<BlockSummary>& blocks, qint64 fromNs, qint64 toNs) noexcept
{
  const auto byStart = [](qint64 t, const BlockSummary& b) {
    return t < b.t0Ns;
  };
  auto first      = std::upper_bound(blocks.begin(), blocks.end(), fromNs, byStart);
  const auto last = std::upper_bound(first, blocks.end(), toNs, byStart);
  for (int back = 0; back < 64 && first != blocks.begin(); ++back) {
    if ((first - 1)->tEndNs < fromNs)
      break;

    --first;
  }

  return {static_cast<std::size_t>(first - blocks.begin()),
          static_cast<std::size_t>(last - blocks.begin())};
}

/**
 * @brief The range to decode for a view of [@p fromNs, @p toNs]: the view widened to the block
 *        before it and the block after it, so a view between two samples still has one on each
 *        side to draw the line from.
 */
[[nodiscard]] inline std::pair<qint64, qint64> overviewReachNs(const DatasetSummary& summary,
                                                               qint64 fromNs,
                                                               qint64 toNs) noexcept
{
  const auto& blocks       = summary.blocks;
  const auto [first, last] = blocksTouching(blocks, fromNs, toNs);
  const qint64 lo          = first > 0 ? blocks[first - 1].t0Ns : fromNs;
  const qint64 hi          = last < blocks.size() ? blocks[last].tEndNs : toNs;
  return {std::min(lo, fromNs), std::max(hi, toNs)};
}

/**
 * @brief @p columns empty columns over [@p fromNs, @p toNs).
 */
[[nodiscard]] inline std::vector<OverviewColumn> makeOverviewColumns(qint64 fromNs,
                                                                     qint64 toNs,
                                                                     int columns)
{
  std::vector<OverviewColumn> out;
  if (toNs <= fromNs || columns < 1 || columns > kMaxOverviewColumns)
    return out;

  const double width = static_cast<double>(toNs - fromNs) / columns;
  const double inf   = std::numeric_limits<double>::infinity();
  out.reserve(static_cast<std::size_t>(columns));
  for (int i = 0; i < columns; ++i)
    out.push_back({fromNs + static_cast<qint64>(i * width), -1, -1, 0, inf, -inf, 0.0, 0});

  return out;
}

/**
 * @brief The column a time falls in, clamped to the grid.
 */
[[nodiscard]] inline std::size_t overviewColumnOf(const std::vector<OverviewColumn>& columns,
                                                  qint64 fromNs,
                                                  qint64 toNs,
                                                  qint64 tNs) noexcept
{
  const double width = static_cast<double>(toNs - fromNs) / static_cast<double>(columns.size());
  const double slot  = std::floor(static_cast<double>(tNs - fromNs) / width);
  const double last  = static_cast<double>(columns.size() - 1);
  return static_cast<std::size_t>(std::clamp(slot, 0.0, last));
}

/**
 * @brief Widens a column's data-time span to include [@p firstNs, @p lastNs].
 */
inline void touchOverviewColumn(OverviewColumn& column, qint64 firstNs, qint64 lastNs) noexcept
{
  column.firstNs = column.empty() ? firstNs : std::min(column.firstNs, firstNs);
  column.lastNs  = std::max(column.lastNs, lastNs);
}

/**
 * @brief Adds one sample to the column its time falls in. A sample outside the grid is dropped.
 */
inline void addSampleToColumns(std::vector<OverviewColumn>& columns,
                               qint64 fromNs,
                               qint64 toNs,
                               const OverviewSample& sample) noexcept
{
  if (columns.empty() || sample.tNs < fromNs || sample.tNs > toNs)
    return;

  auto& column  = columns[overviewColumnOf(columns, fromNs, toNs, sample.tNs)];
  column.min    = std::min(column.min, sample.value);
  column.max    = std::max(column.max, sample.value);
  column.sum   += sample.value;
  column.count += 1;
  touchOverviewColumn(column, sample.tNs, sample.tNs);
}

/**
 * @brief Adds one block summary. Its samples are counted in the column it starts in; a block
 *        longer than a column also draws its range in every column it passes through, so a
 *        slow or thinned dataset shows no holes it does not have.
 */
inline void addBlockToColumns(std::vector<OverviewColumn>& columns,
                              qint64 fromNs,
                              qint64 toNs,
                              const BlockSummary& block) noexcept
{
  if (columns.empty() || block.count <= 0 || block.tEndNs < fromNs || block.t0Ns > toNs)
    return;

  const qint64 startNs    = std::max(block.t0Ns, fromNs);
  const qint64 endNs      = std::min(block.tEndNs, toNs);
  const qint64 widthNs    = (toNs - fromNs) / static_cast<qint64>(columns.size());
  const bool spread       = (block.tEndNs - block.t0Ns) > widthNs;
  const std::size_t first = overviewColumnOf(columns, fromNs, toNs, startNs);
  const std::size_t last  = spread ? overviewColumnOf(columns, fromNs, toNs, endNs) : first;

  const qint64 stepNs  = block.count > 1 ? (block.tEndNs - block.t0Ns) / (block.count - 1) : 0;
  auto& home           = columns[first];
  home.sum            += block.sumValue;
  home.count          += block.count;
  for (std::size_t i = first; i <= last; ++i) {
    auto& column  = columns[i];
    column.min    = std::min(column.min, block.minValue);
    column.max    = std::max(column.max, block.maxValue);
    column.stepNs = std::max(column.stepNs, stepNs);
    touchOverviewColumn(column, startNs, endNs);
  }
}

/**
 * @brief Reduces a dataset to columns from its summaries alone: arithmetic in memory, no file.
 *        A block cut by an end of the range is drawn whole in the end column.
 */
[[nodiscard]] inline std::vector<OverviewColumn> reduceSummaryToColumns(
  const DatasetSummary& summary, qint64 fromNs, qint64 toNs, int columns)
{
  auto out = makeOverviewColumns(fromNs, toNs, columns);
  if (out.empty())
    return out;

  const auto [first, last] = blocksTouching(summary.blocks, fromNs, toNs);
  for (std::size_t i = first; i < last; ++i)
    addBlockToColumns(out, fromNs, toNs, summary.blocks[i]);

  return out;
}

/**
 * @brief Reduces decoded samples to columns.
 */
[[nodiscard]] inline std::vector<OverviewColumn> reduceSamplesToColumns(SampleSpan samples,
                                                                        qint64 fromNs,
                                                                        qint64 toNs,
                                                                        int columns)
{
  auto out = makeOverviewColumns(fromNs, toNs, columns);
  for (const auto& sample : samples)
    addSampleToColumns(out, fromNs, toNs, sample);

  return out;
}

/**
 * @brief Whether a view of [@p fromNs, @p toNs] is past block resolution: a column would hold
 *        less than one block, and the samples in view are few enough to decode.
 */
[[nodiscard]] inline bool overviewWantsSamples(const DatasetSummary& summary,
                                               qint64 fromNs,
                                               qint64 toNs,
                                               int columns) noexcept
{
  const auto [first, last] = blocksTouching(summary.blocks, fromNs, toNs);
  if (last <= first || static_cast<qint64>(last - first) >= columns)
    return false;

  qint64 samples = 0;
  for (std::size_t i = first; i < last; ++i)
    samples += summary.blocks[i].count;

  return samples <= kMaxWindowSamples;
}

/**
 * @brief Reduces a dataset to columns with nothing approximated at the ends of the range: whole
 *        blocks come from their summaries, a block the range cuts is decoded, and past block
 *        resolution every sample in the range is. Returns false when a decode fails.
 */
[[nodiscard]] inline bool reduceToColumns(const DatasetSummary& summary,
                                          qint64 fromNs,
                                          qint64 toNs,
                                          int columns,
                                          const SampleSource& source,
                                          std::vector<OverviewColumn>& out)
{
  out = makeOverviewColumns(fromNs, toNs, columns);
  if (out.empty() || !source)
    return false;

  SampleWindow samples;
  if (overviewWantsSamples(summary, fromNs, toNs, columns)) {
    if (!source(fromNs, toNs, samples))
      return false;

    out = reduceSamplesToColumns(samples, fromNs, toNs, columns);
    return true;
  }

  int decodes              = 0;
  const auto [first, last] = blocksTouching(summary.blocks, fromNs, toNs);
  for (std::size_t i = first; i < last; ++i) {
    const auto& block = summary.blocks[i];
    const bool cut    = block.t0Ns < fromNs || block.tEndNs > toNs;
    if (!cut || decodes >= kMaxEdgeDecodes) {
      addBlockToColumns(out, fromNs, toNs, block);
      continue;
    }

    ++decodes;
    samples.clear();
    if (!source(std::max(block.t0Ns, fromNs), std::min(block.tEndNs, toNs), samples))
      return false;

    for (const auto& sample : samples)
      addSampleToColumns(out, fromNs, toNs, sample);
  }

  return true;
}

/**
 * @brief Exact minimum, maximum, mean and count of the samples between two times, inclusive:
 *        summaries for the blocks wholly inside, decoded samples for the blocks the range cuts.
 */
[[nodiscard]] inline RangeStatistics rangeStatistics(const DatasetSummary& summary,
                                                     qint64 fromNs,
                                                     qint64 toNs,
                                                     const SampleSource& source)
{
  const double inf = std::numeric_limits<double>::infinity();
  RangeStatistics failed{-1, 0.0, 0.0, 0.0};
  BlockSummary total{fromNs, toNs, inf, -inf, 0.0, 0};
  if (toNs < fromNs || !source)
    return failed;

  SampleWindow samples;
  const auto [first, last] = blocksTouching(summary.blocks, fromNs, toNs);
  for (std::size_t i = first; i < last; ++i) {
    const auto& block = summary.blocks[i];
    if (block.t0Ns >= fromNs && block.tEndNs <= toNs) {
      mergeBlockSummary(total, block);
      continue;
    }

    samples.clear();
    if (!source(std::max(block.t0Ns, fromNs), std::min(block.tEndNs, toNs), samples))
      return failed;

    for (const auto& sample : samples)
      mergeBlockSummary(total,
                        {sample.tNs, sample.tNs, sample.value, sample.value, sample.value, 1});
  }

  if (total.count <= 0)
    return {0, 0.0, 0.0, 0.0};

  return {total.count, total.minValue, total.maxValue, total.sumValue / total.count};
}

/**
 * @brief The pause that reads as a hole in a dataset: eight of its sample intervals. Zero when
 *        the interval is unknown, which means no pause is drawn as a hole.
 */
[[nodiscard]] inline qint64 overviewGapNs(const DatasetSummary& summary) noexcept
{
  return summary.intervalNs > 0 ? kOverviewGapFactor * summary.intervalNs : 0;
}

/**
 * @brief The last sample at or before @p tNs, or NaN when the dataset has none within a hole's
 *        width of it: a cursor inside a pause reads nothing, not the value the pause began with.
 */
[[nodiscard]] inline double valueAtTime(const DatasetSummary& summary,
                                        qint64 tNs,
                                        const SampleSource& source)
{
  const double nan = std::numeric_limits<double>::quiet_NaN();
  const auto touch = blocksTouching(summary.blocks, tNs, tNs);
  if (touch.second == 0 || !source)
    return nan;

  const auto& block = summary.blocks[touch.second - 1];
  const qint64 gap  = overviewGapNs(summary);
  if (block.tEndNs < tNs && gap > 0 && (tNs - block.tEndNs) > gap)
    return nan;

  SampleWindow samples;
  const qint64 endNs  = std::min(tNs, block.tEndNs);
  const qint64 reach  = std::max(summary.maxSpanNs, gap);
  const qint64 fromNs = std::max(block.t0Ns, endNs - reach);
  if (!source(fromNs, endNs, samples) || samples.empty())
    return nan;

  return samples.back().value;
}

//--------------------------------------------------------------------------------------------------
// Points for the curve item
//--------------------------------------------------------------------------------------------------

/**
 * @brief Seconds from @p originNs, the x unit of every trace.
 */
[[nodiscard]] inline double overviewSeconds(qint64 tNs, qint64 originNs) noexcept
{
  return static_cast<double>(tNs - originNs) / kOverviewNsPerSecond;
}

/**
 * @brief A point that ends a run: the curve item treats a non-finite point as a break.
 */
[[nodiscard]] inline QPointF overviewBreak(double x) noexcept
{
  return QPointF(x, std::numeric_limits<double>::quiet_NaN());
}

/**
 * @brief Turns columns into one polyline: each column is a stroke from its minimum to its
 *        maximum, so a one-sample spike is drawn at every zoom, and a column holding one value
 *        is drawn across its width. A pause wider than a column and longer than eight sample
 *        spacings of the blocks beside it (@p gapNs where those are unknown) is a break.
 */
[[nodiscard]] inline QList<QPointF> envelopePoints(const std::vector<OverviewColumn>& columns,
                                                   qint64 toNs,
                                                   qint64 originNs,
                                                   qint64 gapNs)
{
  QList<QPointF> points;
  points.reserve(static_cast<qsizetype>(columns.size()) * 2 + 2);

  const OverviewColumn* previous = nullptr;
  qsizetype runStart             = 0;
  for (std::size_t i = 0; i < columns.size(); ++i) {
    const auto& column = columns[i];
    if (column.empty())
      continue;

    const qint64 endNs   = (i + 1 < columns.size()) ? columns[i + 1].tNs : toNs;
    const qint64 widthNs = endNs - column.tNs;
    const double x       = overviewSeconds(column.tNs + widthNs / 2, originNs);
    const qint64 stepNs  = previous ? std::max(previous->stepNs, column.stepNs) : 0;
    const qint64 holeNs  = stepNs > 0 ? kOverviewGapFactor * stepNs : gapNs;
    const bool hole =
      previous && holeNs > 0 && (column.firstNs - previous->lastNs) > std::max(holeNs, widthNs);
    if (hole) {
      points.append(overviewBreak(x));
      runStart = points.size();
    }

    const double lastY  = points.size() > runStart ? points.last().y() : column.min;
    const bool minFirst = std::fabs(lastY - column.min) <= std::fabs(lastY - column.max);
    if (column.min == column.max) {
      points.append(QPointF(overviewSeconds(column.tNs, originNs), column.min));
      points.append(QPointF(overviewSeconds(endNs, originNs), column.min));
    } else {
      points.append(QPointF(x, minFirst ? column.min : column.max));
      points.append(QPointF(x, minFirst ? column.max : column.min));
    }

    previous = &column;
  }

  return points;
}

/**
 * @brief Whether the pause before sample @p i is a hole: more than eight times the longer of the
 *        two steps beside it, so a dataset that slows down is not cut at every sample. With no
 *        neighbouring step to compare against, @p gapNs decides.
 */
[[nodiscard]] inline bool sampleHoleBefore(SampleSpan samples, std::size_t i, qint64 gapNs) noexcept
{
  if (i == 0 || i >= samples.size())
    return false;

  const qint64 pause  = samples[i].tNs - samples[i - 1].tNs;
  const qint64 before = i >= 2 ? samples[i - 1].tNs - samples[i - 2].tNs : 0;
  const qint64 after  = i + 1 < samples.size() ? samples[i + 1].tNs - samples[i].tNs : 0;
  const qint64 beside = std::max(before, after);
  if (beside > 0)
    return pause > kOverviewGapFactor * beside;

  return gapNs > 0 && pause > gapNs;
}

/**
 * @brief Turns decoded samples into one polyline through them, broken at every hole. A sample
 *        alone between two breaks gets a dash of @p dashNs, since a run of one point draws
 *        nothing.
 */
[[nodiscard]] inline QList<QPointF> samplePoints(SampleSpan samples,
                                                 qint64 originNs,
                                                 qint64 gapNs,
                                                 qint64 dashNs)
{
  QList<QPointF> points;
  points.reserve(static_cast<qsizetype>(samples.size()) + 16);

  qsizetype runStart = 0;
  for (std::size_t i = 0; i < samples.size(); ++i) {
    const auto& sample = samples[i];
    const bool hole    = sampleHoleBefore(samples, i, gapNs);
    if (hole && points.size() - runStart == 1) {
      const auto& lone = samples[i - 1];
      points.append(QPointF(overviewSeconds(lone.tNs + dashNs, originNs), lone.value));
    }

    if (hole) {
      points.append(overviewBreak(overviewSeconds(sample.tNs, originNs)));
      runStart = points.size();
    }

    points.append(QPointF(overviewSeconds(sample.tNs, originNs), sample.value));
  }

  if (!samples.empty() && points.size() - runStart == 1) {
    const auto& lone = samples.back();
    points.append(QPointF(overviewSeconds(lone.tNs + dashNs, originNs), lone.value));
  }

  return points;
}

/**
 * @brief The part of a time-ordered window between @p fromNs and @p toNs, inclusive.
 */
[[nodiscard]] inline SampleSpan samplesBetween(const SampleWindow& samples,
                                               qint64 fromNs,
                                               qint64 toNs) noexcept
{
  const auto before = [](const OverviewSample& s, qint64 t) {
    return s.tNs < t;
  };
  const auto after = [](qint64 t, const OverviewSample& s) {
    return t < s.tNs;
  };
  const auto first = std::lower_bound(samples.begin(), samples.end(), fromNs, before);
  const auto last  = std::upper_bound(first, samples.end(), toNs, after);
  return SampleSpan(samples.data() + (first - samples.begin()),
                    static_cast<std::size_t>(last - first));
}

//--------------------------------------------------------------------------------------------------
// Comparing two sessions
//--------------------------------------------------------------------------------------------------

/**
 * @brief Pairs a dataset with one of another session: by identity first, then by name and unit.
 *        Returns the partner's unique id, or -1 when the other session has no such dataset.
 */
[[nodiscard]] inline int pairedDataset(const OutlineDataset& dataset,
                                       const std::vector<OutlineDataset>& others)
{
  for (const auto& other : others)
    if (other.uniqueId == dataset.uniqueId && other.title == dataset.title)
      return other.uniqueId;

  for (const auto& other : others)
    if (other.title == dataset.title && other.units == dataset.units)
      return other.uniqueId;

  return -1;
}

/**
 * @brief The offset, in ns, that puts a mark of the second session on a mark of the first. Each
 *        mark is given on its own session's time base together with that session's first sample.
 */
[[nodiscard]] constexpr qint64 markAlignmentOffsetNs(qint64 firstMarkNs,
                                                     qint64 firstStartNs,
                                                     qint64 secondMarkNs,
                                                     qint64 secondStartNs) noexcept
{
  return (firstMarkNs - firstStartNs) - (secondMarkNs - secondStartNs);
}

/**
 * @brief The first trace minus the second, column by column, as one polyline: the difference of
 *        the two column means where both hold samples, a break where either does not. Both
 *        grids must have the same number of columns; @p first supplies the time axis.
 */
[[nodiscard]] inline QList<QPointF> differencePoints(const std::vector<OverviewColumn>& first,
                                                     const std::vector<OverviewColumn>& second,
                                                     qint64 toNs,
                                                     qint64 originNs)
{
  QList<QPointF> points;
  if (first.size() != second.size())
    return points;

  bool open = false;
  points.reserve(static_cast<qsizetype>(first.size()));
  for (std::size_t i = 0; i < first.size(); ++i) {
    const qint64 endNs = (i + 1 < first.size()) ? first[i + 1].tNs : toNs;
    const double x     = overviewSeconds(first[i].tNs + (endNs - first[i].tNs) / 2, originNs);
    if (first[i].count > 0 && second[i].count > 0) {
      const double a = first[i].sum / static_cast<double>(first[i].count);
      const double b = second[i].sum / static_cast<double>(second[i].count);
      points.append(QPointF(x, a - b));
      open = true;
      continue;
    }

    if (open)
      points.append(overviewBreak(x));

    open = false;
  }

  return points;
}

}  // namespace Sessions
