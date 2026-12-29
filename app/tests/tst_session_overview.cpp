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

#include <cmath>
#include <limits>
#include <QElapsedTimer>
#include <QRandomGenerator>
#include <QSqlDatabase>
#include <QSqlQuery>
#include <QTest>
#include <vector>

#include "Sessions/SessionOverview.h"

// The session explorer's reader is header-only so it can be pinned here without the application
// link: every case builds an archive in memory the way the recorder lays one out (one row per
// dataset per block, with the block's own minimum, maximum, sum and count beside its samples)
// and compares what the reader reports with a pass over the samples the case generated.

using namespace Sessions;

namespace {

constexpr int kSession      = 1;
constexpr int kOtherSession = 2;
constexpr int kDataset      = 7;
constexpr qint64 kMs        = 1'000'000;
constexpr qint64 kSecond    = 1'000'000'000;

/**
 * @brief How a generated block is laid out in the file.
 */
enum class Layout {
  Irregular,
  FixedRate,
  Folded,
  SummaryOnly,
};

/**
 * @brief An in-memory archive with the tables the reader touches, and the samples it was given.
 */
class Archive {
public:
  explicit Archive(const QString& connection) : m_connection(connection)
  {
    m_db = QSqlDatabase::addDatabase(QStringLiteral("QSQLITE"), m_connection);
    m_db.setDatabaseName(QStringLiteral(":memory:"));
    m_ready = m_db.open();
    if (!m_ready)
      return;

    QSqlQuery q(m_db);
    m_ready = q.exec(QStringLiteral("CREATE TABLE sessions (session_id INTEGER PRIMARY KEY, "
                                    "started_at TEXT)"))
           && q.exec(QStringLiteral(
             "CREATE TABLE columns (column_id INTEGER PRIMARY KEY, session_id INTEGER, "
             "unique_id INTEGER, source_id INTEGER, source_title TEXT, group_title TEXT, "
             "title TEXT, units TEXT, widget TEXT, is_virtual INTEGER)"))
           && q.exec(QStringLiteral(
             "CREATE TABLE blocks (block_id INTEGER PRIMARY KEY, session_id INTEGER, "
             "source_id INTEGER, unique_id INTEGER, block_number INTEGER, t0_ns INTEGER, "
             "t_end_ns INTEGER, dt_ns INTEGER, frames INTEGER, is_numeric INTEGER, "
             "min_value REAL, max_value REAL, sum_value REAL, finite_count INTEGER, "
             "values_blob BLOB, raw_values BLOB, texts BLOB, raw_texts BLOB, times BLOB, "
             "encoding INTEGER)"))
           && q.exec(QStringLiteral("CREATE INDEX idx_blocks_session_uid_t0 "
                                    "ON blocks (session_id, unique_id, t0_ns)"))
           && q.exec(QStringLiteral("BEGIN"));
  }

  ~Archive()
  {
    m_db.close();
    m_db = QSqlDatabase();
    QSqlDatabase::removeDatabase(m_connection);
  }

  Archive(Archive&&)                 = delete;
  Archive(const Archive&)            = delete;
  Archive& operator=(Archive&&)      = delete;
  Archive& operator=(const Archive&) = delete;

  [[nodiscard]] bool ready() const noexcept { return m_ready; }

  [[nodiscard]] QSqlDatabase& db() noexcept { return m_db; }

  /**
   * @brief Every sample given to @p sessionId, in time order.
   */
  [[nodiscard]] const SampleWindow& samples(int sessionId = kSession) const
  {
    return sessionId == kSession ? m_samples : m_otherSamples;
  }

  [[nodiscard]] bool addSession(int sessionId)
  {
    QSqlQuery q(m_db);
    q.prepare(QStringLiteral("INSERT INTO sessions (session_id, started_at) VALUES (?, ?)"));
    q.addBindValue(sessionId);
    q.addBindValue(QStringLiteral("2026-12-01T10:00:00"));
    return q.exec();
  }

  [[nodiscard]] bool addColumn(int sessionId,
                               int uniqueId,
                               const QString& title,
                               const QString& units)
  {
    QSqlQuery q(m_db);
    q.prepare(QStringLiteral("INSERT INTO columns (session_id, unique_id, source_id, source_title, "
                             "group_title, title, units, widget, is_virtual) "
                             "VALUES (?, ?, 0, 'Device', 'Group', ?, ?, '', 0)"));
    q.addBindValue(sessionId);
    q.addBindValue(uniqueId);
    q.addBindValue(title);
    q.addBindValue(units);
    return q.exec();
  }

  /**
   * @brief Stores one block and remembers its samples. A fixed-rate block must be evenly spaced
   *        and a folded one must hold one repeated value, as the recorder guarantees.
   */
  [[nodiscard]] bool addBlock(const std::vector<qint64>& times,
                              const std::vector<double>& values,
                              Layout layout,
                              int sessionId = kSession,
                              int uniqueId  = kDataset)
  {
    if (times.empty() || times.size() != values.size())
      return false;

    double lo  = std::numeric_limits<double>::infinity();
    double hi  = -lo;
    double sum = 0.0;
    std::vector<qint64> offsets;
    auto& kept = sessionId == kSession ? m_samples : m_otherSamples;
    for (std::size_t i = 0; i < times.size(); ++i) {
      lo   = std::min(lo, values[i]);
      hi   = std::max(hi, values[i]);
      sum += values[i];
      offsets.push_back(times[i] - times.front());
      if (uniqueId == kDataset)
        kept.push_back({times[i], values[i]});
    }

    const bool fixed                 = layout == Layout::FixedRate || layout == Layout::SummaryOnly;
    const bool folded                = layout == Layout::Folded;
    const bool blobs                 = layout != Layout::SummaryOnly;
    const std::vector<double> stored = folded ? std::vector<double>{values.front()} : values;

    QSqlQuery q(m_db);
    q.prepare(QStringLiteral(
      "INSERT INTO blocks (session_id, source_id, unique_id, block_number, t0_ns, t_end_ns, "
      "dt_ns, frames, is_numeric, min_value, max_value, sum_value, finite_count, values_blob, "
      "times, encoding) VALUES (?, 0, ?, ?, ?, ?, ?, ?, 1, ?, ?, ?, ?, ?, ?, ?)"));
    q.addBindValue(sessionId);
    q.addBindValue(uniqueId);
    q.addBindValue(++m_blockNumber);
    q.addBindValue(times.front());
    q.addBindValue(times.back());
    q.addBindValue(fixed && times.size() > 1 ? times[1] - times[0] : qint64{0});
    q.addBindValue(static_cast<qint64>(times.size()));
    q.addBindValue(lo);
    q.addBindValue(hi);
    q.addBindValue(sum);
    q.addBindValue(static_cast<qint64>(times.size()));
    q.addBindValue(blobs ? packStreamSamples({stored.data(), stored.size()}) : QByteArray());
    q.addBindValue(fixed ? QByteArray() : packStreamTimes({offsets.data(), offsets.size()}));
    q.addBindValue(folded ? kEncodingFolded : kEncodingPlain);
    return q.exec();
  }

  /**
   * @brief @p count samples one millisecond apart starting after @p startNs, in blocks of
   *        @p perBlock, with values from @p value(index).
   */
  template<typename Value>
  [[nodiscard]] bool addRun(qint64 startNs,
                            qint64 count,
                            int perBlock,
                            Layout layout,
                            Value value,
                            int sessionId = kSession)
  {
    bool ok = true;
    std::vector<qint64> times;
    std::vector<double> values;
    for (qint64 i = 0; i < count && ok; ++i) {
      times.push_back(startNs + (i + 1) * kMs);
      values.push_back(value(i));
      if (static_cast<int>(times.size()) < perBlock && i + 1 < count)
        continue;

      ok = addBlock(times, values, layout, sessionId);
      times.clear();
      values.clear();
    }

    return ok;
  }

  /**
   * @brief The reader's sample source over this archive for the test dataset.
   */
  [[nodiscard]] SampleSource source(const DatasetSummary& summary, int sessionId = kSession)
  {
    const QString columns = blockColumns(m_db);
    const qint64 span     = summary.maxSpanNs;
    return [this, columns, span, sessionId](qint64 fromNs, qint64 toNs, SampleWindow& out) {
      return decodeSampleWindow(m_db, columns, sessionId, kDataset, fromNs, toNs, span, out);
    };
  }

private:
  QString m_connection;
  QSqlDatabase m_db;
  SampleWindow m_samples;
  SampleWindow m_otherSamples;
  qint64 m_blockNumber = 0;
  bool m_ready         = false;
};

/**
 * @brief Minimum, maximum, mean and count of the generated samples in a range, by brute force.
 */
[[nodiscard]] RangeStatistics bruteStatistics(const SampleWindow& samples,
                                              qint64 fromNs,
                                              qint64 toNs)
{
  RangeStatistics out{
    0, std::numeric_limits<double>::infinity(), -std::numeric_limits<double>::infinity(), 0.0};
  double sum = 0.0;
  for (const auto& sample : samples) {
    if (sample.tNs < fromNs || sample.tNs > toNs)
      continue;

    out.min    = std::min(out.min, sample.value);
    out.max    = std::max(out.max, sample.value);
    sum       += sample.value;
    out.count += 1;
  }

  out.mean = out.count > 0 ? sum / static_cast<double>(out.count) : 0.0;
  return out;
}

/**
 * @brief True when two means agree to 1e-9 relative.
 */
[[nodiscard]] bool closeEnough(double a, double b)
{
  return std::fabs(a - b) <= 1e-9 * std::max(1.0, std::fabs(b));
}

/**
 * @brief An archive mixing the three block layouts with a 30 s hole after the first run:
 *        irregular 64-sample blocks, one fixed-rate block, one folded run, irregular again.
 */
[[nodiscard]] bool fillMixedArchive(Archive& archive)
{
  auto* random    = QRandomGenerator::global();
  const auto wave = [](qint64 i) {
    return std::sin(static_cast<double>(i) / 180.0) * 5.0;
  };
  const auto noise = [random](qint64) {
    return random->generateDouble() * 2.0 - 1.0;
  };
  bool ok = archive.addSession(kSession)
         && archive.addColumn(kSession, kDataset, QStringLiteral("Pressure"), QStringLiteral("kPa"))
         && archive.addRun(0, 6'400, 64, Layout::Irregular, wave);

  const qint64 afterHole = 6'400 * kMs + 30 * kSecond;
  ok                     = ok && archive.addRun(afterHole, 4'096, 4'096, Layout::FixedRate, wave);
  ok = ok && archive.addRun(afterHole + 4'096 * kMs, 500, 500, Layout::Folded, [](qint64) {
    return 4.25;
  });
  return ok && archive.addRun(afterHole + 4'596 * kMs, 3'200, 64, Layout::Irregular, noise);
}

}  // namespace

class TstSessionOverview : public QObject {
  Q_OBJECT

private slots:
  void oneSpikeInAnHourLandsInExactlyOneColumn();
  void wholeRunLoadsAndReducesWithinBudget();
  void rangeStatisticsMatchEverySample();
  void cursorsInsideABlockCountOnlyTheSamplesBetweenThem();
  void columnsPastBlockResolutionMatchEverySample();
  void columnsAboveBlockResolutionLoseNoSample();
  void aHoleIsEmptyColumnsAndABreak();
  void aCursorInsideAHoleReadsNothing();
  void aLongSessionIsThinnedWithoutLosingItsExtremes();
  void anOutlineListsNumericDatasetsAndTheSpan();
  void aSessionWithoutBlocksSaysSo();
  void datasetsPairByIdentityThenByNameAndUnit();
  void sessionsAlignedOnAMarkDifferByZero();
  void aSlowingDatasetIsNotCutAtEverySample();
  void aViewBetweenTwoSamplesReachesBothNeighbours();
};

/**
 * @brief AC1: 3.6 million samples near zero with one sample of 100, reduced to 1,920 columns.
 */
void TstSessionOverview::oneSpikeInAnHourLandsInExactlyOneColumn()
{
  Archive archive(QStringLiteral("ss_overview_spike"));
  QVERIFY2(archive.ready(), "in-memory archive could not be created");

  constexpr qint64 kSpike = 1'234'567;
  QVERIFY(archive.addSession(kSession));
  QVERIFY(archive.addRun(
    0, 3'600'000, 64, Layout::SummaryOnly, [](qint64 i) { return i == kSpike ? 100.0 : 0.001; }));

  const auto summary = loadDatasetSummary(archive.db(), kSession, kDataset);
  QCOMPARE(summary.status, OverviewStatus::Ok);
  QCOMPARE(summary.samples, qint64{3'600'000});

  const qint64 toNs  = summary.lastNs() + 1;
  const auto columns = reduceSummaryToColumns(summary, summary.firstNs(), toNs, 1'920);
  QCOMPARE(columns.size(), size_t{1'920});

  int hot      = -1;
  int hotCount = 0;
  qint64 total = 0;
  for (std::size_t i = 0; i < columns.size(); ++i) {
    total += columns[i].count;
    if (columns[i].max != 100.0)
      continue;

    hot = static_cast<int>(i);
    ++hotCount;
  }

  const auto expected = overviewColumnOf(columns, summary.firstNs(), toNs, (kSpike + 1) * kMs);
  QCOMPARE(hotCount, 1);
  QVERIFY(std::abs(hot - static_cast<int>(expected)) <= 1);
  QCOMPARE(total, qint64{3'600'000});
}

/**
 * @brief AC5: the summaries of a one-hour, 1 kHz dataset load within a second, and a thousand
 *        reductions at random zoom levels above block resolution average under 2 ms.
 */
void TstSessionOverview::wholeRunLoadsAndReducesWithinBudget()
{
  Archive archive(QStringLiteral("ss_overview_timing"));
  QVERIFY2(archive.ready(), "in-memory archive could not be created");
  QVERIFY(archive.addSession(kSession));
  QVERIFY(archive.addRun(
    0, 3'600'000, 64, Layout::SummaryOnly, [](qint64 i) { return static_cast<double>(i % 1000); }));

  QElapsedTimer timer;
  timer.start();
  const auto summary = loadDatasetSummary(archive.db(), kSession, kDataset);
  const qint64 load  = timer.elapsed();
  QCOMPARE(summary.status, OverviewStatus::Ok);
  QVERIFY2(load < 1000, qPrintable(QStringLiteral("summary load took %1 ms").arg(load)));

  auto* random     = QRandomGenerator::global();
  const qint64 run = summary.lastNs() - summary.firstNs();
  qint64 nonEmpty  = 0;
  timer.restart();
  for (int i = 0; i < 1000; ++i) {
    const qint64 span = 200 * kSecond + random->bounded(run - 200 * kSecond);
    const qint64 from = summary.firstNs() + random->bounded(run - span + 1);
    QVERIFY(!overviewWantsSamples(summary, from, from + span, 1'920));
    const auto columns  = reduceSummaryToColumns(summary, from, from + span, 1'920);
    nonEmpty           += columns.front().empty() ? 0 : 1;
  }

  const double average = static_cast<double>(timer.nsecsElapsed()) / 1e9;
  QVERIFY2(average < 2.0, qPrintable(QStringLiteral("reduction averaged %1 ms").arg(average)));
  QVERIFY(nonEmpty > 0);
}

/**
 * @brief AC2: statistics over random ranges, wide and narrow, equal a pass over every sample.
 */
void TstSessionOverview::rangeStatisticsMatchEverySample()
{
  Archive archive(QStringLiteral("ss_overview_stats"));
  QVERIFY2(archive.ready() && fillMixedArchive(archive), "mixed archive could not be built");

  const auto summary = loadDatasetSummary(archive.db(), kSession, kDataset);
  QCOMPARE(summary.status, OverviewStatus::Ok);
  QCOMPARE(summary.samples, static_cast<qint64>(archive.samples().size()));

  auto* random      = QRandomGenerator::global();
  const auto source = archive.source(summary);
  const qint64 run  = summary.lastNs() - summary.firstNs();
  for (int i = 0; i < 300; ++i) {
    const qint64 spans[4] = {5 * kMs, 500 * kMs, 20 * kSecond, run};
    const qint64 from     = summary.firstNs() - 10 * kMs + random->bounded(run);
    const qint64 to       = from + spans[i % 4];
    const auto got        = rangeStatistics(summary, from, to, source);
    const auto want       = bruteStatistics(archive.samples(), from, to);
    QCOMPARE(got.count, want.count);
    if (want.count == 0)
      continue;

    QCOMPARE(got.min, want.min);
    QCOMPARE(got.max, want.max);
    QVERIFY2(closeEnough(got.mean, want.mean), "mean differs from the brute-force mean");
  }
}

/**
 * @brief AC3: a range that starts and ends inside one block counts only what lies between.
 */
void TstSessionOverview::cursorsInsideABlockCountOnlyTheSamplesBetweenThem()
{
  Archive archive(QStringLiteral("ss_overview_inside"));
  QVERIFY2(archive.ready() && fillMixedArchive(archive), "mixed archive could not be built");

  const auto summary = loadDatasetSummary(archive.db(), kSession, kDataset);
  const auto source  = archive.source(summary);
  const qint64 from  = 6'400 * kMs + 30 * kSecond + 1'000 * kMs;
  const qint64 to    = from + 99 * kMs;
  const auto got     = rangeStatistics(summary, from, to, source);
  const auto want    = bruteStatistics(archive.samples(), from, to);
  QCOMPARE(want.count, qint64{100});
  QCOMPARE(got.count, qint64{100});
  QCOMPARE(got.min, want.min);
  QCOMPARE(got.max, want.max);
  QVERIFY(closeEnough(got.mean, want.mean));

  const qint64 folded = 6'400 * kMs + 30 * kSecond + 4'096 * kMs + 100 * kMs;
  const auto run      = rangeStatistics(summary, folded, folded + 49 * kMs, source);
  QCOMPARE(run.count, qint64{50});
  QCOMPARE(run.min, 4.25);
  QCOMPARE(run.max, 4.25);
}

/**
 * @brief AC2: zoomed past block resolution, every column equals a pass over the samples.
 */
void TstSessionOverview::columnsPastBlockResolutionMatchEverySample()
{
  Archive archive(QStringLiteral("ss_overview_columns"));
  QVERIFY2(archive.ready() && fillMixedArchive(archive), "mixed archive could not be built");

  const auto summary    = loadDatasetSummary(archive.db(), kSession, kDataset);
  const auto source     = archive.source(summary);
  const qint64 froms[3] = {
    100 * kMs, 6'400 * kMs + 30 * kSecond + 500 * kMs, 6'400 * kMs + 30 * kSecond + 4'000 * kMs};
  for (const qint64 from : froms) {
    const qint64 to = from + 700 * kMs;
    QVERIFY(overviewWantsSamples(summary, from, to, 500));

    std::vector<OverviewColumn> got;
    QVERIFY(reduceToColumns(summary, from, to, 500, source, got));
    const auto inRange = samplesBetween(archive.samples(), from, to);
    const auto want    = reduceSamplesToColumns(inRange, from, to, 500);
    QCOMPARE(got.size(), want.size());
    for (std::size_t i = 0; i < got.size(); ++i) {
      QCOMPARE(got[i].count, want[i].count);
      if (want[i].count == 0)
        continue;

      QCOMPARE(got[i].min, want[i].min);
      QCOMPARE(got[i].max, want[i].max);
      QVERIFY(closeEnough(got[i].sum, want[i].sum));
    }
  }
}

/**
 * @brief Above block resolution a column holds whole blocks: every sample in the range is counted
 *        once, and the extremes over the columns are the extremes of the samples.
 */
void TstSessionOverview::columnsAboveBlockResolutionLoseNoSample()
{
  Archive archive(QStringLiteral("ss_overview_conserve"));
  QVERIFY2(archive.ready() && fillMixedArchive(archive), "mixed archive could not be built");

  const auto summary = loadDatasetSummary(archive.db(), kSession, kDataset);
  const auto source  = archive.source(summary);
  const qint64 from  = summary.firstNs() + 777 * kMs;
  const qint64 to    = summary.lastNs() - 333 * kMs;
  QVERIFY(!overviewWantsSamples(summary, from, to, 64));

  std::vector<OverviewColumn> columns;
  QVERIFY(reduceToColumns(summary, from, to, 64, source, columns));

  qint64 count    = 0;
  double lo       = std::numeric_limits<double>::infinity();
  double hi       = -lo;
  const auto want = bruteStatistics(archive.samples(), from, to);
  for (const auto& column : columns) {
    count += column.count;
    lo     = std::min(lo, column.min);
    hi     = std::max(hi, column.max);
  }

  QCOMPARE(count, want.count);
  QCOMPARE(lo, want.min);
  QCOMPARE(hi, want.max);
}

/**
 * @brief AC4: the 30 s hole is a run of columns with no samples, and the polyline built from the
 *        columns breaks there instead of joining the two sides.
 */
void TstSessionOverview::aHoleIsEmptyColumnsAndABreak()
{
  Archive archive(QStringLiteral("ss_overview_hole"));
  QVERIFY2(archive.ready() && fillMixedArchive(archive), "mixed archive could not be built");

  const auto summary = loadDatasetSummary(archive.db(), kSession, kDataset);
  const qint64 from  = summary.firstNs();
  const qint64 to    = summary.lastNs() + 1;
  const auto columns = reduceSummaryToColumns(summary, from, to, 1'000);
  const qint64 holeA = 6'400 * kMs;
  const qint64 holeB = holeA + 30 * kSecond;

  int emptyInHole = 0;
  for (std::size_t i = 0; i + 1 < columns.size(); ++i) {
    const bool inside = columns[i].tNs > holeA && columns[i + 1].tNs < holeB;
    if (!inside)
      continue;

    QCOMPARE(columns[i].count, qint64{0});
    QVERIFY(columns[i].empty());
    ++emptyInHole;
  }

  QVERIFY(emptyInHole > 100);

  int breaks        = 0;
  double breakAt    = 0.0;
  const auto points = envelopePoints(columns, to, from, overviewGapNs(summary));
  for (const auto& point : points) {
    if (std::isfinite(point.y()))
      continue;

    breakAt = point.x();
    ++breaks;
  }

  QCOMPARE(breaks, 1);
  QVERIFY(breakAt >= overviewSeconds(holeA, from) && breakAt <= overviewSeconds(holeB, from) + 0.1);
}

/**
 * @brief A cursor in the middle of the hole reads no value; one on a sample reads that sample.
 */
void TstSessionOverview::aCursorInsideAHoleReadsNothing()
{
  Archive archive(QStringLiteral("ss_overview_cursor"));
  QVERIFY2(archive.ready() && fillMixedArchive(archive), "mixed archive could not be built");

  const auto summary = loadDatasetSummary(archive.db(), kSession, kDataset);
  const auto source  = archive.source(summary);
  const auto& sample = archive.samples()[1'000];
  QCOMPARE(valueAtTime(summary, sample.tNs, source), sample.value);
  QCOMPARE(valueAtTime(summary, sample.tNs + kMs / 2, source), sample.value);
  QVERIFY(std::isnan(valueAtTime(summary, 6'400 * kMs + 15 * kSecond, source)));
  QVERIFY(std::isnan(valueAtTime(summary, summary.firstNs() - kSecond, source)));
}

/**
 * @brief A dataset with more blocks than the budget is merged while loading, never refused, and
 *        keeps its count, its extremes and its hole.
 */
void TstSessionOverview::aLongSessionIsThinnedWithoutLosingItsExtremes()
{
  Archive archive(QStringLiteral("ss_overview_thin"));
  QVERIFY2(archive.ready() && fillMixedArchive(archive), "mixed archive could not be built");

  const auto full = loadDatasetSummary(archive.db(), kSession, kDataset);
  const auto thin = loadDatasetSummary(archive.db(), kSession, kDataset, 20);
  QVERIFY(thin.mergeFactor > 1);
  QVERIFY(thin.blocks.size() < full.blocks.size());
  QCOMPARE(thin.samples, full.samples);
  QCOMPARE(thin.firstNs(), full.firstNs());
  QCOMPARE(thin.lastNs(), full.lastNs());

  const auto source = archive.source(thin);
  const auto got    = rangeStatistics(thin, thin.firstNs(), thin.lastNs(), source);
  const auto want   = bruteStatistics(archive.samples(), thin.firstNs(), thin.lastNs());
  QCOMPARE(got.count, want.count);
  QCOMPARE(got.min, want.min);
  QCOMPARE(got.max, want.max);

  const qint64 holeA = 6'400 * kMs;
  for (const auto& block : thin.blocks)
    QVERIFY2(block.tEndNs <= holeA || block.t0Ns > holeA, "a merged block spans the hole");
}

/**
 * @brief The outline carries the span and the numeric datasets, and skips a text dataset.
 */
void TstSessionOverview::anOutlineListsNumericDatasetsAndTheSpan()
{
  Archive archive(QStringLiteral("ss_overview_outline"));
  QVERIFY2(archive.ready() && fillMixedArchive(archive), "mixed archive could not be built");
  QVERIFY(archive.addColumn(kSession, 99, QStringLiteral("State"), QString()));

  QSqlQuery q(archive.db());
  QVERIFY(q.exec(QStringLiteral(
    "INSERT INTO blocks (session_id, source_id, unique_id, block_number, t0_ns, t_end_ns, dt_ns, "
    "frames, is_numeric, finite_count, encoding) VALUES (1, 0, 99, 1, 1000000, 2000000, 0, 2, 0, "
    "0, 0)")));

  const auto outline = loadSessionOutline(archive.db(), kSession);
  QCOMPARE(outline.status, OverviewStatus::Ok);
  QCOMPARE(outline.datasets.size(), size_t{1});
  QCOMPARE(outline.datasets.front().uniqueId, kDataset);
  QCOMPARE(outline.datasets.front().units, QStringLiteral("kPa"));
  QCOMPARE(outline.firstNs, archive.samples().front().tNs);
  QCOMPARE(outline.lastNs, archive.samples().back().tNs);
  QVERIFY(outline.marks.empty());
  QVERIFY(outline.losses.empty());
}

/**
 * @brief A session id with no rows is reported as holding no data, never as an empty plot.
 */
void TstSessionOverview::aSessionWithoutBlocksSaysSo()
{
  Archive archive(QStringLiteral("ss_overview_absent"));
  QVERIFY2(archive.ready() && fillMixedArchive(archive), "mixed archive could not be built");

  QCOMPARE(sessionOverviewStatus(archive.db(), 42), OverviewStatus::NoData);
  QCOMPARE(loadSessionOutline(archive.db(), 42).status, OverviewStatus::NoData);
  QCOMPARE(loadDatasetSummary(archive.db(), 42, kDataset).status, OverviewStatus::NoData);
  QCOMPARE(loadDatasetSummary(archive.db(), kSession, 12345).status, OverviewStatus::NoData);
  QCOMPARE(sessionOverviewStatus(QSqlDatabase(), kSession), OverviewStatus::NotOpen);
}

/**
 * @brief R11: a pair is the same dataset identity under the same name, else the same name and
 *        unit; a dataset the other session lacks has no partner.
 */
void TstSessionOverview::datasetsPairByIdentityThenByNameAndUnit()
{
  const OutlineDataset speed{
    3, QStringLiteral("Speed"), QStringLiteral("G"), QStringLiteral("m/s"), QStringLiteral("S")};
  const std::vector<OutlineDataset> same{
    {3, QStringLiteral("Speed"), {}, QStringLiteral("m/s"), {}},
    {4, QStringLiteral("Speed"), {}, QStringLiteral("m/s"), {}}
  };
  const std::vector<OutlineDataset> renumbered{
    {3, QStringLiteral("Altitude"), {},   QStringLiteral("m"), {}},
    {9,    QStringLiteral("Speed"), {}, QStringLiteral("m/s"), {}}
  };
  const std::vector<OutlineDataset> unrelated{
    {5, QStringLiteral("Speed"), {}, QStringLiteral("km/h"), {}}
  };

  QCOMPARE(pairedDataset(speed, same), 3);
  QCOMPARE(pairedDataset(speed, renumbered), 9);
  QCOMPARE(pairedDataset(speed, unrelated), -1);
}

/**
 * @brief AC7: two sessions hold the same signal, the second after 2.5 s of lead-in. Aligned on a
 *        mark placed at the same event in each, the first minus the second is zero.
 */
void TstSessionOverview::sessionsAlignedOnAMarkDifferByZero()
{
  Archive archive(QStringLiteral("ss_overview_compare"));
  QVERIFY2(archive.ready(), "in-memory archive could not be created");

  const auto signal = [](qint64 i) {
    return std::sin(static_cast<double>(i) / 37.0) * 3.0;
  };
  QVERIFY(archive.addSession(kSession) && archive.addSession(kOtherSession));
  QVERIFY(archive.addRun(kSecond, 8'000, 64, Layout::Irregular, signal));
  QVERIFY(archive.addRun(
    500 * kMs,
    10'500,
    64,
    Layout::Irregular,
    [signal](qint64 i) { return i < 2'500 ? 0.0 : signal(i - 2'500); },
    kOtherSession));

  const auto first  = loadDatasetSummary(archive.db(), kSession, kDataset);
  const auto second = loadDatasetSummary(archive.db(), kOtherSession, kDataset);
  QCOMPARE(first.status, OverviewStatus::Ok);
  QCOMPARE(second.status, OverviewStatus::Ok);

  const qint64 event      = 4'000;
  const qint64 firstMark  = kSecond + (event + 1) * kMs;
  const qint64 secondMark = 500 * kMs + (2'500 + event + 1) * kMs;
  const qint64 offsetNs =
    markAlignmentOffsetNs(firstMark, first.firstNs(), secondMark, second.firstNs());
  QCOMPARE(offsetNs, -2'500 * kMs);

  const qint64 fromA   = first.firstNs() + 3 * kSecond;
  const qint64 toA     = fromA + 2 * kSecond;
  const qint64 originB = second.firstNs() - offsetNs;
  const qint64 fromB   = originB + 3 * kSecond;
  const qint64 toB     = fromB + 2 * kSecond;

  std::vector<OverviewColumn> a;
  std::vector<OverviewColumn> b;
  QVERIFY(overviewWantsSamples(first, fromA, toA, 400));
  QVERIFY(reduceToColumns(first, fromA, toA, 400, archive.source(first), a));
  QVERIFY(reduceToColumns(second, fromB, toB, 400, archive.source(second, kOtherSession), b));

  int compared      = 0;
  const auto points = differencePoints(a, b, toA, first.firstNs());
  for (const auto& point : points) {
    QVERIFY2(std::isfinite(point.y()), "the aligned sessions have a hole they should not have");
    QVERIFY2(std::fabs(point.y()) < 1e-9, "aligned sessions differ");
    ++compared;
  }

  QCOMPARE(compared, 400);
}

/**
 * @brief R9 past block resolution: a pause is a hole only against the steps beside it, so a
 *        dataset that slows from 1 ms to 100 ms steps stays one line, and a real pause cuts it.
 */
void TstSessionOverview::aSlowingDatasetIsNotCutAtEverySample()
{
  SampleWindow samples;
  for (int i = 0; i < 50; ++i)
    samples.push_back({i * kMs, 1.0});

  for (int i = 1; i <= 50; ++i)
    samples.push_back({49 * kMs + i * 100 * kMs, 2.0});

  const auto breaks = [](const QList<QPointF>& points) {
    int count = 0;
    for (const auto& point : points)
      count += std::isfinite(point.y()) ? 0 : 1;

    return count;
  };

  QCOMPARE(breaks(samplePoints(samples, 0, 8 * kMs, kMs)), 0);

  samples.push_back({samples.back().tNs + 60 * kSecond, 3.0});
  samples.push_back({samples.back().tNs + 100 * kMs, 3.0});
  QCOMPARE(breaks(samplePoints(samples, 0, 8 * kMs, kMs)), 1);
}

/**
 * @brief A view shorter than the sample spacing holds no sample and touches no block: the range
 *        to decode reaches the block on each side, so the line between them can be drawn.
 */
void TstSessionOverview::aViewBetweenTwoSamplesReachesBothNeighbours()
{
  DatasetSummary summary;
  summary.status = OverviewStatus::Ok;
  for (int i = 0; i < 10; ++i)
    summary.blocks.push_back({i * kSecond, i * kSecond, 1.0, 1.0, 1.0, 1});

  const qint64 fromNs = 4 * kSecond + 300 * kMs;
  const qint64 toNs   = 4 * kSecond + 700 * kMs;
  QVERIFY(!overviewWantsSamples(summary, fromNs, toNs, 800));

  const auto reach = overviewReachNs(summary, fromNs, toNs);
  QCOMPARE(reach.first, 4 * kSecond);
  QCOMPARE(reach.second, 5 * kSecond);
  QVERIFY(overviewWantsSamples(summary, reach.first, reach.second, 800));

  const auto before = overviewReachNs(summary, -2 * kSecond, -kSecond);
  QCOMPARE(before.first, -2 * kSecond);
  QCOMPARE(before.second, qint64(0));

  const auto after = overviewReachNs(summary, 20 * kSecond, 21 * kSecond);
  QCOMPARE(after.first, 9 * kSecond);
  QCOMPARE(after.second, 21 * kSecond);
}

QTEST_MAIN(TstSessionOverview)

#include "tst_session_overview.moc"
