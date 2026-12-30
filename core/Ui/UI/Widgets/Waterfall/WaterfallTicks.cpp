/*
 * Serial Studio - https://serial-studio.com/
 *
 * Copyright (C) 2020-2025 Alex Spataru <https://aspatru.com>
 *
 * This file is part of the proprietary features of Serial Studio and is
 * licensed under the Serial Studio Commercial License.
 *
 * Redistribution, modification, or use of this file in any form is permitted
 * only under the terms of a valid Serial Studio Commercial License obtained
 * from the author.
 *
 * This file must not be used or included in builds distributed under the
 * GNU General Public License (GPL) unless explicitly permitted by a
 * commercial agreement.
 *
 * For details, see:
 * https://github.com/Serial-Studio/Serial-Studio/blob/master/LICENSE.md
 *
 * SPDX-License-Identifier: LicenseRef-SerialStudio-Commercial
 */

#include "UI/Widgets/Waterfall/WaterfallTicks.h"

#include <algorithm>
#include <cmath>

#include "UI/Widgets/Waterfall/WaterfallMath.h"

using namespace UI::Widgets::WaterfallDetail;

//--------------------------------------------------------------------------------------------------
// Tick generation
//--------------------------------------------------------------------------------------------------

/**
 * @brief Values from @p first to @p last every @p step, counted instead of summed: a step the
 *        values absorb would never move a running sum, and a range far wider than its step
 *        would fill memory, so the list stops at kMaxAxisTicks and is empty for a bad step.
 */
std::vector<double> Widgets::WaterfallTicks::steppedTicks(const double first,
                                                          const double last,
                                                          const double step)
{
  std::vector<double> out;
  const double spans = (last - first) / step;
  if (!std::isfinite(first) || !std::isfinite(step) || step <= 0.0 || !(spans >= -1e-6))
    return out;

  const double capped = std::min(spans + 1e-6, static_cast<double>(kMaxAxisTicks - 1));
  const int count     = static_cast<int>(capped) + 1;
  out.reserve(static_cast<std::size_t>(count));
  for (int i = 0; i < count; ++i) {
    const double value = first + i * step;
    if (out.empty() || value > out.back())
      out.push_back(value);
  }

  return out;
}

/**
 * @brief Picks a {1,2,5}*10^n step for a given range and target tick count.
 */
Widgets::WaterfallTicks::AxisTicks Widgets::WaterfallTicks::computeFreqTicks(double maxFreq,
                                                                             int targetCount)
{
  AxisTicks out{{}, 1.0, maxFreq};
  if (!std::isfinite(maxFreq) || maxFreq <= 0.0)
    return out;

  const double target = std::max(2, targetCount);
  const double raw    = maxFreq / target;
  if (!std::isfinite(raw) || raw <= 0.0)
    return out;

  const double base    = waterfallFastPow10(std::floor(std::log10(raw)));
  const double cands[] = {1.0, 2.0, 5.0, 10.0};

  double step = base;
  for (double c : cands) {
    if (raw <= c * base) {
      step = c * base;
      break;
    }
  }

  if (!std::isfinite(step) || step <= 0.0)
    return out;

  const double display_max = std::ceil(maxFreq / step) * step;
  if (!std::isfinite(display_max))
    return out;

  out.step       = step;
  out.displayMax = display_max;
  out.values     = steppedTicks(0.0, display_max, step);
  return out;
}

/**
 * @brief Same algorithm as computeFreqTicks but for the seconds axis.
 */
Widgets::WaterfallTicks::AxisTicks Widgets::WaterfallTicks::computeTimeTicks(double maxSeconds,
                                                                             int targetCount)
{
  return computeFreqTicks(maxSeconds, targetCount);
}

//--------------------------------------------------------------------------------------------------
// Format helpers
//--------------------------------------------------------------------------------------------------

/**
 * @brief Formats a frequency value as Hz / kHz / MHz with one decimal at most.
 */
QString Widgets::WaterfallTicks::formatFreqTick(double hz)
{
  const double abs = std::fabs(hz);
  if (abs >= 1e6)
    return QString::number(hz / 1e6, 'g', 3) + QStringLiteral(" MHz");

  if (abs >= 1e3)
    return QString::number(hz / 1e3, 'g', 3) + QStringLiteral(" kHz");

  return QString::number(hz, 'g', 3) + QStringLiteral(" Hz");
}

/**
 * @brief Formats a time value -- integer seconds when step >= 1, decimals otherwise.
 */
QString Widgets::WaterfallTicks::formatTimeTick(double seconds, double step)
{
  if (step >= 1.0)
    return QString::number(std::round(seconds), 'f', 0);

  const int decimals = std::max(0, -static_cast<int>(std::floor(std::log10(step))));
  return QString::number(seconds, 'f', decimals);
}
