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

#include <atomic>
#include <cstdlib>
#include <new>
#include <QtTest>

#include "Misc/FramePacingMeter.h"
#include "sanitizer_features.h"

using Misc::FramePacingMeter;

static constexpr qint64 kMs         = 1'000'000;
static constexpr qint64 kTickNs     = 16 * kMs;
static constexpr qint64 kSlowTickNs = 33 * kMs;
static constexpr qint64 kGapNs      = 40 * kMs;
static constexpr int kTicks         = 100;
static constexpr int kSteadyCalls   = 10000;
static std::atomic<long> g_allocations{0};

#if !SS_TSAN_ACTIVE

/**
 * @brief Counting replacement for the TU's global operator new, so the spec-0145 case can assert
 *        that recording a tick, an update and a frame never touches the heap.
 */
void* operator new(std::size_t size)
{
  g_allocations.fetch_add(1, std::memory_order_relaxed);
  if (void* p = std::malloc(size ? size : 1))
    return p;

  throw std::bad_alloc();
}

/**
 * @brief Matching delete for the counting operator new.
 */
void operator delete(void* p) noexcept
{
  std::free(p);
}

/**
 * @brief Matching sized delete for the counting operator new.
 */
void operator delete(void* p, std::size_t) noexcept
{
  std::free(p);
}

#endif

/**
 * @brief The dashboard pacing figures (spec 0145 AC1, AC2, AC6): which ticks and frames are late,
 *        what the ten-second window forgets, and that recording allocates nothing.
 */
class TstFramePacing : public QObject {
  Q_OBJECT

private slots:
  void threeLongGapsAreThreeLateTicks();
  void recentWindowForgetsAGapAfterTenSeconds();
  void sameSeriesJudgedAtThirtyHertzIsNeverLate();
  void tickAtOneAndAHalfPeriodsIsNotLate();
  void tickAfterARateChangeIsCountedButNotJudged();
  void frameWithNothingPendingIsIgnored();
  void twoUpdatesBeforeOneFrameCountOnceFromTheFirst();
  void frameAtTwoPeriodsIsNotLate();
  void changeNoFrameTookWithinASecondIsAbandoned();
  void droppedChangeMeasuresNothing();
  void resetForgetsFiguresAndThePendingUpdate();
  void recordingDoesNotAllocate();

private:
  /**
   * @brief Feeds kTicks ticks one period apart, with a 40 ms interval before ticks 20, 50, 80.
   */
  static qint64 feed(FramePacingMeter& meter, qint64 startNs)
  {
    qint64 now = startNs;
    for (int i = 0; i < kTicks; ++i) {
      const bool gap  = i == 20 || i == 50 || i == 80;
      now            += gap ? kGapNs : kTickNs;
      meter.noteTick(now);
    }

    return now;
  }
};

/**
 * @brief AC1: at 60 Hz a 40 ms interval is past one and a half periods, so each of the three
 *        gaps is one late tick, and the longest interval is the gap.
 */
void TstFramePacing::threeLongGapsAreThreeLateTicks()
{
  FramePacingMeter meter;
  meter.setPeriodNs(kTickNs);
  (void)feed(meter, 0);

  const auto total = meter.total();
  QCOMPARE(total.ticks, quint64{kTicks});
  QCOMPARE(total.lateTicks, quint64{3});
  QCOMPARE(total.worstTickNs, kGapNs);
  QCOMPARE(total.frames, quint64{0});

  const auto recent = meter.recent();
  QCOMPARE(recent.ticks, quint64{kTicks});
  QCOMPARE(recent.lateTicks, quint64{3});
  QCOMPARE(recent.worstTickNs, kGapNs);
}

/**
 * @brief AC1: the bucket holding the gaps is still one of the ten after nine rotations and is
 *        dropped by the tenth; the totals keep it.
 */
void TstFramePacing::recentWindowForgetsAGapAfterTenSeconds()
{
  FramePacingMeter meter;
  meter.setPeriodNs(kTickNs);
  (void)feed(meter, 0);

  for (int second = 1; second < FramePacingMeter::kBuckets; ++second)
    meter.rotate();

  QCOMPARE(meter.recent().lateTicks, quint64{3});

  meter.rotate();
  const auto recent = meter.recent();
  QCOMPARE(recent.ticks, quint64{0});
  QCOMPARE(recent.lateTicks, quint64{0});
  QCOMPARE(recent.worstTickNs, qint64{0});
  QCOMPARE(meter.total().lateTicks, quint64{3});
  QCOMPARE(meter.total().worstTickNs, kGapNs);
}

/**
 * @brief AC1: the same tick times against a 33 ms period hold no interval past 49.5 ms.
 */
void TstFramePacing::sameSeriesJudgedAtThirtyHertzIsNeverLate()
{
  FramePacingMeter meter;
  meter.setPeriodNs(kSlowTickNs);
  (void)feed(meter, 0);

  QCOMPARE(meter.periodNs(), kSlowTickNs);
  QCOMPARE(meter.total().ticks, quint64{kTicks});
  QCOMPARE(meter.total().lateTicks, quint64{0});
  QCOMPARE(meter.total().worstTickNs, kGapNs);
}

/**
 * @brief The late rule is strict: exactly one and a half periods is on time.
 */
void TstFramePacing::tickAtOneAndAHalfPeriodsIsNotLate()
{
  FramePacingMeter meter;
  meter.setPeriodNs(kTickNs);
  meter.noteTick(0);
  meter.noteTick(24 * kMs);
  QCOMPARE(meter.total().lateTicks, quint64{0});

  meter.noteTick(48 * kMs + 1);
  QCOMPARE(meter.total().lateTicks, quint64{1});
  QCOMPARE(meter.total().worstTickNs, 24 * kMs + 1);
}

/**
 * @brief R6: the interval that straddles a rate change belongs to neither period, so its tick is
 *        counted and not judged; the next one is judged against the new period.
 */
void TstFramePacing::tickAfterARateChangeIsCountedButNotJudged()
{
  FramePacingMeter meter;
  meter.setPeriodNs(100 * kMs);
  meter.noteTick(0);
  meter.noteTick(100 * kMs);
  QCOMPARE(meter.total().lateTicks, quint64{0});

  meter.setPeriodNs(kTickNs);
  meter.noteTick(200 * kMs);
  QCOMPARE(meter.total().ticks, quint64{3});
  QCOMPARE(meter.total().lateTicks, quint64{0});
  QCOMPARE(meter.total().worstTickNs, 100 * kMs);

  meter.noteTick(216 * kMs);
  QCOMPARE(meter.total().lateTicks, quint64{0});

  meter.noteTick(246 * kMs);
  QCOMPARE(meter.total().lateTicks, quint64{1});
}

/**
 * @brief AC2: a presented frame measures a wait only when a dashboard change is pending, so an
 *        idle dashboard and a second frame after one change record nothing.
 */
void TstFramePacing::frameWithNothingPendingIsIgnored()
{
  FramePacingMeter meter;
  meter.setPeriodNs(kTickNs);
  meter.noteFrame(10 * kMs);
  QCOMPARE(meter.total().frames, quint64{0});

  meter.noteUpdate(20 * kMs);
  meter.noteFrame(28 * kMs);
  QCOMPARE(meter.total().frames, quint64{1});
  QCOMPARE(meter.total().lateFrames, quint64{0});
  QCOMPARE(meter.total().worstFrameNs, 8 * kMs);

  meter.noteFrame(44 * kMs);
  QCOMPARE(meter.total().frames, quint64{1});
  QCOMPARE(meter.recent().frames, quint64{1});
  QCOMPARE(meter.recent().worstFrameNs, 8 * kMs);
}

/**
 * @brief AC2: the wait runs from the oldest change no frame has shown, time zero included.
 */
void TstFramePacing::twoUpdatesBeforeOneFrameCountOnceFromTheFirst()
{
  FramePacingMeter meter;
  meter.setPeriodNs(kTickNs);
  meter.noteUpdate(0);
  meter.noteUpdate(16 * kMs);
  meter.noteFrame(50 * kMs);

  const auto total = meter.total();
  QCOMPARE(total.frames, quint64{1});
  QCOMPARE(total.lateFrames, quint64{1});
  QCOMPARE(total.worstFrameNs, 50 * kMs);

  meter.noteUpdate(60 * kMs);
  meter.noteFrame(70 * kMs);
  QCOMPARE(meter.total().frames, quint64{2});
  QCOMPARE(meter.total().lateFrames, quint64{1});
  QCOMPARE(meter.total().worstFrameNs, 50 * kMs);
}

/**
 * @brief The late rule for a frame is strict: exactly two periods is on time.
 */
void TstFramePacing::frameAtTwoPeriodsIsNotLate()
{
  FramePacingMeter meter;
  meter.setPeriodNs(kTickNs);
  meter.noteUpdate(0);
  meter.noteFrame(32 * kMs);
  QCOMPARE(meter.total().lateFrames, quint64{0});

  meter.noteUpdate(100 * kMs);
  meter.noteFrame(132 * kMs + 1);
  QCOMPARE(meter.total().lateFrames, quint64{1});
}

/**
 * @brief R7: a change no frame showed for over a second was not being drawn, so the stamp moves
 *        to the newer change and the wait is measured from there; a younger stamp is kept.
 */
void TstFramePacing::changeNoFrameTookWithinASecondIsAbandoned()
{
  FramePacingMeter meter;
  meter.setPeriodNs(kTickNs);
  meter.noteUpdate(0);
  meter.noteUpdate(FramePacingMeter::kAbandonNs);
  meter.noteUpdate(FramePacingMeter::kAbandonNs + 1);
  meter.noteFrame(FramePacingMeter::kAbandonNs + 1 + 10 * kMs);

  QCOMPARE(meter.total().frames, quint64{1});
  QCOMPARE(meter.total().lateFrames, quint64{0});
  QCOMPARE(meter.total().worstFrameNs, 10 * kMs);

  meter.noteUpdate(5 * FramePacingMeter::kAbandonNs);
  meter.noteUpdate(6 * FramePacingMeter::kAbandonNs);
  meter.noteFrame(6 * FramePacingMeter::kAbandonNs + kMs);
  QCOMPARE(meter.total().frames, quint64{2});
  QCOMPARE(meter.total().lateFrames, quint64{1});
  QCOMPARE(meter.total().worstFrameNs, FramePacingMeter::kAbandonNs + kMs);
}

/**
 * @brief R7: a change dropped while the window is hidden is not timed when a frame returns.
 */
void TstFramePacing::droppedChangeMeasuresNothing()
{
  FramePacingMeter meter;
  meter.setPeriodNs(kTickNs);
  meter.noteUpdate(0);
  meter.dropPending();
  meter.noteFrame(500 * kMs);
  QCOMPARE(meter.total().frames, quint64{0});

  meter.noteUpdate(600 * kMs);
  meter.noteFrame(610 * kMs);
  QCOMPARE(meter.total().frames, quint64{1});
  QCOMPARE(meter.total().worstFrameNs, 10 * kMs);
}

/**
 * @brief R3: a reset (a link opening) starts every figure again, drops a pending change and does
 *        not judge the next tick against one from before it.
 */
void TstFramePacing::resetForgetsFiguresAndThePendingUpdate()
{
  FramePacingMeter meter;
  meter.setPeriodNs(kTickNs);
  const qint64 end = feed(meter, 0);
  meter.noteUpdate(end);
  meter.reset();

  meter.noteFrame(end + kTickNs);
  meter.noteTick(end + 500 * kMs);
  const auto total = meter.total();
  QCOMPARE(total.frames, quint64{0});
  QCOMPARE(total.ticks, quint64{1});
  QCOMPARE(total.lateTicks, quint64{0});
  QCOMPARE(total.worstTickNs, qint64{0});
  QCOMPARE(meter.recent().ticks, quint64{1});
  QCOMPARE(meter.periodNs(), kTickNs);
}

/**
 * @brief AC6: a tick, an update, a frame and a rotation allocate nothing, which is what lets the
 *        frame call run on the render thread.
 */
void TstFramePacing::recordingDoesNotAllocate()
{
  if (SS_TSAN_ACTIVE)
    QSKIP("the counting operator new is not linked under ThreadSanitizer");

  FramePacingMeter meter;
  meter.setPeriodNs(kTickNs);

  const long before = g_allocations.load(std::memory_order_relaxed);
  qint64 now        = 0;
  for (int i = 0; i < kSteadyCalls; ++i) {
    now += kTickNs;
    meter.noteTick(now);
    meter.noteUpdate(now);
    meter.noteFrame(now + kMs);
    if (i % 60 == 0)
      meter.rotate();
  }

  const quint64 frames = meter.total().frames;
  QCOMPARE(g_allocations.load(std::memory_order_relaxed) - before, 0L);
  QCOMPARE(frames, quint64{kSteadyCalls});
}

QTEST_APPLESS_MAIN(TstFramePacing)
#include "tst_frame_pacing.moc"
