/*
 * Serial Studio
 * https://serial-studio.com/
 *
 * Copyright (C) 2020-2026 Alex Spataru
 *
 * This file is dual-licensed:
 *
 * - Under the GNU GPLv3 (or later) for builds that exclude Pro modules.
 * - Under the Serial Studio Commercial License for builds that include
 *   any Pro functionality.
 *
 * You must comply with the terms of one of these licenses, depending
 * on your use case.
 *
 * For GPL terms, see <https://www.gnu.org/licenses/gpl-3.0.html>
 * For commercial terms, see LICENSES/LicenseRef-SerialStudio-Commercial.txt.
 *
 * SPDX-License-Identifier: GPL-3.0-or-later OR LicenseRef-SerialStudio-Commercial
 */

#include <QDir>
#include <QFile>
#include <QTemporaryDir>
#include <QTest>
#include <thread>

#include "Core/StartupTrace.h"

// Every test function begins its own start in a fresh QTemporaryDir and cleanup() cancels whatever
// a failed test left running, so Qt Test's declaration-order execution is never load-bearing.

/**
 * @brief Covers the startup recorder (spec 0137): how stages nest and follow each other, that it
 *        records nothing outside a running start, and that a start past its threshold leaves a
 *        report while it is still stuck and a final one when it ends.
 */
class TstStartupTrace : public QObject {
  Q_OBJECT

private slots:
  void cleanup();
  void scopesNestAndClose();
  void stepsFollowEachOther();
  void tableAndDepthAreBounded();
  void nothingIsRecordedOutsideARunningStart();
  void aFastStartWritesNothing();
  void aStuckStartLeavesAReportBeforeItEnds();
  void onlyTheNewestReportsAreKept();
  void aCancelledStartIsNeverReported();
};

//--------------------------------------------------------------------------------------------------
// Helpers
//--------------------------------------------------------------------------------------------------

/**
 * @brief Options for a start that reports into @p folder past @p thresholdMs and never samples.
 */
static Core::StartupTrace::Options testOptions(const QString& folder, const qint64 thresholdMs)
{
  Core::StartupTrace::Options options;
  options.thresholdMs   = thresholdMs;
  options.reportFolder  = folder;
  options.captureSample = false;
  return options;
}

/**
 * @brief The report files in @p folder, oldest first, without the samples saved beside them.
 */
static QStringList reportsIn(const QString& folder)
{
  QStringList reports;
  const QDir dir(folder);
  const auto entries = dir.entryList({QStringLiteral("startup-*.txt")}, QDir::Files, QDir::Name);
  for (const auto& entry : entries)
    if (!entry.endsWith(QStringLiteral(".sample.txt")))
      reports.append(dir.filePath(entry));

  return reports;
}

/**
 * @brief Waits up to two seconds for the first report in @p folder to hold text and returns it.
 */
static QString waitForReport(const QString& folder)
{
  for (int i = 0; i < 100; ++i) {
    QTest::qSleep(20);
    const auto reports = reportsIn(folder);
    if (reports.isEmpty())
      continue;

    QFile file(reports.first());
    if (!file.open(QIODevice::ReadOnly))
      continue;

    const auto text = QString::fromUtf8(file.readAll());
    if (!text.isEmpty())
      return text;
  }

  return {};
}

/**
 * @brief Opens @p levels scopes inside each other, deeper than the recorder's stack.
 */
static void nestScopes(const int levels)
{
  if (levels <= 0)
    return;

  const Core::StartupTrace::Scope scope("nested");
  nestScopes(levels - 1);
}

/**
 * @brief Leaves no start running between tests, whatever the last one did.
 */
void TstStartupTrace::cleanup()
{
  Core::StartupTrace::cancel();
  QVERIFY(!Core::StartupTrace::running());
}

//--------------------------------------------------------------------------------------------------
// Stages
//--------------------------------------------------------------------------------------------------

/**
 * @brief A scope inside a scope is one level deeper, and both are closed once they end.
 */
void TstStartupTrace::scopesNestAndClose()
{
  QTemporaryDir folder;
  QVERIFY(folder.isValid());
  Core::StartupTrace::begin(testOptions(folder.path(), 60000));
  QVERIFY(Core::StartupTrace::running());

  {
    const Core::StartupTrace::Scope outer("outer");
    const Core::StartupTrace::Scope inner("inner");
    const auto open = Core::StartupTrace::stages();
    QCOMPARE(static_cast<int>(open.size()), 2);
    QVERIFY(open.at(0).open);
    QVERIFY(open.at(1).open);
  }

  const auto stages = Core::StartupTrace::stages();
  QCOMPARE(static_cast<int>(stages.size()), 2);
  QCOMPARE(stages.at(0).name, QStringLiteral("outer"));
  QCOMPARE(stages.at(0).depth, 0);
  QCOMPARE(stages.at(1).name, QStringLiteral("inner"));
  QCOMPARE(stages.at(1).depth, 1);
  QVERIFY(!stages.at(0).open);
  QVERIFY(!stages.at(1).open);
  QVERIFY(stages.at(0).durationMs >= stages.at(1).durationMs);
}

/**
 * @brief A step ends at the next step on its level; steps inside a scope end with the scope and
 *        leave the step around it open.
 */
void TstStartupTrace::stepsFollowEachOther()
{
  QTemporaryDir folder;
  QVERIFY(folder.isValid());
  Core::StartupTrace::begin(testOptions(folder.path(), 60000));

  Core::StartupTrace::step("first");
  Core::StartupTrace::step("second");
  {
    const Core::StartupTrace::Scope scope("child");
    Core::StartupTrace::step("inside-one");
    Core::StartupTrace::step("inside-two");
  }

  auto stages = Core::StartupTrace::stages();
  QCOMPARE(static_cast<int>(stages.size()), 5);
  QVERIFY(!stages.at(0).open);
  QVERIFY(stages.at(1).open);
  QCOMPARE(stages.at(1).depth, 0);
  QCOMPARE(stages.at(2).name, QStringLiteral("child"));
  QCOMPARE(stages.at(2).depth, 1);
  QCOMPARE(stages.at(3).depth, 2);
  QCOMPARE(stages.at(4).depth, 2);
  QVERIFY(!stages.at(2).open);
  QVERIFY(!stages.at(3).open);
  QVERIFY(!stages.at(4).open);

  Core::StartupTrace::finish();
  stages = Core::StartupTrace::stages();
  QCOMPARE(static_cast<int>(stages.size()), 5);
  for (const auto& stage : std::as_const(stages))
    QVERIFY(!stage.open);

  QVERIFY(Core::StartupTrace::summary().finished);
}

/**
 * @brief More stages than the table holds, or deeper than the stack goes, are dropped instead of
 *        written past either bound.
 */
void TstStartupTrace::tableAndDepthAreBounded()
{
  QTemporaryDir folder;
  QVERIFY(folder.isValid());
  Core::StartupTrace::begin(testOptions(folder.path(), 60000));

  nestScopes(40);
  int deepest       = 0;
  const auto nested = Core::StartupTrace::stages();
  for (const auto& stage : nested)
    deepest = qMax(deepest, stage.depth);

  QVERIFY(!nested.isEmpty());
  QVERIFY(deepest < 39);

  for (int i = 0; i < 400; ++i)
    Core::StartupTrace::step("flood");

  const auto stages = Core::StartupTrace::stages();
  QVERIFY(stages.size() < 400);
  QVERIFY(!stages.isEmpty());
  Core::StartupTrace::finish();
  QVERIFY(Core::StartupTrace::summary().finished);
}

/**
 * @brief Before a start, after it finished, and on a thread that did not begin it, opening a
 *        stage records nothing.
 */
void TstStartupTrace::nothingIsRecordedOutsideARunningStart()
{
  const auto before = Core::StartupTrace::stages().size();
  {
    const Core::StartupTrace::Scope early("before-begin");
    Core::StartupTrace::step("before-begin-step");
  }

  QCOMPARE(Core::StartupTrace::stages().size(), before);

  QTemporaryDir folder;
  QVERIFY(folder.isValid());
  Core::StartupTrace::begin(testOptions(folder.path(), 60000));
  Core::StartupTrace::step("mine");

  std::thread foreign([] {
    const Core::StartupTrace::Scope scope("foreign");
    Core::StartupTrace::step("foreign-step");
  });
  foreign.join();
  QCOMPARE(static_cast<int>(Core::StartupTrace::stages().size()), 1);

  Core::StartupTrace::finish();
  {
    const Core::StartupTrace::Scope late("after-finish");
    Core::StartupTrace::step("after-finish-step");
  }

  const auto stages = Core::StartupTrace::stages();
  QCOMPARE(static_cast<int>(stages.size()), 1);
  QCOMPARE(stages.at(0).name, QStringLiteral("mine"));
}

//--------------------------------------------------------------------------------------------------
// Reports
//--------------------------------------------------------------------------------------------------

/**
 * @brief A start under its threshold is summarized but leaves no file behind.
 */
void TstStartupTrace::aFastStartWritesNothing()
{
  QTemporaryDir folder;
  QVERIFY(folder.isValid());
  Core::StartupTrace::begin(testOptions(folder.path(), 60000));
  Core::StartupTrace::step("quick");
  Core::StartupTrace::finish();

  const auto summary = Core::StartupTrace::summary();
  QVERIFY(summary.finished);
  QVERIFY(!summary.slow);
  QVERIFY(summary.reportPath.isEmpty());
  QVERIFY(reportsIn(folder.path()).isEmpty());
}

/**
 * @brief Past the threshold the watchdog writes the report while the stage is still open, naming
 *        it; finishing replaces that report with the final durations.
 */
void TstStartupTrace::aStuckStartLeavesAReportBeforeItEnds()
{
  QTemporaryDir folder;
  QVERIFY(folder.isValid());
  Core::StartupTrace::begin(testOptions(folder.path(), 50));

  {
    const Core::StartupTrace::Scope held("held-stage");
    const auto stuck = waitForReport(folder.path());
    QVERIFY(!stuck.isEmpty());
    QVERIFY(stuck.contains(QStringLiteral("still starting")));
    QVERIFY(stuck.contains(QStringLiteral("held-stage")));
    QVERIFY(stuck.contains(QStringLiteral("(running)")));
    QVERIFY(!Core::StartupTrace::summary().finished);
  }

  Core::StartupTrace::finish();
  const auto summary = Core::StartupTrace::summary();
  QVERIFY(summary.finished);
  QVERIFY(summary.slow);
  QCOMPARE(summary.slowestStage, QStringLiteral("held-stage"));
  QCOMPARE(static_cast<int>(reportsIn(folder.path()).size()), 1);
  QCOMPARE(QDir::cleanPath(summary.reportPath), QDir::cleanPath(reportsIn(folder.path()).first()));

  QFile file(summary.reportPath);
  QVERIFY(file.open(QIODevice::ReadOnly));
  const auto report = QString::fromUtf8(file.readAll());
  QVERIFY(report.contains(QStringLiteral("finished in")));
  QVERIFY(report.contains(QStringLiteral("held-stage")));
  QVERIFY(!report.contains(QStringLiteral("(running)")));
}

/**
 * @brief Six slow starts leave five reports, and the oldest goes together with the stack sample
 *        saved beside it.
 */
void TstStartupTrace::onlyTheNewestReportsAreKept()
{
  QTemporaryDir folder;
  QVERIFY(folder.isValid());

  QString firstSample;
  for (int i = 0; i < 6; ++i) {
    Core::StartupTrace::begin(testOptions(folder.path(), 20));
    QTest::qSleep(60);
    Core::StartupTrace::finish();
    if (i > 0)
      continue;

    const auto first = Core::StartupTrace::summary().reportPath;
    QVERIFY(first.endsWith(QStringLiteral(".txt")));
    firstSample = first.left(first.size() - 4) + QStringLiteral(".sample.txt");
    QFile sample(firstSample);
    QVERIFY(sample.open(QIODevice::WriteOnly));
    sample.write("sample");
  }

  QCOMPARE(static_cast<int>(reportsIn(folder.path()).size()), 5);
  QVERIFY(!QFile::exists(firstSample));
}

/**
 * @brief A cancelled start is forgotten: the watchdog writes nothing for it, however long the
 *        process then runs.
 */
void TstStartupTrace::aCancelledStartIsNeverReported()
{
  QTemporaryDir folder;
  QVERIFY(folder.isValid());
  Core::StartupTrace::begin(testOptions(folder.path(), 250));
  Core::StartupTrace::step("one-shot");
  Core::StartupTrace::cancel();

  QTest::qSleep(500);
  QVERIFY(!Core::StartupTrace::running());
  QVERIFY(Core::StartupTrace::stages().isEmpty());
  QVERIFY(reportsIn(folder.path()).isEmpty());
  QVERIFY(!Core::StartupTrace::summary().finished);
}

QTEST_APPLESS_MAIN(TstStartupTrace)

#include "tst_startup_trace.moc"
