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

#pragma once

#include <memory>
#include <QJsonObject>
#include <QJsonValue>
#include <QList>
#include <QString>

#include "DataModel/Scripting/NativeTemplates/NativeTemplate.h"

namespace DataModel {

/**
 * @brief Bounds every built-in filter is sized within (spec 0133): the longest sample window
 *        and the highest Butterworth order, so state is a fixed block allocated once.
 */
inline constexpr int kFilterMaxWindow  = 1025;
inline constexpr int kFilterMaxOrder   = 8;
inline constexpr int kFilterMaxBiquads = 8;

/**
 * @brief How the frame lane measures a source's sample rate from millisecond timestamps: one
 *        estimate per window, and a retune only after the estimate has stayed off by more than
 *        the tolerance for the given number of windows in a row.
 */
inline constexpr qint64 kRateWindowMs      = 250;
inline constexpr int kRateWindowMinSamples = 8;
inline constexpr int kRateDriftWindows     = 4;
inline constexpr double kRateTolerance     = 0.05;

/**
 * @brief The four families the filter dialog groups the catalog by.
 */
enum class FilterFamily : quint8 {
  Smoothing,
  Frequency,
  Estimation,
  Control,
};

/**
 * @brief One configured filter instance (spec 0133). `step` runs once per sample on the
 *        pipeline thread or a stream worker and must not allocate, lock or take a clock
 *        reading; `retune` recomputes coefficients in place for a new sample rate and returns
 *        false when the parameters cannot work at that rate.
 */
class IDatasetFilter {
public:
  virtual ~IDatasetFilter() = default;

  [[nodiscard]] virtual double step(double x) noexcept = 0;
  [[nodiscard]] virtual bool retune(double sampleRate) noexcept;

  virtual void reset() noexcept = 0;
};

/**
 * @brief One catalog entry. Name and description are untranslated (DatasetFilters context);
 *        @c needsRate says the filter cannot run before the sample rate is known. The factory
 *        validates the parameters, allocates every buffer the instance will ever use, and
 *        returns nullptr with @c error set when the parameters are invalid.
 */
struct FilterDescriptor {
  const char* id;
  const char* name;
  const char* description;
  FilterFamily family;
  bool needsRate;
  QList<NativeParamSpec> (*params)();
  std::unique_ptr<IDatasetFilter> (*make)(const QJsonObject& params, QString& error);
};

/**
 * @brief Measures a source's sample rate from the millisecond timestamps of its samples
 *        (spec 0133 R7). Per-sample steps are useless above 1 kHz because the stamp is whole
 *        milliseconds, so the rate is samples over a window of at least kRateWindowMs.
 */
class RateEstimator {
public:
  RateEstimator() noexcept;

  [[nodiscard]] double rate() const noexcept;
  [[nodiscard]] bool note(qint64 timestampMs) noexcept;

  void reset() noexcept;

private:
  void restart(qint64 timestampMs) noexcept;

private:
  qint64 m_windowStart;
  qint64 m_lastMs;
  double m_rate;
  int m_samples;
  int m_drift;
  bool m_started;
};

/**
 * @brief The per-dataset owner both lanes run: a filter, the rate it is tuned to and the rule
 *        of spec 0133 R7/R8. A value that is not finite passes through without touching the
 *        filter's state, and a filter that needs the rate passes its input through until the
 *        rate is known or when its parameters cannot work at that rate.
 */
class FilterChannel {
public:
  FilterChannel(const FilterDescriptor& descriptor, std::unique_ptr<IDatasetFilter> filter);
  FilterChannel(FilterChannel&&) noexcept            = default;
  FilterChannel& operator=(FilterChannel&&) noexcept = default;
  FilterChannel(const FilterChannel&)                = delete;
  FilterChannel& operator=(const FilterChannel&)     = delete;

  [[nodiscard]] bool failed() const noexcept;
  [[nodiscard]] double rate() const noexcept;
  [[nodiscard]] double step(double x) noexcept;
  [[nodiscard]] double step(double x, qint64 timestampMs) noexcept;

  void reset() noexcept;
  void restart() noexcept;
  void setRate(double sampleRate) noexcept;

private:
  std::unique_ptr<IDatasetFilter> m_filter;
  RateEstimator m_estimator;
  double m_rate;
  bool m_needsRate;
  bool m_ready;
  bool m_failed;
};

[[nodiscard]] QString trFilter(const char* text);
[[nodiscard]] bool filterParamsValid(const QList<NativeParamSpec>& specs,
                                     const QJsonObject& params,
                                     QString& error);
[[nodiscard]] NativeParamSpec filterParam(const char* key,
                                          NativeParamType type,
                                          const char* label,
                                          const char* description,
                                          const QJsonValue& defaultValue,
                                          double minValue = 0.0,
                                          double maxValue = 0.0);

}  // namespace DataModel
