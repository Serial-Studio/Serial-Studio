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

#include <chrono>
#include <QSqlDatabase>
#include <QSqlQuery>
#include <QTest>

#include "Sessions/BlockReader.h"
#include "Sessions/LossLedger.h"

// The session exporter itself is an application link (see tst_sessions_export_worker.cpp), so the
// loss lane is pinned through the three pieces it is made of, none of which needs the exporter:
// the ledger that turns counter totals into entries, the one INSERT the worker runs, and the
// probing reader behind the Historian, the report and the API.

using namespace Sessions;
using Clock = std::chrono::steady_clock;

namespace {

constexpr int kSession      = 7;
constexpr int kOtherSession = 8;
constexpr int kDevice       = 0;

/**
 * @brief An in-memory archive on a private connection, with or without the loss table.
 */
class MemoryDb {
public:
  explicit MemoryDb(const QString& connection, bool withLossTable) : m_connection(connection)
  {
    m_db = QSqlDatabase::addDatabase(QStringLiteral("QSQLITE"), m_connection);
    m_db.setDatabaseName(QStringLiteral(":memory:"));
    m_ready = m_db.open();
    if (!m_ready || !withLossTable)
      return;

    QSqlQuery q(m_db);
    m_ready =
      q.exec(QString::fromLatin1(kLossTableSql)) && q.exec(QString::fromLatin1(kLossIndexSql));
  }

  ~MemoryDb()
  {
    m_db.close();
    m_db = QSqlDatabase();
    QSqlDatabase::removeDatabase(m_connection);
  }

  MemoryDb(MemoryDb&&)                 = delete;
  MemoryDb(const MemoryDb&)            = delete;
  MemoryDb& operator=(MemoryDb&&)      = delete;
  MemoryDb& operator=(const MemoryDb&) = delete;

  [[nodiscard]] bool ready() const noexcept { return m_ready; }

  [[nodiscard]] QSqlDatabase& db() noexcept { return m_db; }

  /**
   * @brief Writes what the ledger holds the way the worker does: one row per entry, timed against
   *        @p baseline.
   */
  [[nodiscard]] int write(LossLedger& ledger,
                          int sessionId,
                          Clock::time_point baseline,
                          Clock::time_point noticed)
  {
    QSqlQuery insert(m_db);
    if (!insert.prepare(QString::fromLatin1(kLossInsertSql)))
      return -1;

    return ledger.drain(noticed, [&](const LossEntry& entry) {
      const auto elapsed = entry.noticed - baseline;
      const qint64 ns    = std::chrono::duration_cast<std::chrono::nanoseconds>(elapsed).count();
      return insertLossRow(insert, sessionId, ns, entry);
    });
  }

private:
  QString m_connection;
  QSqlDatabase m_db;
  bool m_ready = false;
};

/**
 * @brief The counters of one device plus the recorder's own queue, as one sample reads them.
 */
[[nodiscard]] std::vector<LossReading> readings(quint64 linkDropped, quint64 recorderOverruns)
{
  std::vector<LossReading> list;
  list.push_back(LossReading{LossSite::LinkQueue, kDevice, linkDropped});
  list.push_back(LossReading{LossSite::RecorderQueue, kNoLossSource, recorderOverruns});
  return list;
}

/**
 * @brief The total a session shows for @p site, or -1 when it has no such total.
 */
[[nodiscard]] const LossTotal* totalOf(const std::vector<LossTotal>& totals, const char* site)
{
  for (const auto& total : totals)
    if (total.site == QLatin1String(site))
      return &total;

  return nullptr;
}

}  // namespace

/**
 * @brief The loss lane of a session file (spec 0144 R3 to R5, R10): sampled totals become one
 *        record per site and second, a refused hand-off is carried, and a reader finds nothing
 *        in an archive that predates the table.
 */
class TstSessionLosses : public QObject {
  Q_OBJECT

private slots:
  void sampledLossBecomesOneRecordPerSiteAndSecond();
  void refusedHandOffIsCarriedIntoTheNextSample();
  void rebaseMakesEarlierLossInvisible();
  void fallingCounterCountsWhatItsNewOwnerLost();
  void counterFirstSeenMidSessionCountsFromZero();
  void totalsAreScopedToTheSession();
  void archiveWithoutTheTableReportsNothing();
  void siteNamesAndUnitsAreTheStoredContract();
};

void TstSessionLosses::sampledLossBecomesOneRecordPerSiteAndSecond()
{
  MemoryDb archive(QStringLiteral("ss_losses_records"), true);
  QVERIFY2(archive.ready(), "in-memory archive could not be created");

  const auto baseline = Clock::time_point{} + std::chrono::seconds(100);
  const auto second   = std::chrono::seconds(1);

  LossLedger ledger;
  ledger.rebase(readings(40, 10));

  ledger.sample(readings(45, 12));
  QCOMPARE(archive.write(ledger, kSession, baseline, baseline + 1 * second), 2);

  ledger.sample(readings(45, 12));
  QCOMPARE(archive.write(ledger, kSession, baseline, baseline + 2 * second), 0);

  ledger.sample(readings(46, 16));
  QCOMPARE(archive.write(ledger, kSession, baseline, baseline + 3 * second), 2);

  ledger.sample(readings(46, 19));
  QCOMPARE(archive.write(ledger, kSession, baseline, baseline + 4 * second), 1);
  QCOMPARE(ledger.pending(), quint64(0));

  const auto totals = sessionLossTotals(archive.db(), kSession);
  QCOMPARE(totals.size(), size_t{2});

  const auto* link = totalOf(totals, "link-queue");
  QVERIFY(link != nullptr);
  QCOMPARE(link->sourceId, kDevice);
  QCOMPARE(link->amount, qint64(6));
  QCOMPARE(link->records, qint64(2));
  QCOMPARE(link->unit, QStringLiteral("frames"));

  const auto* recorder = totalOf(totals, "recorder-queue");
  QVERIFY(recorder != nullptr);
  QCOMPARE(recorder->sourceId, -1);
  QCOMPARE(recorder->amount, qint64(9));
  QCOMPARE(recorder->records, qint64(3));
  QCOMPARE(recorder->unit, QStringLiteral("blocks"));

  QSqlQuery rows(archive.db());
  QVERIFY(rows.exec(QStringLiteral("SELECT noticed_ns FROM session_losses ORDER BY loss_id")));
  qint64 previous = 0;
  int count       = 0;
  while (rows.next()) {
    const qint64 ns = rows.value(0).toLongLong();
    QVERIFY(ns >= previous);
    QVERIFY(ns >= 1'000'000'000);
    previous = ns;
    ++count;
  }

  QCOMPARE(count, 5);
  QCOMPARE(previous, qint64(4'000'000'000));
}

void TstSessionLosses::refusedHandOffIsCarriedIntoTheNextSample()
{
  const auto noticed = Clock::time_point{} + std::chrono::seconds(5);
  const auto refuse  = [](const LossEntry&) {
    return false;
  };

  LossLedger ledger;
  ledger.rebase(readings(0, 0));

  ledger.sample(readings(0, 3));
  QCOMPARE(ledger.drain(noticed, refuse), 0);
  QCOMPARE(ledger.pending(), quint64(3));

  ledger.sample(readings(0, 8));
  QCOMPARE(ledger.drain(noticed, refuse), 0);
  QCOMPARE(ledger.pending(), quint64(8));

  ledger.sample(readings(0, 9));
  std::vector<LossEntry> taken;
  QCOMPARE(ledger.drain(noticed,
                        [&](const LossEntry& entry) {
                          taken.push_back(entry);
                          return true;
                        }),
           1);

  QCOMPARE(taken.size(), size_t{1});
  QCOMPARE(taken.front().amount, quint64(9));
  QCOMPARE(taken.front().site, LossSite::RecorderQueue);
  QCOMPARE(taken.front().sourceId, kNoLossSource);
  QCOMPARE(ledger.pending(), quint64(0));
}

void TstSessionLosses::rebaseMakesEarlierLossInvisible()
{
  LossLedger ledger;
  ledger.rebase(readings(500, 70));
  ledger.sample(readings(500, 70));
  QCOMPARE(ledger.pending(), quint64(0));

  ledger.sample(readings(503, 70));
  QCOMPARE(ledger.pending(), quint64(3));

  ledger.rebase(readings(503, 70));
  QCOMPARE(ledger.pending(), quint64(0));
}

void TstSessionLosses::fallingCounterCountsWhatItsNewOwnerLost()
{
  LossLedger ledger;
  ledger.rebase(readings(900, 0));

  ledger.sample(readings(4, 0));
  QCOMPARE(ledger.pending(), quint64(4));

  ledger.sample(readings(6, 0));
  QCOMPARE(ledger.pending(), quint64(6));
}

void TstSessionLosses::counterFirstSeenMidSessionCountsFromZero()
{
  LossLedger ledger;
  ledger.rebase(readings(10, 0));

  std::vector<LossReading> later = readings(10, 0);
  later.push_back(LossReading{LossSite::StreamBlock, 3, 2});
  ledger.sample(later);

  std::vector<LossEntry> taken;
  QCOMPARE(ledger.drain(Clock::time_point{},
                        [&](const LossEntry& entry) {
                          taken.push_back(entry);
                          return true;
                        }),
           1);

  QCOMPARE(taken.front().site, LossSite::StreamBlock);
  QCOMPARE(taken.front().sourceId, 3);
  QCOMPARE(taken.front().amount, quint64(2));
}

void TstSessionLosses::totalsAreScopedToTheSession()
{
  MemoryDb archive(QStringLiteral("ss_losses_scope"), true);
  QVERIFY2(archive.ready(), "in-memory archive could not be created");

  LossLedger first;
  first.rebase(readings(0, 0));
  first.sample(readings(2, 0));
  QCOMPARE(archive.write(first, kSession, Clock::time_point{}, Clock::time_point{}), 1);

  LossLedger second;
  second.rebase(readings(0, 0));
  second.sample(readings(0, 11));
  QCOMPARE(archive.write(second, kOtherSession, Clock::time_point{}, Clock::time_point{}), 1);

  const auto mine = sessionLossTotals(archive.db(), kSession);
  QCOMPARE(mine.size(), size_t{1});
  QCOMPARE(mine.front().site, QStringLiteral("link-queue"));
  QCOMPARE(mine.front().amount, qint64(2));

  QCOMPARE(sessionLossTotals(archive.db()).size(), size_t{2});

  QSqlQuery remove(archive.db());
  QVERIFY(remove.prepare(QStringLiteral("DELETE FROM session_losses WHERE session_id = ?")));
  remove.addBindValue(kSession);
  QVERIFY(remove.exec());
  QVERIFY(sessionLossTotals(archive.db(), kSession).empty());
  QCOMPARE(sessionLossTotals(archive.db(), kOtherSession).size(), size_t{1});
}

void TstSessionLosses::archiveWithoutTheTableReportsNothing()
{
  MemoryDb archive(QStringLiteral("ss_losses_legacy"), false);
  QVERIFY2(archive.ready(), "in-memory archive could not be created");

  QVERIFY(!archiveHasTable(archive.db(), QStringLiteral("session_losses")));
  QVERIFY(sessionLossTotals(archive.db(), kSession).empty());
  QVERIFY(sessionLossTotals(archive.db()).empty());
  QVERIFY(!archiveHasTable(archive.db(), QStringLiteral("session_losses")));
}

void TstSessionLosses::siteNamesAndUnitsAreTheStoredContract()
{
  QCOMPARE(QLatin1String(lossSiteName(LossSite::LinkQueue)), QLatin1String("link-queue"));
  QCOMPARE(QLatin1String(lossSiteName(LossSite::StreamBlock)), QLatin1String("stream-block"));
  QCOMPARE(QLatin1String(lossSiteName(LossSite::RecorderQueue)), QLatin1String("recorder-queue"));
  QCOMPARE(QLatin1String(lossSiteName(LossSite::RawQueue)), QLatin1String("raw-queue"));
  QCOMPARE(QLatin1String(lossSiteName(LossSite::SnapshotQueue)), QLatin1String("snapshot-queue"));

  QCOMPARE(QLatin1String(lossSiteUnit(LossSite::LinkQueue)), QLatin1String("frames"));
  QCOMPARE(QLatin1String(lossSiteUnit(LossSite::StreamBlock)), QLatin1String("blocks"));
  QCOMPARE(QLatin1String(lossSiteUnit(LossSite::RawQueue)), QLatin1String("chunks"));
  QCOMPARE(QLatin1String(lossSiteUnit(LossSite::SnapshotQueue)), QLatin1String("rows"));
}

QTEST_MAIN(TstSessionLosses)

#include "tst_session_losses.moc"
