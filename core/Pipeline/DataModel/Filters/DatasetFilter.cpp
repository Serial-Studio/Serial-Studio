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

#include "DataModel/Filters/DatasetFilter.h"

#include <algorithm>
#include <cmath>
#include <QCoreApplication>

#include "Core/SSAssert.h"

//--------------------------------------------------------------------------------------------------
// Filter interface
//--------------------------------------------------------------------------------------------------

/**
 * @brief Default for a filter whose arithmetic does not depend on the sample rate: any
 *        positive rate is accepted and nothing changes.
 */
bool DataModel::IDatasetFilter::retune(double sampleRate) noexcept
{
  return sampleRate > 0.0;
}

//--------------------------------------------------------------------------------------------------
// Rate estimator
//--------------------------------------------------------------------------------------------------

/**
 * @brief Starts with no rate and no open window.
 */
DataModel::RateEstimator::RateEstimator() noexcept
  : m_windowStart(0), m_lastMs(0), m_rate(0.0), m_samples(0), m_drift(0), m_started(false)
{}

/**
 * @brief Returns the rate filters are tuned to, in samples per second; 0 until the first
 *        window closes.
 */
double DataModel::RateEstimator::rate() const noexcept
{
  return m_rate;
}

/**
 * @brief Counts one sample stamped @p timestampMs and returns true when the tuned rate
 *        changed: on the first closed window, and later only after kRateDriftWindows windows
 *        in a row disagreed by more than kRateTolerance. A stamp less than one window behind
 *        the last is jitter and counts at the last stamp; one further back restarts the window.
 */
bool DataModel::RateEstimator::note(qint64 timestampMs) noexcept
{
  if (!m_started || timestampMs < m_lastMs - kRateWindowMs) [[unlikely]] {
    restart(timestampMs);
    return false;
  }

  timestampMs = std::max(timestampMs, m_lastMs);
  m_lastMs    = timestampMs;
  ++m_samples;

  const qint64 elapsed = timestampMs - m_windowStart;
  if (elapsed < kRateWindowMs || m_samples < kRateWindowMinSamples)
    return false;

  const double estimate = static_cast<double>(m_samples) * 1000.0 / static_cast<double>(elapsed);
  restart(timestampMs);

  if (m_rate <= 0.0) {
    m_rate = estimate;
    return true;
  }

  if (std::abs(estimate - m_rate) <= kRateTolerance * m_rate) {
    m_drift = 0;
    return false;
  }

  if (++m_drift < kRateDriftWindows)
    return false;

  m_rate  = estimate;
  m_drift = 0;
  return true;
}

/**
 * @brief Forgets the rate and the open window; the next sample starts a new measurement.
 */
void DataModel::RateEstimator::reset() noexcept
{
  m_windowStart = 0;
  m_lastMs      = 0;
  m_rate        = 0.0;
  m_samples     = 0;
  m_drift       = 0;
  m_started     = false;
}

/**
 * @brief Opens a window at @p timestampMs; the sample that opens it is not counted, so a
 *        window's rate is intervals over elapsed time.
 */
void DataModel::RateEstimator::restart(qint64 timestampMs) noexcept
{
  m_windowStart = timestampMs;
  m_lastMs      = timestampMs;
  m_samples     = 0;
  m_started     = true;
}

//--------------------------------------------------------------------------------------------------
// Filter channel
//--------------------------------------------------------------------------------------------------

/**
 * @brief Takes ownership of a filter the descriptor's factory built. A filter that does not
 *        need the rate is ready at once; "ready" implies a filter exists, which is what lets
 *        the per-sample steps run without a null check of their own.
 */
DataModel::FilterChannel::FilterChannel(const FilterDescriptor& descriptor,
                                        std::unique_ptr<IDatasetFilter> filter)
  : m_filter(std::move(filter))
  , m_estimator()
  , m_rate(0.0)
  , m_needsRate(descriptor.needsRate)
  , m_ready(m_filter != nullptr && !descriptor.needsRate)
  , m_failed(false)
{
  SS_ASSERT_LOG(m_filter != nullptr);
  SS_ASSERT_LOG(descriptor.id != nullptr);
}

/**
 * @brief True when the filter's parameters cannot work at the rate it was last given, so the
 *        dataset is showing unfiltered values (spec 0133 R15).
 */
bool DataModel::FilterChannel::failed() const noexcept
{
  return m_failed;
}

/**
 * @brief Returns the sample rate the filter is tuned to; 0 while it is unknown.
 */
double DataModel::FilterChannel::rate() const noexcept
{
  return m_rate;
}

/**
 * @brief Stream-lane step: the rate was set when the channel was built, so only the
 *        pass-through rules apply.
 */
double DataModel::FilterChannel::step(double x) noexcept
{
  if (!m_ready || !std::isfinite(x)) [[unlikely]]
    return x;

  return m_filter->step(x);
}

/**
 * @brief Frame-lane step: every sample feeds the rate measurement, a not-finite one included
 *        because it still occupies a sample period, and a change of the measured rate retunes
 *        the filter in place before the sample is filtered.
 */
double DataModel::FilterChannel::step(double x, qint64 timestampMs) noexcept
{
  if (m_needsRate && m_estimator.note(timestampMs)) [[unlikely]]
    setRate(m_estimator.rate());

  if (!m_ready || !std::isfinite(x)) [[unlikely]]
    return x;

  return m_filter->step(x);
}

/**
 * @brief Clears the filter's state and the rate measurement; a filter that needs the rate
 *        passes its input through again until the rate is measured or set.
 */
void DataModel::FilterChannel::reset() noexcept
{
  SS_ASSERT(m_filter != nullptr, return);

  m_filter->reset();
  m_estimator.reset();
  m_rate   = 0.0;
  m_ready  = !m_needsRate;
  m_failed = false;
}

/**
 * @brief Clears the filter's state and keeps the rate it is tuned to and its measurement, so
 *        the next sample starts the filter again at once: a reset would pass the input through
 *        until the rate had been measured anew. The filter is retuned because a filter's own
 *        reset is free to drop what its last retune computed.
 */
void DataModel::FilterChannel::restart() noexcept
{
  SS_ASSERT(m_filter != nullptr, return);

  m_filter->reset();
  if (m_rate > 0.0)
    setRate(m_rate);
}

/**
 * @brief Tunes the filter to @p sampleRate. A rate the parameters cannot work at leaves the
 *        channel passing its input through and marks it failed.
 */
void DataModel::FilterChannel::setRate(double sampleRate) noexcept
{
  SS_ASSERT(m_filter != nullptr, return);

  const bool ok = sampleRate > 0.0 && m_filter->retune(sampleRate);
  m_rate        = ok ? sampleRate : 0.0;
  m_ready       = ok || !m_needsRate;
  m_failed      = m_needsRate && !ok;
}

//--------------------------------------------------------------------------------------------------
// Catalog helpers
//--------------------------------------------------------------------------------------------------

/**
 * @brief Translates a catalog string that was marked with QT_TRANSLATE_NOOP in the
 *        DatasetFilters context; a literal passed here directly is never extracted.
 */
QString DataModel::trFilter(const char* text)
{
  return QCoreApplication::translate("DatasetFilters", text);
}

/**
 * @brief Checks every numeric parameter present in @p params against the inclusive bounds of
 *        its spec; a missing parameter takes its default and is not checked. The first
 *        violation fills @p error with the parameter's label and its limits.
 */
bool DataModel::filterParamsValid(const QList<NativeParamSpec>& specs,
                                  const QJsonObject& params,
                                  QString& error)
{
  for (const auto& spec : specs) {
    const bool numeric = spec.type == NativeParamType::Int || spec.type == NativeParamType::Float;
    if (!numeric || spec.minValue >= spec.maxValue || !params.contains(spec.key))
      continue;

    const double value = nativeParamFloat(params, spec.key, std::nan(""));
    if (spec.type == NativeParamType::Int && value != std::floor(value)) {
      error =
        QCoreApplication::translate("DatasetFilters", "%1 must be a whole number.").arg(spec.label);
      return false;
    }

    if (value >= spec.minValue && value <= spec.maxValue)
      continue;

    error = QCoreApplication::translate("DatasetFilters", "%1 must be between %2 and %3.")
              .arg(spec.label)
              .arg(spec.minValue)
              .arg(spec.maxValue);
    return false;
  }

  return true;
}

/**
 * @brief Builds a parameter spec with a translated label and description; numeric parameters
 *        pass their inclusive bounds, which the form and the factory both enforce.
 */
DataModel::NativeParamSpec DataModel::filterParam(const char* key,
                                                  NativeParamType type,
                                                  const char* label,
                                                  const char* description,
                                                  const QJsonValue& defaultValue,
                                                  double minValue,
                                                  double maxValue)
{
  SS_ASSERT_LOG(key != nullptr);
  SS_ASSERT_LOG(label != nullptr);

  NativeParamSpec spec;
  spec.key          = QString::fromLatin1(key);
  spec.type         = type;
  spec.label        = trFilter(label);
  spec.description  = trFilter(description);
  spec.defaultValue = defaultValue;
  spec.minValue     = minValue;
  spec.maxValue     = maxValue;
  return spec;
}
