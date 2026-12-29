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
#include <cstdint>

namespace UI::AlarmDelay {

inline constexpr int kSeverityCount      = 4;
inline constexpr int kFirstAlarmSeverity = 2;

/**
 * @brief What one dataset remembers between samples: since when the value has sat at each
 *        severity or above without a break (-1 = it is below it), and the band last seen at
 *        exactly that severity, which is the band a settled lower step reports.
 */
struct State {
  std::array<std::int64_t, kSeverityCount> sinceMs;
  std::array<int, kSeverityCount> band;
};

/**
 * @brief The band the alarm side reports after one sample, and when to look again without a new
 *        sample (-1 = nothing is waiting).
 */
struct Decision {
  int band;
  std::int64_t deadlineMs;
};

/**
 * @brief A state that remembers nothing, for a new, hidden or reset dataset.
 */
[[nodiscard]] constexpr State idle() noexcept
{
  return State{
    {-1, -1, -1, -1},
    {-1, -1, -1, -1}
  };
}

/**
 * @brief Folds one sample into @p state: a severity the value fell below forgets its start, one
 *        it reaches for the first time starts counting at @p nowMs.
 */
constexpr void observe(State& state, int severity, int band, std::int64_t nowMs) noexcept
{
  for (int s = 0; s < kSeverityCount; ++s) {
    if (s > severity) {
      state.sinceMs[s] = -1;
      state.band[s]    = -1;
      continue;
    }

    if (state.sinceMs[s] < 0)
      state.sinceMs[s] = nowMs;
  }

  if (severity >= 0 && severity < kSeverityCount)
    state.band[severity] = band;
}

/**
 * @brief The one on-delay rule, applied after the deadband: a step up into a Warning or Critical
 *        band takes effect once the value has stayed at that severity or above for @p delayMs,
 *        and a lower alarm severity it passed through settles on its own clock. Anything else
 *        passes untouched; until a step settles the dataset keeps @p activeBand.
 */
[[nodiscard]] constexpr Decision step(State& state,
                                      int activeBand,
                                      int activeSeverity,
                                      int candidateBand,
                                      int candidateSeverity,
                                      std::int64_t delayMs,
                                      std::int64_t nowMs) noexcept
{
  if (delayMs <= 0)
    return Decision{candidateBand, -1};

  observe(state, candidateSeverity, candidateBand, nowMs);
  if (candidateSeverity < kFirstAlarmSeverity || candidateSeverity <= activeSeverity)
    return Decision{candidateBand, -1};

  const int highest = candidateSeverity < kSeverityCount ? candidateSeverity : kSeverityCount - 1;
  const int lowest =
    activeSeverity + 1 > kFirstAlarmSeverity ? activeSeverity + 1 : kFirstAlarmSeverity;

  Decision decision{activeBand, -1};
  for (int s = lowest; s <= highest; ++s) {
    if (state.band[s] < 0 || state.sinceMs[s] < 0)
      continue;

    const std::int64_t due = state.sinceMs[s] + delayMs;
    if (nowMs >= due) {
      decision.band = state.band[s];
      continue;
    }

    if (decision.deadlineMs < 0 || due < decision.deadlineMs)
      decision.deadlineMs = due;
  }

  return decision;
}

}  // namespace UI::AlarmDelay
