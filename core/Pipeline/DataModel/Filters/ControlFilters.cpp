/*
 * Serial Studio
 * https://serial-studio.com/
 *
 * Copyright (C) 2020-2025 Alex Spataru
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

#include "DataModel/Filters/ControlFilters.h"

#ifdef BUILD_COMMERCIAL

#  include <algorithm>
#  include <cmath>
#  include <QCoreApplication>

#  include "Core/SSAssert.h"

using DataModel::FilterDescriptor;
using DataModel::FilterFamily;
using DataModel::IDatasetFilter;
using DataModel::NativeParamSpec;
using DataModel::NativeParamType;

//--------------------------------------------------------------------------------------------------
// Rate limiter
//--------------------------------------------------------------------------------------------------

/**
 * @brief Limits of the time and slope parameters.
 */
static constexpr double kMinTime  = 1e-6;
static constexpr double kMaxTime  = 1e6;
static constexpr double kMaxSlope = 1e12;

/**
 * @brief Slew-rate limiter: the output follows the input but never changes faster than a
 *        rising and a falling slope given in units per second.
 */
class RateLimiterFilter final : public IDatasetFilter {
public:
  /**
   * @brief Stores the two slopes; the per-sample steps wait for the rate.
   */
  RateLimiterFilter(double rising, double falling)
    : m_rising(rising), m_falling(falling), m_up(0.0), m_down(0.0), m_y(0.0), m_primed(false)
  {
    SS_ASSERT_LOG(rising > 0.0);
    SS_ASSERT_LOG(falling > 0.0);
  }

  /**
   * @brief Moves the output toward the input by at most one sample's worth of slope.
   */
  [[nodiscard]] double step(double x) noexcept override
  {
    if (!m_primed) [[unlikely]] {
      m_primed = true;
      m_y      = x;
      return x;
    }

    m_y += std::clamp(x - m_y, -m_down, m_up);
    return m_y;
  }

  /**
   * @brief Converts the slopes to a step per sample at @p sampleRate.
   */
  [[nodiscard]] bool retune(double sampleRate) noexcept override
  {
    if (sampleRate <= 0.0)
      return false;

    m_up   = m_rising / sampleRate;
    m_down = m_falling / sampleRate;
    return true;
  }

  /**
   * @brief Forgets the output; the next sample starts it again.
   */
  void reset() noexcept override
  {
    m_y      = 0.0;
    m_primed = false;
  }

private:
  double m_rising;
  double m_falling;
  double m_up;
  double m_down;
  double m_y;
  bool m_primed;
};

/**
 * @brief Parameter schema of the rate limiter.
 */
[[nodiscard]] static QList<NativeParamSpec> rateLimiterParams()
{
  auto rising =
    DataModel::filterParam("risingRate",
                           NativeParamType::Float,
                           QT_TRANSLATE_NOOP("DatasetFilters", "Rising rate (units per second)"),
                           QT_TRANSLATE_NOOP("DatasetFilters", "Fastest the output may increase."),
                           1.0,
                           1e-12,
                           kMaxSlope);

  auto falling =
    DataModel::filterParam("fallingRate",
                           NativeParamType::Float,
                           QT_TRANSLATE_NOOP("DatasetFilters", "Falling rate (units per second)"),
                           QT_TRANSLATE_NOOP("DatasetFilters", "Fastest the output may decrease."),
                           1.0,
                           1e-12,
                           kMaxSlope);

  return {rising, falling};
}

/**
 * @brief Builds a rate limiter from validated parameters.
 */
[[nodiscard]] static std::unique_ptr<IDatasetFilter> makeRateLimiter(const QJsonObject& params,
                                                                     QString& error)
{
  if (!DataModel::filterParamsValid(rateLimiterParams(), params, error))
    return nullptr;

  return std::make_unique<RateLimiterFilter>(
    DataModel::nativeParamFloat(params, QStringLiteral("risingRate"), 1.0),
    DataModel::nativeParamFloat(params, QStringLiteral("fallingRate"), 1.0));
}

//--------------------------------------------------------------------------------------------------
// Deadband
//--------------------------------------------------------------------------------------------------

/**
 * @brief Deadband: the output holds its value until the input has moved away from it by more
 *        than a threshold, then jumps to the input. Stops a display or an alarm from
 *        chattering on noise smaller than the threshold.
 */
class DeadbandFilter final : public IDatasetFilter {
public:
  /**
   * @brief Stores the threshold in the dataset's units.
   */
  explicit DeadbandFilter(double threshold) : m_threshold(threshold), m_y(0.0), m_primed(false)
  {
    SS_ASSERT_LOG(threshold > 0.0);
  }

  /**
   * @brief Holds the output unless the input left the band around it.
   */
  [[nodiscard]] double step(double x) noexcept override
  {
    if (!m_primed || std::abs(x - m_y) > m_threshold) {
      m_primed = true;
      m_y      = x;
    }

    return m_y;
  }

  /**
   * @brief Forgets the held value.
   */
  void reset() noexcept override
  {
    m_y      = 0.0;
    m_primed = false;
  }

private:
  double m_threshold;
  double m_y;
  bool m_primed;
};

/**
 * @brief Parameter schema of the deadband.
 */
[[nodiscard]] static QList<NativeParamSpec> deadbandParams()
{
  return {DataModel::filterParam(
    "threshold",
    NativeParamType::Float,
    QT_TRANSLATE_NOOP("DatasetFilters", "Threshold (units)"),
    QT_TRANSLATE_NOOP("DatasetFilters",
                      "Smallest change that is let through. Set it just above the noise."),
    0.1,
    1e-12,
    1e12)};
}

/**
 * @brief Builds a deadband from validated parameters.
 */
[[nodiscard]] static std::unique_ptr<IDatasetFilter> makeDeadband(const QJsonObject& params,
                                                                  QString& error)
{
  if (!DataModel::filterParamsValid(deadbandParams(), params, error))
    return nullptr;

  return std::make_unique<DeadbandFilter>(
    DataModel::nativeParamFloat(params, QStringLiteral("threshold"), 0.1));
}

//--------------------------------------------------------------------------------------------------
// Filtered derivative
//--------------------------------------------------------------------------------------------------

/**
 * @brief Rate of change in units per second through a first-order lag, s / (tau s + 1). A
 *        plain difference amplifies noise without limit; the time constant caps that gain.
 */
class DerivativeFilter final : public IDatasetFilter {
public:
  /**
   * @brief Stores the time constant; the sample period waits for the rate.
   */
  explicit DerivativeFilter(double timeConstant)
    : m_tau(timeConstant), m_scale(0.0), m_x(0.0), m_d(0.0), m_primed(false)
  {
    SS_ASSERT_LOG(timeConstant > 0.0);
  }

  /**
   * @brief Backward-Euler step of the filtered derivative; the first sample reports zero.
   */
  [[nodiscard]] double step(double x) noexcept override
  {
    if (!m_primed) [[unlikely]] {
      m_primed = true;
      m_x      = x;
      m_d      = 0.0;
      return 0.0;
    }

    m_d = (m_tau * m_d + (x - m_x)) * m_scale;
    m_x = x;
    return m_d;
  }

  /**
   * @brief Precomputes 1 / (tau + dt) for @p sampleRate.
   */
  [[nodiscard]] bool retune(double sampleRate) noexcept override
  {
    if (sampleRate <= 0.0)
      return false;

    m_scale = 1.0 / (m_tau + 1.0 / sampleRate);
    return true;
  }

  /**
   * @brief Forgets the previous sample and the derivative.
   */
  void reset() noexcept override
  {
    m_x      = 0.0;
    m_d      = 0.0;
    m_primed = false;
  }

private:
  double m_tau;
  double m_scale;
  double m_x;
  double m_d;
  bool m_primed;
};

/**
 * @brief Parameter schema of the filtered derivative.
 */
[[nodiscard]] static QList<NativeParamSpec> derivativeParams()
{
  return {DataModel::filterParam(
    "timeConstant",
    NativeParamType::Float,
    QT_TRANSLATE_NOOP("DatasetFilters", "Time constant (s)"),
    QT_TRANSLATE_NOOP("DatasetFilters",
                      "Smoothing applied to the rate of change. Longer is quieter and "
                      "slower."),
    0.01,
    kMinTime,
    kMaxTime)};
}

/**
 * @brief Builds a filtered derivative from validated parameters.
 */
[[nodiscard]] static std::unique_ptr<IDatasetFilter> makeDerivative(const QJsonObject& params,
                                                                    QString& error)
{
  if (!DataModel::filterParamsValid(derivativeParams(), params, error))
    return nullptr;

  return std::make_unique<DerivativeFilter>(
    DataModel::nativeParamFloat(params, QStringLiteral("timeConstant"), 0.01));
}

//--------------------------------------------------------------------------------------------------
// Lead-lag
//--------------------------------------------------------------------------------------------------

/**
 * @brief Lead-lag compensator K (T1 s + 1) / (T2 s + 1), discretized with the trapezoidal
 *        rule. With T1 = 0 it is a plain first-order lag; with T1 > T2 it adds phase lead.
 */
class LeadLagFilter final : public IDatasetFilter {
public:
  /**
   * @brief Stores the gain and the two time constants; coefficients wait for the rate.
   */
  LeadLagFilter(double gain, double lead, double lag)
    : m_gain(gain)
    , m_lead(lead)
    , m_lag(lag)
    , m_b0(0.0)
    , m_b1(0.0)
    , m_a1(0.0)
    , m_x(0.0)
    , m_y(0.0)
    , m_primed(false)
  {
    SS_ASSERT_LOG(lead >= 0.0);
    SS_ASSERT_LOG(lag > 0.0);
  }

  /**
   * @brief One step of the difference equation; the first sample starts at the steady state
   *        for that input, so there is no start-up swing.
   */
  [[nodiscard]] double step(double x) noexcept override
  {
    if (!m_primed) [[unlikely]] {
      m_primed = true;
      m_x      = x;
      m_y      = m_gain * x;
      return m_y;
    }

    m_y = m_b0 * x + m_b1 * m_x - m_a1 * m_y;
    m_x = x;
    return m_y;
  }

  /**
   * @brief Recomputes the three coefficients for @p sampleRate.
   */
  [[nodiscard]] bool retune(double sampleRate) noexcept override
  {
    if (sampleRate <= 0.0)
      return false;

    const double c     = 2.0 * sampleRate;
    const double scale = 1.0 / (m_lag * c + 1.0);
    m_b0               = m_gain * (m_lead * c + 1.0) * scale;
    m_b1               = m_gain * (1.0 - m_lead * c) * scale;
    m_a1               = (1.0 - m_lag * c) * scale;
    return true;
  }

  /**
   * @brief Forgets the previous input and output.
   */
  void reset() noexcept override
  {
    m_x      = 0.0;
    m_y      = 0.0;
    m_primed = false;
  }

private:
  double m_gain;
  double m_lead;
  double m_lag;
  double m_b0;
  double m_b1;
  double m_a1;
  double m_x;
  double m_y;
  bool m_primed;
};

/**
 * @brief Parameter schema of the lead-lag compensator.
 */
[[nodiscard]] static QList<NativeParamSpec> leadLagParams()
{
  auto gain =
    DataModel::filterParam("gain",
                           NativeParamType::Float,
                           QT_TRANSLATE_NOOP("DatasetFilters", "Gain"),
                           QT_TRANSLATE_NOOP("DatasetFilters", "Factor applied to a steady input."),
                           1.0,
                           -1e12,
                           1e12);

  auto lead = DataModel::filterParam(
    "leadTime",
    NativeParamType::Float,
    QT_TRANSLATE_NOOP("DatasetFilters", "Lead time (s)"),
    QT_TRANSLATE_NOOP("DatasetFilters",
                      "Time constant of the zero. 0 makes a plain first-order lag."),
    0.1,
    0.0,
    kMaxTime);

  auto lag =
    DataModel::filterParam("lagTime",
                           NativeParamType::Float,
                           QT_TRANSLATE_NOOP("DatasetFilters", "Lag time (s)"),
                           QT_TRANSLATE_NOOP("DatasetFilters", "Time constant of the pole."),
                           1.0,
                           kMinTime,
                           kMaxTime);

  return {gain, lead, lag};
}

/**
 * @brief Builds a lead-lag compensator from validated parameters.
 */
[[nodiscard]] static std::unique_ptr<IDatasetFilter> makeLeadLag(const QJsonObject& params,
                                                                 QString& error)
{
  if (!DataModel::filterParamsValid(leadLagParams(), params, error))
    return nullptr;

  return std::make_unique<LeadLagFilter>(
    DataModel::nativeParamFloat(params, QStringLiteral("gain"), 1.0),
    DataModel::nativeParamFloat(params, QStringLiteral("leadTime"), 0.1),
    DataModel::nativeParamFloat(params, QStringLiteral("lagTime"), 1.0));
}

#endif

//--------------------------------------------------------------------------------------------------
// Family list
//--------------------------------------------------------------------------------------------------

/**
 * @brief Returns the control family in display order. Empty in a GPL build.
 */
QList<const DataModel::FilterDescriptor*> DataModel::controlFilters()
{
#ifndef BUILD_COMMERCIAL
  return {};
#else
  static const FilterDescriptor s_rateLimiter{
    "rate_limiter",
    QT_TRANSLATE_NOOP("DatasetFilters", "Rate Limiter"),
    QT_TRANSLATE_NOOP("DatasetFilters", "Stops the value from changing faster than a set slope."),
    FilterFamily::Control,
    true,
    &rateLimiterParams,
    &makeRateLimiter};

  static const FilterDescriptor s_deadband{
    "deadband",
    QT_TRANSLATE_NOOP("DatasetFilters", "Deadband"),
    QT_TRANSLATE_NOOP("DatasetFilters",
                      "Holds the value until it has changed by more than a threshold."),
    FilterFamily::Control,
    false,
    &deadbandParams,
    &makeDeadband};

  static const FilterDescriptor s_derivative{
    "derivative",
    QT_TRANSLATE_NOOP("DatasetFilters", "Filtered Derivative"),
    QT_TRANSLATE_NOOP("DatasetFilters",
                      "Outputs the rate of change per second, smoothed by a time constant."),
    FilterFamily::Control,
    true,
    &derivativeParams,
    &makeDerivative};

  static const FilterDescriptor s_leadLag{
    "lead_lag",
    QT_TRANSLATE_NOOP("DatasetFilters", "Lead-Lag"),
    QT_TRANSLATE_NOOP("DatasetFilters",
                      "First-order compensator with a gain, a lead time and a lag time."),
    FilterFamily::Control,
    true,
    &leadLagParams,
    &makeLeadLag};

  return {&s_rateLimiter, &s_deadband, &s_derivative, &s_leadLag};
#endif
}
