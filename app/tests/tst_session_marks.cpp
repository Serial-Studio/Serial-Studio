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
#include <cmath>
#include <limits>
#include <QSqlDatabase>
#include <QSqlQuery>
#include <QTest>
#include <vector>

#include "Sessions/BlockReader.h"
#include "Sessions/SessionMarks.h"

// The session exporter is an application link (see tst_sessions_export_worker.cpp), so the mark
// lane is pinned through the pieces it is made of: the text limits, the time conversion, the one
// INSERT both workers run, the probing reader, and the edge finder behind marks from data. What
// only the exporter owns (the Mark N counter, the refusal with no session) is the integration
// suite's, tests/integration/test_session_marks.py.

using namespace Sessions;
using Clock = std::chrono::steady_clock;

namespace {

constexpr int kSession      = 3;
constexpr int kOtherSession = 4;

/**
 * @brief An in-memory archive on a private connection, with or without the marks table.
 */
class MemoryDb {
public:
  explicit MemoryDb(const QString& connection, bool withMarksTable) : m_connection(connection)
  {
    m_db = QSqlDatabase::addDatabase(QStringLiteral("QSQLITE"), m_connection);
    m_db.setDatabaseName(QStringLiteral(":memory:"));
    m_ready = m_db.open();
    if (!m_ready || !withMarksTable)
      return;

    QSqlQuery q(m_db);
    m_ready =
      q.exec(QString::fromLatin1(kMarkTableSql)) && q.exec(QString::fromLatin1(kMarkIndexSql));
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
   * @brief Stores one mark the way a worker does: prepared insert, time against @p baseline.
   */
  [[nodiscard]] bool place(int sessionId,
                           Clock::time_point baseline,
                           Clock::time_point stamped,
                           const QString& label,
                           const QString& note = QString(),
                           MarkOrigin origin   = MarkOrigin::Operator)
  {
    QSqlQuery insert(m_db);
    if (!insert.prepare(QString::fromLatin1(kMarkInsertSql)))
      return false;

    return insertMarkRow(insert, sessionId, markTimeNs(stamped, baseline), label, note, origin);
  }

private:
  QString m_connection;
  QSqlDatabase m_db;
  bool m_ready = false;
};

/**
 * @brief The indexes at which a finder reports an edge over numeric samples fed in order.
 */
[[nodiscard]] std::vector<int> numericEdges(MarkEdgeFinder& finder,
                                            const std::vector<double>& samples,
                                            int firstIndex = 0)
{
  std::vector<int> edges;
  int index = firstIndex;
  for (const double sample : samples) {
    if (finder.feed(true, sample, QString()))
      edges.push_back(index);

    ++index;
  }

  return edges;
}

/**
 * @brief The indexes at which a finder reports an edge over text samples fed in order.
 */
[[nodiscard]] std::vector<int> textEdges(MarkEdgeFinder& finder, const QStringList& samples)
{
  std::vector<int> edges;
  int index = 0;
  for (const auto& sample : samples) {
    if (finder.feed(false, 0.0, sample))
      edges.push_back(index);

    ++index;
  }

  return edges;
}

}  // namespace

/**
 * @brief The mark lane of a session file (spec 0146 R1, R7, R10, R11): marks land in the
 *        session's time base, bad text never reaches the file, a reader finds nothing in an
 *        archive that predates the table, and marks from data fall on the edges.
 */
class TstSessionMarks : public QObject {
  Q_OBJECT

private slots:
  void marksLandInTheSessionTimeBase();
  void stampBeforeTheSessionStartReadsAsTimeZero();
  void blankNameAndOverlongTextNeverReachTheFile();
  void emptyNoteIsStoredAsNoNote();
  void marksAreScopedToTheSessionAndOrderedByTime();
  void archiveWithoutTheTableListsNoMarks();
  void originNamesAreTheStoredContract();
  void entersValueMarksTheRisingEdgesOnly();
  void anyChangeMarksEveryStep();
  void firstSampleIsWhereTheDatasetStartedNotAChange();
  void foldedRunYieldsOneEdgeAtItsStart();
  void edgeOnABlockBoundaryIsFound();
  void textValuesEnterAndLeave();
  void typedNumberMatchesTheStoredOne();
};

void TstSessionMarks::marksLandInTheSessionTimeBase()
{
  MemoryDb archive(QStringLiteral("ss_marks_timebase"), true);
  QVERIFY2(archive.ready(), "in-memory archive could not be created");

  const auto baseline = Clock::time_point{} + std::chrono::seconds(500);
  QVERIFY(archive.place(kSession, baseline, baseline + std::chrono::seconds(1), "Mark 1"));
  QVERIFY(archive.place(kSession, baseline, baseline + std::chrono::milliseconds(2500), "Mark 2"));
  QVERIFY(archive.place(kSession, baseline, baseline + std::chrono::seconds(4), "Mark 3"));

  const auto marks = sessionMarks(archive.db(), kSession);
  QCOMPARE(marks.size(), size_t{3});
  QCOMPARE(marks[0].timestampNs, qint64{1'000'000'000});
  QCOMPARE(marks[1].timestampNs, qint64{2'500'000'000});
  QCOMPARE(marks[2].timestampNs, qint64{4'000'000'000});
  QCOMPARE(marks[0].label, QStringLiteral("Mark 1"));
  QCOMPARE(marks[1].label, QStringLiteral("Mark 2"));
  QCOMPARE(marks[2].label, QStringLiteral("Mark 3"));
  QCOMPARE(marks[0].origin, QStringLiteral("operator"));
  QVERIFY(marks[0].markId < marks[1].markId && marks[1].markId < marks[2].markId);
}

void TstSessionMarks::stampBeforeTheSessionStartReadsAsTimeZero()
{
  MemoryDb archive(QStringLiteral("ss_marks_zero"), true);
  QVERIFY2(archive.ready(), "in-memory archive could not be created");

  const auto baseline = Clock::time_point{} + std::chrono::seconds(500);
  QCOMPARE(markTimeNs(baseline - std::chrono::seconds(2), baseline), qint64{0});
  QCOMPARE(markTimeNs(baseline, baseline), qint64{0});
  QCOMPARE(markTimeNs(baseline + std::chrono::nanoseconds(7), baseline), qint64{7});

  QVERIFY(archive.place(kSession, baseline, baseline - std::chrono::seconds(2), "Early"));
  const auto marks = sessionMarks(archive.db(), kSession);
  QCOMPARE(marks.size(), size_t{1});
  QCOMPARE(marks[0].timestampNs, qint64{0});
}

void TstSessionMarks::blankNameAndOverlongTextNeverReachTheFile()
{
  MemoryDb archive(QStringLiteral("ss_marks_limits"), true);
  QVERIFY2(archive.ready(), "in-memory archive could not be created");

  const auto baseline = Clock::time_point{};
  const QString longestName(kMaxMarkLabel, QLatin1Char('n'));
  const QString longestNote(kMaxMarkNote, QLatin1Char('t'));

  QCOMPARE(markTextProblem(QString(), QString()), MarkProblem::BlankLabel);
  QCOMPARE(markTextProblem(QStringLiteral("   "), QString()), MarkProblem::BlankLabel);
  QCOMPARE(markTextProblem(longestName, longestNote), MarkProblem::None);
  QCOMPARE(markTextProblem(longestName + QLatin1Char('n'), QString()), MarkProblem::LabelTooLong);
  QCOMPARE(markTextProblem(QStringLiteral("ok"), longestNote + QLatin1Char('t')),
           MarkProblem::NoteTooLong);

  QVERIFY(!archive.place(kSession, baseline, baseline, QStringLiteral("  ")));
  QVERIFY(!archive.place(kSession, baseline, baseline, longestName + QLatin1Char('n')));
  QVERIFY(!archive.place(kSession, baseline, baseline, "ok", longestNote + QLatin1Char('t')));
  QVERIFY(!archive.place(-1, baseline, baseline, QStringLiteral("no session")));
  QVERIFY(sessionMarks(archive.db()).empty());

  QVERIFY(archive.place(kSession, baseline, baseline, longestName, longestNote));
  QCOMPARE(sessionMarks(archive.db()).size(), size_t{1});
  QVERIFY(!markProblemText(MarkProblem::BlankLabel).isEmpty());
  QVERIFY(markProblemText(MarkProblem::None).isEmpty());
}

void TstSessionMarks::emptyNoteIsStoredAsNoNote()
{
  MemoryDb archive(QStringLiteral("ss_marks_note"), true);
  QVERIFY2(archive.ready(), "in-memory archive could not be created");

  const auto baseline = Clock::time_point{};
  QVERIFY(archive.place(kSession, baseline, baseline, "Bare"));
  QVERIFY(archive.place(kSession, baseline, baseline + std::chrono::seconds(1), "Noted", "valve"));

  QSqlQuery q(archive.db());
  QVERIFY(q.exec(QStringLiteral("SELECT COUNT(*) FROM session_marks WHERE note IS NULL")));
  QVERIFY(q.next());
  QCOMPARE(q.value(0).toInt(), 1);

  const auto marks = sessionMarks(archive.db(), kSession);
  QCOMPARE(marks.size(), size_t{2});
  QVERIFY(marks[0].note.isEmpty());
  QCOMPARE(marks[1].note, QStringLiteral("valve"));
}

void TstSessionMarks::marksAreScopedToTheSessionAndOrderedByTime()
{
  MemoryDb archive(QStringLiteral("ss_marks_scope"), true);
  QVERIFY2(archive.ready(), "in-memory archive could not be created");

  const auto baseline = Clock::time_point{};
  const auto second   = std::chrono::seconds(1);
  QVERIFY(archive.place(kOtherSession, baseline, baseline + 9 * second, "other"));
  QVERIFY(archive.place(kSession, baseline, baseline + 5 * second, "late", {}, MarkOrigin::Data));
  QVERIFY(archive.place(kSession, baseline, baseline + 2 * second, "early", {}, MarkOrigin::Api));

  const auto mine = sessionMarks(archive.db(), kSession);
  QCOMPARE(mine.size(), size_t{2});
  QCOMPARE(mine[0].label, QStringLiteral("early"));
  QCOMPARE(mine[0].origin, QStringLiteral("api"));
  QCOMPARE(mine[1].label, QStringLiteral("late"));
  QCOMPARE(mine[1].origin, QStringLiteral("data"));

  const auto all = sessionMarks(archive.db());
  QCOMPARE(all.size(), size_t{3});
  QCOMPARE(all[0].sessionId, kSession);
  QCOMPARE(all[2].sessionId, kOtherSession);
  QVERIFY(sessionMarks(archive.db(), 99).empty());
}

void TstSessionMarks::archiveWithoutTheTableListsNoMarks()
{
  MemoryDb archive(QStringLiteral("ss_marks_absent"), false);
  QVERIFY2(archive.ready(), "in-memory archive could not be created");

  QVERIFY(!archiveHasTable(archive.db(), QStringLiteral("session_marks")));
  QVERIFY(sessionMarks(archive.db(), kSession).empty());
  QVERIFY(sessionMarks(archive.db()).empty());
}

void TstSessionMarks::originNamesAreTheStoredContract()
{
  QCOMPARE(QLatin1String(markOriginName(MarkOrigin::Operator)), QLatin1String("operator"));
  QCOMPARE(QLatin1String(markOriginName(MarkOrigin::Api)), QLatin1String("api"));
  QCOMPARE(QLatin1String(markOriginName(MarkOrigin::Data)), QLatin1String("data"));
  QCOMPARE(kMaxMarkLabel, 128);
  QCOMPARE(kMaxMarkNote, 4096);
  QCOMPARE(kMaxMarksPerSession, 10000);
  QCOMPARE(kMaxMarksPerRequest, 1000);
}

void TstSessionMarks::entersValueMarksTheRisingEdgesOnly()
{
  MarkEdgeFinder finder(MarkEdgeMode::EntersNumber, 1.0, QString());
  const auto edges = numericEdges(finder, {0.0, 1.0, 0.0, 1.0});
  QCOMPARE(edges, (std::vector<int>{1, 3}));
}

void TstSessionMarks::anyChangeMarksEveryStep()
{
  MarkEdgeFinder finder(MarkEdgeMode::AnyChange, 0.0, QString());
  const auto edges = numericEdges(finder, {0.0, 1.0, 0.0, 1.0});
  QCOMPARE(edges, (std::vector<int>{1, 2, 3}));
}

void TstSessionMarks::firstSampleIsWhereTheDatasetStartedNotAChange()
{
  MarkEdgeFinder entering(MarkEdgeMode::EntersNumber, 1.0, QString());
  QCOMPARE(numericEdges(entering, {1.0, 1.0, 0.0, 1.0}), (std::vector<int>{3}));

  MarkEdgeFinder changing(MarkEdgeMode::AnyChange, 0.0, QString());
  QCOMPARE(numericEdges(changing, {5.0}), (std::vector<int>{}));
}

void TstSessionMarks::foldedRunYieldsOneEdgeAtItsStart()
{
  const std::vector<double> samples = {0.0, 0.0, 0.0, 1.0, 1.0, 1.0, 1.0, 0.0, 0.0};

  MarkEdgeFinder entering(MarkEdgeMode::EntersNumber, 1.0, QString());
  QCOMPARE(numericEdges(entering, samples), (std::vector<int>{3}));

  MarkEdgeFinder changing(MarkEdgeMode::AnyChange, 0.0, QString());
  QCOMPARE(numericEdges(changing, samples), (std::vector<int>{3, 7}));
}

void TstSessionMarks::edgeOnABlockBoundaryIsFound()
{
  MarkEdgeFinder finder(MarkEdgeMode::EntersNumber, 1.0, QString());
  const auto first  = numericEdges(finder, {0.0, 0.0, 0.0}, 0);
  const auto second = numericEdges(finder, {1.0, 1.0, 0.0}, 3);
  const auto third  = numericEdges(finder, {1.0}, 6);

  QVERIFY(first.empty());
  QCOMPARE(second, (std::vector<int>{3}));
  QCOMPARE(third, (std::vector<int>{6}));
}

void TstSessionMarks::textValuesEnterAndLeave()
{
  const QStringList samples = {"IDLE", "RUN", "RUN", "IDLE", "RUN"};

  MarkEdgeFinder entering(MarkEdgeMode::EntersText, 0.0, QStringLiteral("RUN"));
  QCOMPARE(textEdges(entering, samples), (std::vector<int>{1, 4}));

  MarkEdgeFinder changing(MarkEdgeMode::AnyChange, 0.0, QString());
  QCOMPARE(textEdges(changing, samples), (std::vector<int>{1, 3, 4}));

  MarkEdgeFinder mixed(MarkEdgeMode::AnyChange, 0.0, QString());
  QVERIFY(!mixed.feed(true, 1.0, QString()));
  QVERIFY(mixed.feed(false, 0.0, QStringLiteral("1")));
  QVERIFY(mixed.feed(true, 1.0, QString()));

  MarkEdgeFinder numberRule(MarkEdgeMode::EntersNumber, 1.0, QString());
  QVERIFY(!numberRule.feed(true, 0.0, QString()));
  QVERIFY(!numberRule.feed(false, 0.0, QStringLiteral("1")));
}

void TstSessionMarks::typedNumberMatchesTheStoredOne()
{
  const double nan = std::numeric_limits<double>::quiet_NaN();
  QVERIFY(MarkEdgeFinder::sameNumber(0.1 + 0.2, 0.3));
  QVERIFY(MarkEdgeFinder::sameNumber(1e12, 1e12 + 1.0));
  QVERIFY(!MarkEdgeFinder::sameNumber(1.0, 1.001));
  QVERIFY(MarkEdgeFinder::sameNumber(nan, nan));
  QVERIFY(!MarkEdgeFinder::sameNumber(nan, 0.0));

  MarkEdgeFinder entering(MarkEdgeMode::EntersNumber, 0.3, QString());
  QCOMPARE(numericEdges(entering, {0.0, 0.1 + 0.2, 0.0}), (std::vector<int>{1}));

  MarkEdgeFinder changing(MarkEdgeMode::AnyChange, 0.0, QString());
  QCOMPARE(numericEdges(changing, {nan, nan, 1.0, nan}), (std::vector<int>{2, 3}));
}

QTEST_MAIN(TstSessionMarks)

#include "tst_session_marks.moc"
