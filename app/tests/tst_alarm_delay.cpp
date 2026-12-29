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

#include <array>
#include <QTest>

#include "UI/AlarmDelay.h"

//--------------------------------------------------------------------------------------------------
// Fixture: three bands by index. 0 is a Warning band, 1 a Critical band above it, 2 an Ok band;
// kNone is "no band contains the value". The delay is two seconds unless a test says otherwise.
//--------------------------------------------------------------------------------------------------

static constexpr int kWarning                 = 0;
static constexpr int kCritical                = 1;
static constexpr int kOk                      = 2;
static constexpr int kNone                    = -1;
static constexpr std::int64_t kDelayMs        = 2000;
static constexpr std::array<int, 3> kSeverity = {2, 3, 1};

/**
 * @brief The slice of the monitor's tracker the rule needs: the remembered state and the band
 *        last reported.
 */
struct Dataset {
  UI::AlarmDelay::State state;
  int active;
  std::int64_t deadlineMs;
};

[[nodiscard]] static constexpr int severityOf(int band) noexcept
{
  return band < 0 ? -1 : kSeverity[static_cast<size_t>(band)];
}

[[nodiscard]] static constexpr Dataset fresh(int active = kNone) noexcept
{
  return Dataset{UI::AlarmDelay::idle(), active, -1};
}

/**
 * @brief Feeds one sample the way the monitor does and adopts the reported band.
 */
[[nodiscard]] static constexpr int feed(Dataset& dataset,
                                        int candidate,
                                        std::int64_t nowMs,
                                        std::int64_t delayMs = kDelayMs) noexcept
{
  const auto decision = UI::AlarmDelay::step(dataset.state,
                                             dataset.active,
                                             severityOf(dataset.active),
                                             candidate,
                                             severityOf(candidate),
                                             delayMs,
                                             nowMs);
  dataset.active      = decision.band;
  dataset.deadlineMs  = decision.deadlineMs;
  return decision.band;
}

class AlarmDelayTests : public QObject {
  Q_OBJECT

private slots:
  void zeroDelayIsTheIdentity();
  void spikeShorterThanTheDelayRaisesNothing();
  void stayRaisesOnceAtTheDelay();
  void warningThenCriticalSettleOnTheirOwnClocks();
  void straightToCriticalWaitsOneDelay();
  void timeAtCriticalCountsTowardWarning();
  void stepDownIsImmediate();
  void leavingCancelsThePendingStep();
  void nonAlarmBandIsImmediate();
  void activeBandIsKeptWhileAStepWaits();
  void ruleIsConstexpr();
};

void AlarmDelayTests::zeroDelayIsTheIdentity()
{
  auto dataset                      = fresh();
  const std::array<int, 7> sequence = {kNone, kWarning, kCritical, kWarning, kNone, kOk, kCritical};
  std::int64_t now                  = 0;
  for (const int candidate : sequence) {
    QCOMPARE(feed(dataset, candidate, now, 0), candidate);
    QCOMPARE(dataset.deadlineMs, std::int64_t{-1});
    now += 16;
  }
}

void AlarmDelayTests::spikeShorterThanTheDelayRaisesNothing()
{
  auto dataset = fresh();
  QCOMPARE(feed(dataset, kCritical, 0), kNone);
  QCOMPARE(dataset.deadlineMs, kDelayMs);
  QCOMPARE(feed(dataset, kCritical, 480), kNone);
  QCOMPARE(feed(dataset, kNone, 500), kNone);
  QCOMPARE(dataset.deadlineMs, std::int64_t{-1});
  QCOMPARE(feed(dataset, kNone, 5000), kNone);
}

void AlarmDelayTests::stayRaisesOnceAtTheDelay()
{
  auto dataset = fresh();
  QCOMPARE(feed(dataset, kWarning, 100), kNone);
  QCOMPARE(dataset.deadlineMs, std::int64_t{2100});
  QCOMPARE(feed(dataset, kWarning, 2099), kNone);
  QCOMPARE(feed(dataset, kWarning, 2100), kWarning);
  QCOMPARE(dataset.deadlineMs, std::int64_t{-1});
  QCOMPARE(feed(dataset, kWarning, 9000), kWarning);
  QCOMPARE(dataset.deadlineMs, std::int64_t{-1});
}

void AlarmDelayTests::warningThenCriticalSettleOnTheirOwnClocks()
{
  auto dataset = fresh();
  QCOMPARE(feed(dataset, kWarning, 0), kNone);
  QCOMPARE(feed(dataset, kCritical, 1000), kNone);
  QCOMPARE(dataset.deadlineMs, std::int64_t{2000});

  QCOMPARE(feed(dataset, kCritical, 2000), kWarning);
  QCOMPARE(dataset.deadlineMs, std::int64_t{3000});
  QCOMPARE(feed(dataset, kCritical, 2999), kWarning);
  QCOMPARE(feed(dataset, kCritical, 3000), kCritical);
  QCOMPARE(dataset.deadlineMs, std::int64_t{-1});
}

void AlarmDelayTests::straightToCriticalWaitsOneDelay()
{
  auto dataset = fresh();
  QCOMPARE(feed(dataset, kCritical, 0), kNone);
  QCOMPARE(dataset.deadlineMs, std::int64_t{2000});
  QCOMPARE(feed(dataset, kCritical, 1999), kNone);
  QCOMPARE(feed(dataset, kCritical, 2000), kCritical);
}

void AlarmDelayTests::timeAtCriticalCountsTowardWarning()
{
  auto dataset = fresh();
  QCOMPARE(feed(dataset, kCritical, 0), kNone);
  QCOMPARE(feed(dataset, kWarning, 1000), kNone);
  QCOMPARE(dataset.deadlineMs, std::int64_t{2000});
  QCOMPARE(feed(dataset, kWarning, 2000), kWarning);
}

void AlarmDelayTests::stepDownIsImmediate()
{
  auto dataset = fresh();
  QCOMPARE(feed(dataset, kCritical, 0), kNone);
  QCOMPARE(feed(dataset, kCritical, 2000), kCritical);

  QCOMPARE(feed(dataset, kWarning, 2016), kWarning);
  QCOMPARE(dataset.deadlineMs, std::int64_t{-1});
  QCOMPARE(feed(dataset, kNone, 2032), kNone);
  QCOMPARE(dataset.deadlineMs, std::int64_t{-1});
}

void AlarmDelayTests::leavingCancelsThePendingStep()
{
  auto dataset = fresh();
  QCOMPARE(feed(dataset, kWarning, 0), kNone);
  QCOMPARE(feed(dataset, kNone, 500), kNone);
  QCOMPARE(feed(dataset, kWarning, 600), kNone);
  QCOMPARE(dataset.deadlineMs, std::int64_t{2600});
  QCOMPARE(feed(dataset, kWarning, 2100), kNone);
  QCOMPARE(feed(dataset, kWarning, 2600), kWarning);
}

void AlarmDelayTests::nonAlarmBandIsImmediate()
{
  auto dataset = fresh();
  QCOMPARE(feed(dataset, kOk, 0), kOk);
  QCOMPARE(dataset.deadlineMs, std::int64_t{-1});
  QCOMPARE(feed(dataset, kNone, 16), kNone);
}

void AlarmDelayTests::activeBandIsKeptWhileAStepWaits()
{
  auto dataset = fresh(kOk);
  QCOMPARE(feed(dataset, kCritical, 0), kOk);
  QCOMPARE(feed(dataset, kCritical, 1000), kOk);
  QCOMPARE(feed(dataset, kCritical, 2000), kCritical);
}

void AlarmDelayTests::ruleIsConstexpr()
{
  static constexpr auto settled = [] {
    auto dataset = fresh();
    (void)feed(dataset, kWarning, 0);
    return feed(dataset, kWarning, kDelayMs);
  }();
  static_assert(settled == kWarning);
  QVERIFY(true);
}

QTEST_APPLESS_MAIN(AlarmDelayTests)
#include "tst_alarm_delay.moc"
