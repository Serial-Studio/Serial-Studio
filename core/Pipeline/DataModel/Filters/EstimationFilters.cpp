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

#include "DataModel/Filters/EstimationFilters.h"

#ifdef BUILD_COMMERCIAL

#  include <cmath>
#  include <numbers>
#  include <QCoreApplication>

#  include "Core/SSAssert.h"

using DataModel::FilterDescriptor;
using DataModel::FilterFamily;
using DataModel::IDatasetFilter;
using DataModel::NativeParamSpec;
using DataModel::NativeParamType;

//--------------------------------------------------------------------------------------------------
// Shared parameters
//--------------------------------------------------------------------------------------------------

/**
 * @brief Limits of the noise parameters, which are variances and span many decades.
 */
static constexpr double kMinNoise = 1e-12;
static constexpr double kMaxNoise = 1e12;

/**
 * @brief Factor of the position term of the white-acceleration process noise, dt^3 / 3.
 */
static constexpr double kOneThird = 1.0 / 3.0;

/**
 * @brief Returns the measurement-noise parameter both Kalman filters share.
 */
[[nodiscard]] static NativeParamSpec measurementNoiseParam()
{
  return DataModel::filterParam(
    "measurementNoise",
    NativeParamType::Float,
    QT_TRANSLATE_NOOP("DatasetFilters", "Measurement noise (units²)"),
    QT_TRANSLATE_NOOP("DatasetFilters",
                      "Variance of the sensor's noise: the square of its standard deviation "
                      "while the true value is still."),
    1.0,
    kMinNoise,
    kMaxNoise);
}

//--------------------------------------------------------------------------------------------------
// Kalman, constant value
//--------------------------------------------------------------------------------------------------

/**
 * @brief One-state Kalman filter for a value that drifts as a random walk. Process noise is
 *        a variance per second, so the same parameters give the same behaviour at any sample
 *        rate; the gain settles on its own and needs no tuning by hand.
 */
class KalmanValueFilter final : public IDatasetFilter {
public:
  /**
   * @brief Stores the two noise variances; the sample period waits for the rate.
   */
  KalmanValueFilter(double processNoise, double measurementNoise)
    : m_q(processNoise), m_r(measurementNoise), m_dt(0.0), m_x(0.0), m_p(0.0), m_primed(false)
  {
    SS_ASSERT_LOG(processNoise > 0.0);
    SS_ASSERT_LOG(measurementNoise > 0.0);
  }

  /**
   * @brief Predicts one sample period ahead, then corrects toward the measurement by the
   *        gain the two variances give.
   */
  [[nodiscard]] double step(double z) noexcept override
  {
    if (!m_primed) [[unlikely]] {
      m_primed = true;
      m_x      = z;
      m_p      = m_r;
      return z;
    }

    m_p               += m_q * m_dt;
    const double gain  = m_p / (m_p + m_r);
    m_x               += gain * (z - m_x);
    m_p               *= 1.0 - gain;
    return m_x;
  }

  /**
   * @brief Sets the sample period from @p sampleRate.
   */
  [[nodiscard]] bool retune(double sampleRate) noexcept override
  {
    if (sampleRate <= 0.0)
      return false;

    m_dt = 1.0 / sampleRate;
    return true;
  }

  /**
   * @brief Forgets the estimate and its variance.
   */
  void reset() noexcept override
  {
    m_x      = 0.0;
    m_p      = 0.0;
    m_primed = false;
  }

private:
  double m_q;
  double m_r;
  double m_dt;
  double m_x;
  double m_p;
  bool m_primed;
};

/**
 * @brief Parameter schema of the constant-value Kalman filter.
 */
[[nodiscard]] static QList<NativeParamSpec> kalmanValueParams()
{
  auto process = DataModel::filterParam(
    "processNoise",
    NativeParamType::Float,
    QT_TRANSLATE_NOOP("DatasetFilters", "Process noise (units² per second)"),
    QT_TRANSLATE_NOOP("DatasetFilters",
                      "How fast the true value may wander. Higher follows changes sooner and "
                      "lets more noise through."),
    0.01,
    kMinNoise,
    kMaxNoise);

  return {process, measurementNoiseParam()};
}

/**
 * @brief Builds a constant-value Kalman filter from validated parameters.
 */
[[nodiscard]] static std::unique_ptr<IDatasetFilter> makeKalmanValue(const QJsonObject& params,
                                                                     QString& error)
{
  if (!DataModel::filterParamsValid(kalmanValueParams(), params, error))
    return nullptr;

  return std::make_unique<KalmanValueFilter>(
    DataModel::nativeParamFloat(params, QStringLiteral("processNoise"), 0.01),
    DataModel::nativeParamFloat(params, QStringLiteral("measurementNoise"), 1.0));
}

//--------------------------------------------------------------------------------------------------
// Kalman, constant rate
//--------------------------------------------------------------------------------------------------

/**
 * @brief Two-state Kalman filter (value and rate of change) driven by white acceleration
 *        noise. It follows a ramp without the lag a one-state filter shows, which suits
 *        positions, levels and temperatures that move steadily.
 */
class KalmanRateFilter final : public IDatasetFilter {
public:
  /**
   * @brief Stores the two noise terms; the sample period waits for the rate.
   */
  KalmanRateFilter(double processNoise, double measurementNoise)
    : m_q(processNoise)
    , m_r(measurementNoise)
    , m_dt(0.0)
    , m_x(0.0)
    , m_v(0.0)
    , m_p00(0.0)
    , m_p01(0.0)
    , m_p11(0.0)
    , m_primed(false)
  {
    SS_ASSERT_LOG(processNoise > 0.0);
    SS_ASSERT_LOG(measurementNoise > 0.0);
  }

  /**
   * @brief Predicts value and rate one period ahead with the constant-rate model, then
   *        corrects both from the measured value. The covariance is kept symmetric by
   *        carrying its off-diagonal term once.
   */
  [[nodiscard]] double step(double z) noexcept override
  {
    if (!m_primed) [[unlikely]] {
      m_primed = true;
      m_x      = z;
      m_v      = 0.0;
      m_p00    = m_r;
      m_p01    = 0.0;
      m_p11    = m_r / (m_dt * m_dt);
      return z;
    }

    const double dt  = m_dt;
    m_x             += m_v * dt;
    m_p00           += dt * (2.0 * m_p01 + dt * m_p11) + m_q * dt * dt * dt * kOneThird;
    m_p01           += dt * m_p11 + m_q * dt * dt * 0.5;
    m_p11           += m_q * dt;

    const double innovation = z - m_x;
    const double scale      = 1.0 / (m_p00 + m_r);
    const double gainX      = m_p00 * scale;
    const double gainV      = m_p01 * scale;

    m_x   += gainX * innovation;
    m_v   += gainV * innovation;
    m_p11 -= gainV * m_p01;
    m_p01 *= 1.0 - gainX;
    m_p00 *= 1.0 - gainX;
    return m_x;
  }

  /**
   * @brief Sets the sample period from @p sampleRate.
   */
  [[nodiscard]] bool retune(double sampleRate) noexcept override
  {
    if (sampleRate <= 0.0)
      return false;

    m_dt = 1.0 / sampleRate;
    return true;
  }

  /**
   * @brief Forgets the estimate and its covariance.
   */
  void reset() noexcept override
  {
    m_x      = 0.0;
    m_v      = 0.0;
    m_p00    = 0.0;
    m_p01    = 0.0;
    m_p11    = 0.0;
    m_primed = false;
  }

private:
  double m_q;
  double m_r;
  double m_dt;
  double m_x;
  double m_v;
  double m_p00;
  double m_p01;
  double m_p11;
  bool m_primed;
};

/**
 * @brief Parameter schema of the constant-rate Kalman filter.
 */
[[nodiscard]] static QList<NativeParamSpec> kalmanRateParams()
{
  auto process = DataModel::filterParam(
    "processNoise",
    NativeParamType::Float,
    QT_TRANSLATE_NOOP("DatasetFilters", "Process noise (units² per second³)"),
    QT_TRANSLATE_NOOP("DatasetFilters",
                      "How hard the rate of change may be pushed around. Higher follows "
                      "turns sooner and lets more noise through."),
    1.0,
    kMinNoise,
    kMaxNoise);

  return {process, measurementNoiseParam()};
}

/**
 * @brief Builds a constant-rate Kalman filter from validated parameters.
 */
[[nodiscard]] static std::unique_ptr<IDatasetFilter> makeKalmanRate(const QJsonObject& params,
                                                                    QString& error)
{
  if (!DataModel::filterParamsValid(kalmanRateParams(), params, error))
    return nullptr;

  return std::make_unique<KalmanRateFilter>(
    DataModel::nativeParamFloat(params, QStringLiteral("processNoise"), 1.0),
    DataModel::nativeParamFloat(params, QStringLiteral("measurementNoise"), 1.0));
}

//--------------------------------------------------------------------------------------------------
// One Euro
//--------------------------------------------------------------------------------------------------

/**
 * @brief One Euro filter: a low-pass whose cutoff rises with the speed of the signal, so a
 *        still value is smoothed hard and a moving one is followed with little lag.
 */
class OneEuroFilter final : public IDatasetFilter {
public:
  /**
   * @brief Stores the cutoffs in Hz and the speed coefficient.
   */
  OneEuroFilter(double minCutoff, double beta, double derivativeCutoff)
    : m_minCutoff(minCutoff)
    , m_beta(beta)
    , m_derivativeCutoff(derivativeCutoff)
    , m_rate(0.0)
    , m_x(0.0)
    , m_y(0.0)
    , m_speed(0.0)
    , m_primed(false)
  {
    SS_ASSERT_LOG(minCutoff > 0.0);
    SS_ASSERT_LOG(derivativeCutoff > 0.0);
  }

  /**
   * @brief Smooths the signal's speed first, then smooths the signal with the cutoff that
   *        speed asks for.
   */
  [[nodiscard]] double step(double x) noexcept override
  {
    if (!m_primed) [[unlikely]] {
      m_primed = true;
      m_x      = x;
      m_y      = x;
      m_speed  = 0.0;
      return x;
    }

    const double speed  = (x - m_x) * m_rate;
    m_x                 = x;
    m_speed            += smoothing(m_derivativeCutoff) * (speed - m_speed);

    const double cutoff  = m_minCutoff + m_beta * std::abs(m_speed);
    m_y                 += smoothing(cutoff) * (x - m_y);
    return m_y;
  }

  /**
   * @brief Stores @p sampleRate, which both smoothing coefficients are computed from.
   */
  [[nodiscard]] bool retune(double sampleRate) noexcept override
  {
    if (sampleRate <= 0.0)
      return false;

    m_rate = sampleRate;
    return true;
  }

  /**
   * @brief Forgets the output and the speed estimate.
   */
  void reset() noexcept override
  {
    m_x      = 0.0;
    m_y      = 0.0;
    m_speed  = 0.0;
    m_primed = false;
  }

private:
  /**
   * @brief Returns the first-order smoothing coefficient for @p cutoff Hz at the stored rate.
   */
  [[nodiscard]] double smoothing(double cutoff) const noexcept
  {
    const double r = 2.0 * std::numbers::pi * cutoff / m_rate;
    return r / (r + 1.0);
  }

private:
  double m_minCutoff;
  double m_beta;
  double m_derivativeCutoff;
  double m_rate;
  double m_x;
  double m_y;
  double m_speed;
  bool m_primed;
};

/**
 * @brief Parameter schema of the One Euro filter.
 */
[[nodiscard]] static QList<NativeParamSpec> oneEuroParams()
{
  auto min_cutoff = DataModel::filterParam(
    "minCutoff",
    NativeParamType::Float,
    QT_TRANSLATE_NOOP("DatasetFilters", "Minimum cutoff (Hz)"),
    QT_TRANSLATE_NOOP("DatasetFilters",
                      "Cutoff while the value is still. Lower removes more jitter at rest."),
    1.0,
    1e-6,
    1e9);

  auto beta = DataModel::filterParam(
    "beta",
    NativeParamType::Float,
    QT_TRANSLATE_NOOP("DatasetFilters", "Speed coefficient"),
    QT_TRANSLATE_NOOP("DatasetFilters",
                      "How much the cutoff rises per unit of speed. Higher cuts the lag "
                      "during fast moves."),
    0.007,
    0.0,
    1e9);

  auto derivative = DataModel::filterParam(
    "derivativeCutoff",
    NativeParamType::Float,
    QT_TRANSLATE_NOOP("DatasetFilters", "Speed cutoff (Hz)"),
    QT_TRANSLATE_NOOP("DatasetFilters",
                      "Cutoff of the low-pass applied to the measured speed. 1 Hz suits most "
                      "signals."),
    1.0,
    1e-6,
    1e9);

  return {min_cutoff, beta, derivative};
}

/**
 * @brief Builds a One Euro filter from validated parameters.
 */
[[nodiscard]] static std::unique_ptr<IDatasetFilter> makeOneEuro(const QJsonObject& params,
                                                                 QString& error)
{
  if (!DataModel::filterParamsValid(oneEuroParams(), params, error))
    return nullptr;

  return std::make_unique<OneEuroFilter>(
    DataModel::nativeParamFloat(params, QStringLiteral("minCutoff"), 1.0),
    DataModel::nativeParamFloat(params, QStringLiteral("beta"), 0.007),
    DataModel::nativeParamFloat(params, QStringLiteral("derivativeCutoff"), 1.0));
}

#endif

//--------------------------------------------------------------------------------------------------
// Family list
//--------------------------------------------------------------------------------------------------

/**
 * @brief Returns the estimation family in display order. Empty in a GPL build.
 */
QList<const DataModel::FilterDescriptor*> DataModel::estimationFilters()
{
#ifndef BUILD_COMMERCIAL
  return {};
#else
  static const FilterDescriptor s_kalmanValue{
    "kalman_value",
    QT_TRANSLATE_NOOP("DatasetFilters", "Kalman (Constant Value)"),
    QT_TRANSLATE_NOOP("DatasetFilters", "Estimates a slowly drifting value from noisy readings."),
    FilterFamily::Estimation,
    true,
    &kalmanValueParams,
    &makeKalmanValue};

  static const FilterDescriptor s_kalmanRate{
    "kalman_rate",
    QT_TRANSLATE_NOOP("DatasetFilters", "Kalman (Constant Rate)"),
    QT_TRANSLATE_NOOP("DatasetFilters",
                      "Estimates a value that moves steadily, following ramps without lag."),
    FilterFamily::Estimation,
    true,
    &kalmanRateParams,
    &makeKalmanRate};

  static const FilterDescriptor s_oneEuro{
    "one_euro",
    QT_TRANSLATE_NOOP("DatasetFilters", "One Euro"),
    QT_TRANSLATE_NOOP("DatasetFilters",
                      "Smooths hard at rest and follows fast moves with little lag."),
    FilterFamily::Estimation,
    true,
    &oneEuroParams,
    &makeOneEuro};

  return {&s_kalmanValue, &s_kalmanRate, &s_oneEuro};
#endif
}
