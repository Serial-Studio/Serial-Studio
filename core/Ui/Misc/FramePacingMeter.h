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

#pragma once

#include <array>
#include <atomic>
#include <cstddef>
#include <QtGlobal>

namespace Misc {

/**
 * @brief One set of pacing figures: display ticks and the frames presented after a changed tick.
 */
struct PacingFigures {
  quint64 ticks;
  quint64 lateTicks;
  qint64 worstTickNs;
  quint64 frames;
  quint64 lateFrames;
  qint64 worstFrameNs;
};

/**
 * @brief Dashboard pacing counters (spec 0145): late display ticks and the wait from a changed
 *        tick to the next presented frame, in total and over ten seconds. noteFrame() runs on
 *        the RENDER THREAD, the rest on the interface thread: never give noteFrame() a Qt
 *        object, a lock, a log line or an assertion. Nothing allocates; the caller owns time.
 */
class FramePacingMeter {
public:
  static constexpr int kBuckets            = 10;
  static constexpr qint64 kNoPending       = -1;
  static constexpr qint64 kDefaultPeriodNs = 16'000'000;
  static constexpr qint64 kAbandonNs       = 1'000'000'000;

  FramePacingMeter() noexcept;
  FramePacingMeter(const FramePacingMeter&)            = delete;
  FramePacingMeter& operator=(const FramePacingMeter&) = delete;

  [[nodiscard]] qint64 periodNs() const noexcept;
  [[nodiscard]] PacingFigures total() const noexcept;
  [[nodiscard]] PacingFigures recent() const noexcept;

  void reset() noexcept;
  void rotate() noexcept;
  void setPeriodNs(qint64 periodNs) noexcept;
  void noteTick(qint64 nowNs) noexcept;
  void noteUpdate(qint64 nowNs) noexcept;
  void dropPending() noexcept;
  void noteFrame(qint64 nowNs) noexcept;

private:
  static constexpr std::size_t kCacheLine = 64;

  struct Cell {
    quint64 ticks;
    quint64 lateTicks;
    qint64 worstTickNs;
    alignas(kCacheLine) std::atomic<quint64> frames;
    alignas(kCacheLine) std::atomic<quint64> lateFrames;
    alignas(kCacheLine) std::atomic<qint64> worstFrameNs;
  };

  static void clear(Cell& cell) noexcept;
  static void raise(std::atomic<qint64>& worst, qint64 value) noexcept;
  static void add(PacingFigures& sum, const Cell& cell) noexcept;

  std::array<Cell, kBuckets> m_recent;
  Cell m_total;
  alignas(kCacheLine) std::atomic<qint64> m_periodNs;
  alignas(kCacheLine) std::atomic<qint64> m_pendingNs;
  alignas(kCacheLine) std::atomic<int> m_bucket;
  qint64 m_lastTickNs;
  bool m_haveTick;
};

//--------------------------------------------------------------------------------------------------
// Construction and reset
//--------------------------------------------------------------------------------------------------

/**
 * @brief Starts empty, judging against a 60 Hz display tick until told the real period.
 */
inline FramePacingMeter::FramePacingMeter() noexcept
  : m_periodNs(kDefaultPeriodNs)
  , m_pendingNs(kNoPending)
  , m_bucket(0)
  , m_lastTickNs(0)
  , m_haveTick(false)
{
  reset();
}

/**
 * @brief Zeroes one set of counters.
 */
inline void FramePacingMeter::clear(Cell& cell) noexcept
{
  cell.ticks       = 0;
  cell.lateTicks   = 0;
  cell.worstTickNs = 0;
  cell.frames.store(0, std::memory_order_relaxed);
  cell.lateFrames.store(0, std::memory_order_relaxed);
  cell.worstFrameNs.store(0, std::memory_order_relaxed);
}

/**
 * @brief Forgets every figure and the pending update, and stops judging the next tick against a
 *        tick from before the reset. Interface thread.
 */
inline void FramePacingMeter::reset() noexcept
{
  for (auto& cell : m_recent)
    clear(cell);

  clear(m_total);
  m_pendingNs.store(kNoPending, std::memory_order_relaxed);
  m_haveTick = false;
}

/**
 * @brief Opens the next one-second bucket, dropping the one that is now ten seconds old.
 *        Interface thread, once a second.
 */
inline void FramePacingMeter::rotate() noexcept
{
  const int next = (m_bucket.load(std::memory_order_relaxed) + 1) % kBuckets;
  clear(m_recent[static_cast<size_t>(next)]);
  m_bucket.store(next, std::memory_order_relaxed);
}

/**
 * @brief Sets the tick period ticks and frames are judged against. The tick after a change is
 *        counted and not judged: its interval straddles two timer rates. Interface thread.
 */
inline void FramePacingMeter::setPeriodNs(qint64 periodNs) noexcept
{
  if (periodNs <= 0 || periodNs == m_periodNs.load(std::memory_order_relaxed))
    return;

  m_periodNs.store(periodNs, std::memory_order_relaxed);
  m_haveTick = false;
}

//--------------------------------------------------------------------------------------------------
// Recording
//--------------------------------------------------------------------------------------------------

/**
 * @brief Raises a maximum that only the render thread writes.
 */
inline void FramePacingMeter::raise(std::atomic<qint64>& worst, qint64 value) noexcept
{
  if (value > worst.load(std::memory_order_relaxed))
    worst.store(value, std::memory_order_relaxed);
}

/**
 * @brief Counts one display tick; late when it came more than one and a half periods after the
 *        previous one. Interface thread.
 */
inline void FramePacingMeter::noteTick(qint64 nowNs) noexcept
{
  auto& bucket = m_recent[static_cast<size_t>(m_bucket.load(std::memory_order_relaxed))];
  ++m_total.ticks;
  ++bucket.ticks;

  const bool judged     = m_haveTick;
  const qint64 interval = nowNs - m_lastTickNs;
  m_lastTickNs          = nowNs;
  m_haveTick            = true;
  if (!judged || interval <= 0)
    return;

  m_total.worstTickNs = qMax(m_total.worstTickNs, interval);
  bucket.worstTickNs  = qMax(bucket.worstTickNs, interval);
  if (interval * 2 <= m_periodNs.load(std::memory_order_relaxed) * 3)
    return;

  ++m_total.lateTicks;
  ++bucket.lateTicks;
}

/**
 * @brief Stamps a dashboard change that no frame has shown yet; a second change before that frame
 *        keeps the first stamp, so the wait runs from the oldest unseen change. A stamp no frame
 *        took within kAbandonNs is replaced: nothing was drawing, which is not a late frame.
 *        Interface thread.
 */
inline void FramePacingMeter::noteUpdate(qint64 nowNs) noexcept
{
  if (nowNs < 0)
    return;

  qint64 pending = kNoPending;
  if (m_pendingNs.compare_exchange_strong(pending, nowNs, std::memory_order_relaxed))
    return;

  if (nowNs - pending > kAbandonNs)
    (void)m_pendingNs.compare_exchange_strong(pending, nowNs, std::memory_order_relaxed);
}

/**
 * @brief Forgets the pending change: the window is not being drawn. Interface thread.
 */
inline void FramePacingMeter::dropPending() noexcept
{
  m_pendingNs.store(kNoPending, std::memory_order_relaxed);
}

/**
 * @brief Records how long the pending change waited for this frame; late past two periods. A
 *        frame with nothing pending is ignored, so an idle dashboard is never late. RENDER
 *        THREAD: atomics only.
 */
inline void FramePacingMeter::noteFrame(qint64 nowNs) noexcept
{
  const qint64 pending = m_pendingNs.exchange(kNoPending, std::memory_order_relaxed);
  if (pending < 0)
    return;

  const qint64 waited = nowNs > pending ? nowNs - pending : 0;
  auto& bucket        = m_recent[static_cast<size_t>(m_bucket.load(std::memory_order_relaxed))];
  m_total.frames.fetch_add(1, std::memory_order_relaxed);
  bucket.frames.fetch_add(1, std::memory_order_relaxed);
  raise(m_total.worstFrameNs, waited);
  raise(bucket.worstFrameNs, waited);
  if (waited <= m_periodNs.load(std::memory_order_relaxed) * 2)
    return;

  m_total.lateFrames.fetch_add(1, std::memory_order_relaxed);
  bucket.lateFrames.fetch_add(1, std::memory_order_relaxed);
}

//--------------------------------------------------------------------------------------------------
// Reading
//--------------------------------------------------------------------------------------------------

/**
 * @brief The tick period in force, in nanoseconds.
 */
inline qint64 FramePacingMeter::periodNs() const noexcept
{
  return m_periodNs.load(std::memory_order_relaxed);
}

/**
 * @brief Adds one set of counters into a sum, keeping the larger maximum.
 */
inline void FramePacingMeter::add(PacingFigures& sum, const Cell& cell) noexcept
{
  sum.ticks        += cell.ticks;
  sum.lateTicks    += cell.lateTicks;
  sum.frames       += cell.frames.load(std::memory_order_relaxed);
  sum.lateFrames   += cell.lateFrames.load(std::memory_order_relaxed);
  sum.worstTickNs   = qMax(sum.worstTickNs, cell.worstTickNs);
  sum.worstFrameNs  = qMax(sum.worstFrameNs, cell.worstFrameNs.load(std::memory_order_relaxed));
}

/**
 * @brief The figures since the last reset.
 */
inline PacingFigures FramePacingMeter::total() const noexcept
{
  PacingFigures sum{0, 0, 0, 0, 0, 0};
  add(sum, m_total);
  return sum;
}

/**
 * @brief The figures over the open one-second bucket and the nine before it.
 */
inline PacingFigures FramePacingMeter::recent() const noexcept
{
  PacingFigures sum{0, 0, 0, 0, 0, 0};
  for (const auto& cell : m_recent)
    add(sum, cell);

  return sum;
}

}  // namespace Misc
