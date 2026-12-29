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

#include "UI/Alarms/SourceSilenceWatch.h"

#include <utility>

//--------------------------------------------------------------------------------------------------
// Construction & queries
//--------------------------------------------------------------------------------------------------

/**
 * @brief Starts stopped and empty: nothing is silent until a link is open and a limit is set.
 */
UI::Alarms::SourceSilenceWatch::SourceSilenceWatch() : m_running(false) {}

/**
 * @brief True when no source carries a limit.
 */
bool UI::Alarms::SourceSilenceWatch::empty() const noexcept
{
  return m_rows.empty();
}

/**
 * @brief True between restart() and stop(): the only time silence is counted.
 */
bool UI::Alarms::SourceSilenceWatch::running() const noexcept
{
  return m_running;
}

/**
 * @brief Whether @p sourceId carries a limit.
 */
bool UI::Alarms::SourceSilenceWatch::watches(int sourceId) const noexcept
{
  return find(sourceId) != nullptr;
}

/**
 * @brief Whether @p sourceId is silent right now.
 */
bool UI::Alarms::SourceSilenceWatch::silent(int sourceId) const noexcept
{
  const auto* row = find(sourceId);
  return row && row->silent;
}

/**
 * @brief The row for @p sourceId, or null.
 */
const UI::Alarms::SourceSilenceWatch::Row* UI::Alarms::SourceSilenceWatch::find(
  int sourceId) const noexcept
{
  for (const auto& row : m_rows)
    if (row.sourceId == sourceId)
      return &row;

  return nullptr;
}

//--------------------------------------------------------------------------------------------------
// Configuration & lifecycle
//--------------------------------------------------------------------------------------------------

/**
 * @brief Replaces the watched set with @p limits. A source that keeps its limit keeps its count,
 *        so editing one source never restarts another; a new one starts counting at @p nowMs. A
 *        limit that is not positive is no limit.
 */
void UI::Alarms::SourceSilenceWatch::configure(const std::vector<Limit>& limits, qint64 nowMs)
{
  std::vector<Row> rows;
  rows.reserve(limits.size());
  for (const auto& limit : limits) {
    if (limit.limitMs <= 0)
      continue;

    Row row{limit.sourceId, false, false, limit.limitMs, nowMs, 0};
    if (const auto* old = find(limit.sourceId)) {
      row         = *old;
      row.limitMs = limit.limitMs;
    }

    rows.push_back(row);
  }

  m_rows = std::move(rows);
}

/**
 * @brief The link opened or the session resumed: counting begins at @p nowMs and nothing is
 *        silent. The first sample re-seeds every count, so a reader created by the connect is
 *        never compared against the one it replaced.
 */
void UI::Alarms::SourceSilenceWatch::restart(qint64 nowMs) noexcept
{
  m_running = true;
  for (auto& row : m_rows) {
    row.seeded  = false;
    row.silent  = false;
    row.sinceMs = nowMs;
  }
}

/**
 * @brief The link closed, the session paused or a recording is being replayed: nothing is silent
 *        and nothing is counted until restart().
 */
void UI::Alarms::SourceSilenceWatch::stop() noexcept
{
  m_running = false;
  for (auto& row : m_rows) {
    row.seeded = false;
    row.silent = false;
  }
}

//--------------------------------------------------------------------------------------------------
// Sampling
//--------------------------------------------------------------------------------------------------

/**
 * @brief Folds one pull of the delivery counts into the rows and returns the sources that became
 *        silent or stopped being silent. A count that rose is a delivery; one that fell is a
 *        recreated reader, which restarts a quiet source's count and raises nothing; a source
 *        missing from @p counts has delivered nothing.
 */
std::vector<UI::Alarms::SourceSilenceWatch::Transition> UI::Alarms::SourceSilenceWatch::sample(
  qint64 nowMs, const std::vector<Count>& counts)
{
  std::vector<Transition> transitions;
  if (!m_running)
    return transitions;

  for (auto& row : m_rows) {
    quint64 delivered = 0;
    for (const auto& count : counts)
      if (count.sourceId == row.sourceId)
        delivered = count.delivered;

    const bool first = !row.seeded;
    const bool rose  = !first && delivered > row.lastCount;
    const bool fell  = !first && delivered < row.lastCount;
    row.seeded       = true;
    row.lastCount    = delivered;
    if (rose || (fell && !row.silent))
      row.sinceMs = nowMs;

    const bool silentNow = !rose && (nowMs - row.sinceMs > row.limitMs);
    if (silentNow == row.silent)
      continue;

    row.silent = silentNow;
    transitions.push_back(Transition{row.sourceId, silentNow});
  }

  return transitions;
}
