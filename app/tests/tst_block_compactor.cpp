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

#include <algorithm>
#include <bit>
#include <chrono>
#include <cmath>
#include <limits>
#include <map>
#include <memory>
#include <QTest>
#include <vector>

#include "Sessions/BlockCompactor.h"
#include "Sessions/StreamBlockCodec.h"

// Compact session storage (spec 0138) changes how a recording is laid out and must never change
// what it says: a merged row holds the same samples at the same instants, a folded row decodes to
// the run it replaced, and a session that asked for neither records the spec-0055 bytes. A row is
// read back with one numeric flag and offsets that only move forward, so a merge that would break
// either has to split, which is what most of this suite pins.

using namespace Sessions;

namespace {

constexpr qint64 kStepNs = 100'000'000;

/**
 * @brief One irregular (frame lane) block: @p values on a single numeric column, one sample every
 *        @c kStepNs from @p startNs. Storage is left larger than the fill, as a pooled block is.
 */
[[nodiscard]] std::shared_ptr<DataModel::DataBlock> slowBlock(int sourceId,
                                                              qint64 startNs,
                                                              const std::vector<double>& values)
{
  auto block         = std::make_shared<DataModel::DataBlock>();
  block->sourceId    = sourceId;
  block->blockNumber = static_cast<quint64>(startNs / kStepNs);
  block->samples     = static_cast<qsizetype>(values.size());
  block->t0          = DataModel::DataBlock::SteadyTimePoint{} + std::chrono::nanoseconds(startNs);

  for (std::size_t i = 0; i < values.size(); ++i)
    block->times.push_back(static_cast<qint64>(i) * kStepNs);

  block->times.resize(values.size() + 4, 0);

  DataModel::BlockColumn column;
  column.uniqueId = 7;
  column.values   = values;
  column.values.resize(values.size() + 4, 0.0);
  block->columns.push_back(column);
  return block;
}

/**
 * @brief Turns the block's only column into a text column whose samples all carry @p numeric.
 */
void addText(DataModel::DataBlock& block, const std::vector<QString>& text, bool numeric)
{
  auto& column   = block.columns.front();
  column.hasText = true;
  column.text    = text;
  column.numeric.assign(text.size(), numeric ? 1 : 0);
}

/**
 * @brief One dense (stream lane) block: @p values on a uniform grid, numeric only.
 */
[[nodiscard]] std::shared_ptr<DataModel::DataBlock> denseBlock(const std::vector<double>& values)
{
  auto block      = std::make_shared<DataModel::DataBlock>();
  block->sourceId = 1;
  block->samples  = static_cast<qsizetype>(values.size());
  block->dt       = std::chrono::nanoseconds(20'833);

  DataModel::BlockColumn column;
  column.uniqueId = 9;
  column.values   = values;
  block->columns.push_back(column);
  return block;
}

/**
 * @brief The blocks a drain would hand the compactor, as the shared immutable pointers it takes.
 */
[[nodiscard]] std::vector<DataModel::DataBlockPtr> drain(
  const std::vector<std::shared_ptr<DataModel::DataBlock>>& blocks)
{
  return std::vector<DataModel::DataBlockPtr>(blocks.begin(), blocks.end());
}

/**
 * @brief One recorded sample as a reader sees it: its instant, both values as bit patterns, both
 *        texts, and the numeric flag of the row it was stored in.
 */
struct Sample {
  qint64 ns     = 0;
  quint64 value = 0;
  quint64 raw   = 0;
  QString text;
  QString rawText;
  bool numeric = true;

  [[nodiscard]] bool operator==(const Sample&) const = default;
};

/**
 * @brief What a session holds for one dataset: every sample in order, plus the row aggregates a
 *        report sums instead of decoding the samples.
 */
struct Track {
  std::vector<Sample> samples;
  double minValue    = std::numeric_limits<double>::infinity();
  double maxValue    = -std::numeric_limits<double>::infinity();
  double sumValue    = 0.0;
  qint64 finiteCount = 0;
  int rows           = 0;
  int foldedRows     = 0;
};

/**
 * @brief One frame of a three-dataset source: a constant, a changing number with a pre-transform
 *        twin, and a text dataset whose text changes every ten frames and which stops parsing as
 *        a number at frame 20.
 */
[[nodiscard]] std::shared_ptr<DataModel::DataBlock> wideFrame(int index)
{
  auto block         = std::make_shared<DataModel::DataBlock>();
  block->blockNumber = static_cast<quint64>(index);
  block->samples     = 1;
  block->t0 = DataModel::DataBlock::SteadyTimePoint{} + std::chrono::nanoseconds(index * kStepNs);
  block->times = {0};

  DataModel::BlockColumn constant;
  constant.uniqueId = 1;
  constant.values   = {3.25};

  DataModel::BlockColumn changing;
  changing.uniqueId  = 2;
  changing.hasRaw    = true;
  changing.values    = {index * 0.5};
  changing.rawValues = {static_cast<double>(index)};

  const QString state = QStringLiteral("S%1").arg(index / 10);
  DataModel::BlockColumn text;
  text.uniqueId  = 3;
  text.hasText   = true;
  text.hasRaw    = true;
  text.values    = {1.0};
  text.rawValues = {1.0};
  text.text      = {state};
  text.rawText   = {QStringLiteral("raw ") + state};
  text.numeric   = {static_cast<quint8>(index < 20 ? 1 : 0)};

  block->columns = {constant, changing, text};
  return block;
}

/**
 * @brief Encodes every column of @p block under @p options and decodes the rows straight back,
 *        appending what a reader would get to @p tracks. Returns false when a row fails to decode.
 */
[[nodiscard]] bool recordAndReadBack(const DataModel::DataBlock& block,
                                     const StorageOptions& options,
                                     std::map<int, Track>& tracks)
{
  const qint64 t0 =
    std::chrono::duration_cast<std::chrono::nanoseconds>(block.t0.time_since_epoch()).count();

  for (const auto& column : block.columns) {
    const EncodedRow row = encodeBlockRow(block, column, options);
    std::vector<double> values;
    std::vector<double> raws;
    std::vector<QString> texts;
    std::vector<QString> rawTexts;
    bool ok = unpackBlockValues(row.encoding, row.values, block.samples, values);
    ok =
      ok && (!column.hasRaw || unpackBlockValues(row.encoding, row.rawValues, block.samples, raws));
    ok = ok && (!column.hasText || unpackBlockText(row.encoding, row.texts, block.samples, texts));
    ok = ok
      && (!(column.hasRaw && column.hasText)
          || unpackBlockText(row.encoding, row.rawTexts, block.samples, rawTexts));
    if (!ok)
      return false;

    Track& track       = tracks[column.uniqueId];
    track.rows        += 1;
    track.foldedRows  += row.encoding == kEncodingFolded ? 1 : 0;
    track.finiteCount += row.finiteCount;
    track.sumValue    += row.sumValue;
    track.minValue     = std::min(track.minValue, row.minValue);
    track.maxValue     = std::max(track.maxValue, row.maxValue);

    for (std::size_t i = 0; i < values.size(); ++i) {
      Sample sample;
      sample.ns      = t0 + block.times[i];
      sample.value   = std::bit_cast<quint64>(values[i]);
      sample.raw     = column.hasRaw ? std::bit_cast<quint64>(raws[i]) : 0;
      sample.text    = column.hasText ? texts[i] : QString();
      sample.rawText = column.hasRaw && column.hasText ? rawTexts[i] : QString();
      sample.numeric = row.numeric;
      track.samples.push_back(sample);
    }
  }

  return true;
}

}  // namespace

/**
 * @brief Contract of the per-drain merge and the row layouts of compact session storage.
 */
class TstBlockCompactor : public QObject {
  Q_OBJECT

private slots:
  void storageValueParsesOnlyTheDocumentedNames();
  void overrideWinsOverTheProjectInBothDirections();
  void aLoneBlockIsHandedBackUncopied();
  void denseBlocksAreNeverMerged();
  void slowBlocksOfOneSourceMergeWithRebasedTimes();
  void mergeStopsAtTheSampleCap();
  void aStructureChangeSplitsTheMerge();
  void aNumericFlagChangeSplitsTheMerge();
  void timeMovingBackwardsSplitsTheMerge();
  void sourcesMergeIndependently();
  void nothingIsCarriedIntoTheNextDrain();
  void optionsOffEncodeTheOriginalLayout();
  void aConstantRunFoldsAndDecodesBack();
  void aChangingTextKeepsTheRowWhole();
  void zeroAndNegativeZeroDoNotFold();
  void aRunOfOneIsNotFolded();
  void aDenseColumnNarrowsAndItsAggregatesFollow();
  void aSampleOutsideFloatRangeKeepsFullWidth();
  void aFrameLaneColumnIsNeverNarrowed();
  void aCompactRecordingReadsBackAsThePlainOne();
};

//--------------------------------------------------------------------------------------------------
// Options
//--------------------------------------------------------------------------------------------------

/**
 * @brief A typo must refuse the whole value: a launcher that asked for a layout the app does not
 *        know should stop, never record in a different one.
 */
void TstBlockCompactor::storageValueParsesOnlyTheDocumentedNames()
{
  const auto plain = parseStorageOptions(u"plain");
  QVERIFY(plain.has_value());
  QVERIFY(!plain->foldRepeats && !plain->float32Samples && !plain->isCompact());

  const auto fold = parseStorageOptions(u"fold");
  QVERIFY(fold.has_value());
  QVERIFY(fold->foldRepeats && !fold->float32Samples && fold->isCompact());

  const auto both = parseStorageOptions(u" Float32 , FOLD ");
  QVERIFY(both.has_value());
  QVERIFY(both->foldRepeats && both->float32Samples);

  QVERIFY(!parseStorageOptions(u"").has_value());
  QVERIFY(!parseStorageOptions(u"fold,").has_value());
  QVERIFY(!parseStorageOptions(u"plain,fold").has_value());
  QVERIFY(!parseStorageOptions(u"float16").has_value());
}

/**
 * @brief The command-line value replaces the project's choice whichever way it points, and a run
 *        without one reads the two project keys, where a missing key means off.
 */
void TstBlockCompactor::overrideWinsOverTheProjectInBothDirections()
{
  const QByteArray project("{\"sessionFoldRepeats\":true}");

  setStorageOverride(std::nullopt);
  QVERIFY(!storageOverride().has_value());
  QVERIFY(resolveStorageOptions(project).foldRepeats);
  QVERIFY(!resolveStorageOptions(project).float32Samples);
  QVERIFY(!resolveStorageOptions(QByteArray()).isCompact());

  setStorageOverride(parseStorageOptions(u"plain"));
  QVERIFY(!resolveStorageOptions(project).isCompact());

  setStorageOverride(parseStorageOptions(u"fold,float32"));
  QVERIFY(resolveStorageOptions(QByteArray()).foldRepeats);
  QVERIFY(resolveStorageOptions(QByteArray()).float32Samples);

  setStorageOverride(std::nullopt);
  QVERIFY(!storageOverride().has_value());
}

//--------------------------------------------------------------------------------------------------
// Merge
//--------------------------------------------------------------------------------------------------

/**
 * @brief A source that published once in a drain costs no copy: the same block comes back.
 */
void TstBlockCompactor::aLoneBlockIsHandedBackUncopied()
{
  const auto block = slowBlock(0, 0, {1.0});

  BlockCompactor compactor;
  const auto out = compactor.compact(drain({block}));

  QCOMPARE(out.size(), std::size_t{1});
  QVERIFY(out.front() == block);
}

/**
 * @brief A uniform block already holds a run of samples per row and its timebase is t0 + dt, so
 *        joining two would need a time array the layout does not have.
 */
void TstBlockCompactor::denseBlocksAreNeverMerged()
{
  const auto first  = denseBlock({0.1, 0.2});
  const auto second = denseBlock({0.3, 0.4});

  BlockCompactor compactor;
  const auto out = compactor.compact(drain({first, second}));

  QCOMPARE(out.size(), std::size_t{2});
  QVERIFY(out[0] == first);
  QVERIFY(out[1] == second);
}

/**
 * @brief Three one-sample blocks become one three-sample block: the first block's identity and
 *        t0, every sample at the instant its own block stamped, and no spare capacity counted as
 *        samples.
 */
void TstBlockCompactor::slowBlocksOfOneSourceMergeWithRebasedTimes()
{
  const auto a = slowBlock(0, 0, {1.0});
  const auto b = slowBlock(0, kStepNs, {2.0});
  const auto c = slowBlock(0, 2 * kStepNs, {3.0, 4.0});

  BlockCompactor compactor;
  const auto out = compactor.compact(drain({a, b, c}));

  QCOMPARE(out.size(), std::size_t{1});
  const auto& merged = *out.front();
  QCOMPARE(merged.samples, qsizetype{4});
  QCOMPARE(merged.blockNumber, a->blockNumber);
  QVERIFY(merged.t0 == a->t0);
  QVERIFY(merged.times == (std::vector<qint64>{0, kStepNs, 2 * kStepNs, 3 * kStepNs}));
  QVERIFY(merged.columns.front().values == (std::vector<double>{1.0, 2.0, 3.0, 4.0}));
  QCOMPARE(a->samples, qsizetype{1});
}

/**
 * @brief A merged row is never larger than the frame lane's own block cap, so 70 samples make a
 *        full row and a second one with the rest.
 */
void TstBlockCompactor::mergeStopsAtTheSampleCap()
{
  std::vector<std::shared_ptr<DataModel::DataBlock>> blocks;
  for (int i = 0; i < 70; ++i)
    blocks.push_back(slowBlock(0, i * kStepNs, {static_cast<double>(i)}));

  BlockCompactor compactor;
  const auto out = compactor.compact(drain(blocks));

  QCOMPARE(out.size(), std::size_t{2});
  QCOMPARE(out[0]->samples, kMergedBlockSampleCap);
  QCOMPARE(out[1]->samples, qsizetype{70} - kMergedBlockSampleCap);
  QCOMPARE(out[1]->columns.front().values.front(), 64.0);
  QCOMPARE(out[1]->times.front(), qint64{0});
}

/**
 * @brief Blocks staged under different structures hold different datasets, even when the column
 *        count happens to match.
 */
void TstBlockCompactor::aStructureChangeSplitsTheMerge()
{
  const auto a                = slowBlock(0, 0, {1.0});
  const auto b                = slowBlock(0, kStepNs, {2.0});
  const auto c                = slowBlock(0, 2 * kStepNs, {3.0});
  b->structureGeneration      = 1;
  c->structureGeneration      = 1;
  c->columns.front().uniqueId = 8;

  BlockCompactor compactor;
  const auto out = compactor.compact(drain({a, b, c}));

  QCOMPARE(out.size(), std::size_t{3});
  QVERIFY(out[0] == a);
  QVERIFY(out[1] == b);
  QVERIFY(out[2] == c);
}

/**
 * @brief A row stores one numeric flag and readers apply it to every sample, so a dataset that
 *        read "12.5" and then "ERR" keeps the two samples in separate rows, each with its own.
 */
void TstBlockCompactor::aNumericFlagChangeSplitsTheMerge()
{
  const auto a = slowBlock(0, 0, {12.5});
  const auto b = slowBlock(0, kStepNs, {12.5});
  const auto c = slowBlock(0, 2 * kStepNs, {0.0});
  addText(*a, {QStringLiteral("12.5")}, true);
  addText(*b, {QStringLiteral("12.5")}, true);
  addText(*c, {QStringLiteral("ERR")}, false);

  BlockCompactor compactor;
  const auto out = compactor.compact(drain({a, b, c}));

  QCOMPARE(out.size(), std::size_t{2});
  QCOMPARE(out[0]->samples, qsizetype{2});
  QVERIFY(out[0]->columns.front().text == std::vector<QString>(2, QStringLiteral("12.5")));
  QVERIFY(out[0]->columns.front().numeric == (std::vector<quint8>{1, 1}));
  QVERIFY(out[1] == c);
}

/**
 * @brief Readers find a sample by scanning a row's offsets forward, so a block stamped earlier
 *        than the open row's last sample starts a row of its own.
 */
void TstBlockCompactor::timeMovingBackwardsSplitsTheMerge()
{
  const auto a = slowBlock(0, 5 * kStepNs, {1.0});
  const auto b = slowBlock(0, 4 * kStepNs, {2.0});
  const auto c = slowBlock(0, 4 * kStepNs, {3.0});

  BlockCompactor compactor;
  const auto out = compactor.compact(drain({a, b, c}));

  QCOMPARE(out.size(), std::size_t{2});
  QVERIFY(out[0] == a);
  QCOMPARE(out[1]->samples, qsizetype{2});
  QVERIFY(out[1]->times == (std::vector<qint64>{0, 0}));
}

/**
 * @brief Two sources interleaved in one drain merge separately, and a dense block of one source
 *        leaves the other's open row alone.
 */
void TstBlockCompactor::sourcesMergeIndependently()
{
  const auto a0    = slowBlock(0, 0, {1.0});
  const auto b0    = slowBlock(2, 0, {10.0});
  const auto dense = denseBlock({0.5, 0.6});
  const auto a1    = slowBlock(0, kStepNs, {2.0});
  const auto b1    = slowBlock(2, kStepNs, {20.0});

  BlockCompactor compactor;
  const auto out = compactor.compact(drain({a0, b0, dense, a1, b1}));

  QCOMPARE(out.size(), std::size_t{3});
  QVERIFY(out[0] == dense);
  QCOMPARE(out[1]->sourceId, 0);
  QVERIFY(out[1]->columns.front().values == (std::vector<double>{1.0, 2.0}));
  QCOMPARE(out[2]->sourceId, 2);
  QVERIFY(out[2]->columns.front().values == (std::vector<double>{10.0, 20.0}));
}

/**
 * @brief Every drain is one database transaction, so a row never spans two: what the second drain
 *        returns holds only the second drain's samples.
 */
void TstBlockCompactor::nothingIsCarriedIntoTheNextDrain()
{
  BlockCompactor compactor;
  const auto a      = slowBlock(0, 0, {1.0});
  const auto b      = slowBlock(0, kStepNs, {2.0});
  const auto c      = slowBlock(0, 2 * kStepNs, {3.0});
  const auto first  = compactor.compact(drain({a, b}));
  const auto second = compactor.compact(drain({c}));
  const auto empty  = compactor.compact({});

  QCOMPARE(first.size(), std::size_t{1});
  QCOMPARE(first.front()->samples, qsizetype{2});
  QCOMPARE(second.size(), std::size_t{1});
  QCOMPARE(second.front()->samples, qsizetype{1});
  QCOMPARE(second.front()->columns.front().values.front(), 3.0);
  QVERIFY(empty.empty());
}

//--------------------------------------------------------------------------------------------------
// Row layouts
//--------------------------------------------------------------------------------------------------

/**
 * @brief With both options off a row is the spec-0055 bytes and the plain layout tag, whatever the
 *        samples are: the promise that a project which never enabled anything records unchanged.
 */
void TstBlockCompactor::optionsOffEncodeTheOriginalLayout()
{
  const auto slow  = slowBlock(0, 0, {5.0, 5.0, 5.0});
  const auto dense = denseBlock({0.25, 0.5});
  const StorageOptions off;

  const EncodedRow slowRow = encodeBlockRow(*slow, slow->columns.front(), off);
  QCOMPARE(slowRow.encoding, kEncodingPlain);
  QCOMPARE(slowRow.values, packStreamSamples(std::vector<double>{5.0, 5.0, 5.0}));
  QVERIFY(slowRow.rawValues.isEmpty() && slowRow.texts.isEmpty() && slowRow.rawTexts.isEmpty());
  QCOMPARE(slowRow.finiteCount, qint64{3});
  QCOMPARE(slowRow.sumValue, 15.0);

  const EncodedRow denseRow = encodeBlockRow(*dense, dense->columns.front(), off);
  QCOMPARE(denseRow.encoding, kEncodingPlain);
  QCOMPARE(denseRow.values, packStreamSamples(std::vector<double>{0.25, 0.5}));
}

/**
 * @brief A run of one value and one text stores them once, and decoding gives back every sample;
 *        the aggregates still describe the whole run, so a report reads the same mean.
 */
void TstBlockCompactor::aConstantRunFoldsAndDecodesBack()
{
  const auto block = slowBlock(0, 0, {21.5, 21.5, 21.5, 21.5});
  addText(*block, std::vector<QString>(4, QStringLiteral("21.5")), true);

  StorageOptions fold;
  fold.foldRepeats = true;

  const EncodedRow row = encodeBlockRow(*block, block->columns.front(), fold);
  QCOMPARE(row.encoding, kEncodingFolded);
  QCOMPARE(row.values.size(), kStreamSampleBytes);
  QVERIFY(row.numeric);
  QCOMPARE(row.minValue, 21.5);
  QCOMPARE(row.maxValue, 21.5);
  QCOMPARE(row.sumValue, 86.0);
  QCOMPARE(row.finiteCount, qint64{4});

  std::vector<double> values;
  std::vector<QString> texts;
  QVERIFY(unpackBlockValues(row.encoding, row.values, block->samples, values));
  QVERIFY(unpackBlockText(row.encoding, row.texts, block->samples, texts));
  QVERIFY(values == std::vector<double>(4, 21.5));
  QVERIFY(texts == std::vector<QString>(4, QStringLiteral("21.5")));
}

/**
 * @brief A dataset whose number holds while its text changes keeps every text: folding compares
 *        both, never the number alone.
 */
void TstBlockCompactor::aChangingTextKeepsTheRowWhole()
{
  const auto block = slowBlock(0, 0, {0.0, 0.0});
  addText(*block, {QStringLiteral("IDLE"), QStringLiteral("RUN")}, false);

  StorageOptions fold;
  fold.foldRepeats = true;

  const EncodedRow row = encodeBlockRow(*block, block->columns.front(), fold);
  QCOMPARE(row.encoding, kEncodingPlain);
  QVERIFY(!row.numeric);

  std::vector<QString> texts;
  QVERIFY(unpackBlockText(row.encoding, row.texts, 2, texts));
  QVERIFY(texts == (std::vector<QString>{QStringLiteral("IDLE"), QStringLiteral("RUN")}));
}

/**
 * @brief Samples are compared as bit patterns: 0 and -0 are different recordings, and a run of
 *        one NaN pattern is a constant run with nothing finite in it.
 */
void TstBlockCompactor::zeroAndNegativeZeroDoNotFold()
{
  const double nan = std::numeric_limits<double>::quiet_NaN();
  const auto zeros = slowBlock(0, 0, {0.0, -0.0});
  const auto nans  = slowBlock(0, 0, {nan, nan, nan});

  StorageOptions fold;
  fold.foldRepeats = true;

  QCOMPARE(encodeBlockRow(*zeros, zeros->columns.front(), fold).encoding, kEncodingPlain);

  const EncodedRow row = encodeBlockRow(*nans, nans->columns.front(), fold);
  QCOMPARE(row.encoding, kEncodingFolded);
  QCOMPARE(row.finiteCount, qint64{0});

  std::vector<double> values;
  QVERIFY(unpackBlockValues(row.encoding, row.values, 3, values));
  QCOMPARE(values.size(), std::size_t{3});
  QCOMPARE(std::bit_cast<quint64>(values[2]), std::bit_cast<quint64>(nan));
}

/**
 * @brief A one-sample row saves nothing folded, and a reader refuses a folded row that short.
 */
void TstBlockCompactor::aRunOfOneIsNotFolded()
{
  const auto block = slowBlock(0, 0, {3.0});

  StorageOptions fold;
  fold.foldRepeats = true;

  QCOMPARE(encodeBlockRow(*block, block->columns.front(), fold).encoding, kEncodingPlain);
}

/**
 * @brief A dense numeric column is stored at four bytes a sample, and its aggregates are taken
 *        from the narrowed values, so a report and a decode of the same row never disagree.
 */
void TstBlockCompactor::aDenseColumnNarrowsAndItsAggregatesFollow()
{
  const std::vector<double> samples{0.1, -0.2, 0.3};
  const auto block = denseBlock(samples);

  StorageOptions narrow;
  narrow.float32Samples = true;

  const EncodedRow row = encodeBlockRow(*block, block->columns.front(), narrow);
  QCOMPARE(row.encoding, kEncodingFloat32);
  QCOMPARE(row.values.size(), 3 * kStreamFloat32Bytes);

  std::vector<double> decoded;
  QVERIFY(unpackBlockValues(row.encoding, row.values, 3, decoded));

  double sum = 0.0;
  for (std::size_t i = 0; i < samples.size(); ++i) {
    QCOMPARE(decoded[i], static_cast<double>(static_cast<float>(samples[i])));
    QVERIFY(std::abs(decoded[i] - samples[i]) <= std::abs(samples[i]) * 6.0e-8);
    sum += decoded[i];
  }

  QCOMPARE(row.minValue, decoded[1]);
  QCOMPARE(row.maxValue, decoded[2]);
  QCOMPARE(row.sumValue, sum);
  QCOMPARE(row.finiteCount, qint64{3});
}

/**
 * @brief One sample beyond the float32 range keeps the whole row at eight bytes: narrowing it
 *        would record an infinity the source never produced.
 */
void TstBlockCompactor::aSampleOutsideFloatRangeKeepsFullWidth()
{
  const auto block = denseBlock({0.1, 1.0e300});

  StorageOptions narrow;
  narrow.float32Samples = true;

  const EncodedRow row = encodeBlockRow(*block, block->columns.front(), narrow);
  QCOMPARE(row.encoding, kEncodingPlain);
  QCOMPARE(row.values, packStreamSamples(std::vector<double>{0.1, 1.0e300}));
}

/**
 * @brief Narrowing is for dense sources only. A frame-lane value may be a counter or a timestamp
 *        with more than seven digits, and it is the folding, not the width, that shrinks it.
 */
void TstBlockCompactor::aFrameLaneColumnIsNeverNarrowed()
{
  const auto block = slowBlock(0, 0, {16'777'217.0, 16'777'218.0});

  StorageOptions both;
  both.foldRepeats    = true;
  both.float32Samples = true;

  const EncodedRow row = encodeBlockRow(*block, block->columns.front(), both);
  QCOMPARE(row.encoding, kEncodingPlain);
  QCOMPARE(row.values, packStreamSamples(std::vector<double>{16'777'217.0, 16'777'218.0}));
}

//--------------------------------------------------------------------------------------------------
// Equivalence
//--------------------------------------------------------------------------------------------------

/**
 * @brief The same forty frames recorded plain and compact read back as the same samples: instant,
 *        value, pre-transform value, both texts and numeric flag, dataset by dataset. The compact
 *        side stores a fraction of the rows, and its aggregates describe the same data (the sum to
 *        within rounding, because a merged row adds its samples in one pass).
 */
void TstBlockCompactor::aCompactRecordingReadsBackAsThePlainOne()
{
  std::vector<std::shared_ptr<DataModel::DataBlock>> frames;
  for (int i = 0; i < 40; ++i)
    frames.push_back(wideFrame(i));

  StorageOptions fold;
  fold.foldRepeats = true;

  std::map<int, Track> plain;
  for (const auto& frame : frames)
    QVERIFY(recordAndReadBack(*frame, StorageOptions(), plain));

  BlockCompactor compactor;
  const auto merged = compactor.compact(drain(frames));
  QCOMPARE(merged.size(), std::size_t{2});

  std::map<int, Track> compact;
  for (const auto& block : merged)
    QVERIFY(recordAndReadBack(*block, fold, compact));

  QCOMPARE(compact.size(), plain.size());
  for (const auto& [uniqueId, expected] : plain) {
    const Track& actual = compact[uniqueId];
    QCOMPARE(expected.samples.size(), std::size_t{40});
    QVERIFY(actual.samples == expected.samples);
    QCOMPARE(actual.finiteCount, expected.finiteCount);
    QCOMPARE(actual.minValue, expected.minValue);
    QCOMPARE(actual.maxValue, expected.maxValue);
    QCOMPARE(actual.sumValue, expected.sumValue);
    QCOMPARE(expected.rows, 40);
    QCOMPARE(actual.rows, 2);
  }

  QCOMPARE(compact[1].foldedRows, 2);
  QCOMPARE(compact[2].foldedRows, 0);
  QCOMPARE(compact[3].foldedRows, 0);
  QCOMPARE(plain[1].foldedRows, 0);
}

QTEST_APPLESS_MAIN(TstBlockCompactor)

#include "tst_block_compactor.moc"
