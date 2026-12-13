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

#include "DataModel/Filters/SmoothingFilters.h"

#ifdef BUILD_COMMERCIAL

#  include <algorithm>
#  include <array>
#  include <cmath>
#  include <numeric>
#  include <QCoreApplication>
#  include <vector>

#  include "Core/SSAssert.h"

using DataModel::FilterDescriptor;
using DataModel::FilterFamily;
using DataModel::IDatasetFilter;
using DataModel::NativeParamSpec;
using DataModel::NativeParamType;

//--------------------------------------------------------------------------------------------------
// Shared window helpers
//--------------------------------------------------------------------------------------------------

/**
 * @brief Scale that turns a median absolute deviation into a standard deviation estimate for
 *        normally distributed data.
 */
static constexpr double kMadToSigma = 1.4826;

/**
 * @brief Highest polynomial order the Savitzky-Golay fit offers.
 */
static constexpr int kSavGolMaxOrder = 5;

/**
 * @brief Reads the "window" parameter and refuses an even length where the filter needs a
 *        centre sample; returns 0 with @p error set on refusal.
 */
[[nodiscard]] static int readOddWindow(const QJsonObject& params, int fallback, QString& error)
{
  const int window = DataModel::nativeParamInt(params, QStringLiteral("window"), fallback);
  if (window % 2 == 1)
    return window;

  error =
    QCoreApplication::translate("DatasetFilters", "The window must be an odd number of samples.");
  return 0;
}

/**
 * @brief The last N samples kept twice: in arrival order, to know which one leaves, and in
 *        ascending order, to read the median without sorting. Insert and remove are one
 *        binary search and one block move each; nothing allocates after construction.
 */
class SortedWindow {
public:
  /**
   * @brief Allocates both copies for @p size samples.
   */
  explicit SortedWindow(int size)
    : m_ring(static_cast<std::size_t>(size))
    , m_sorted(static_cast<std::size_t>(size))
    , m_size(size)
    , m_count(0)
    , m_head(0)
  {
    SS_ASSERT_LOG(size >= 1);
    SS_ASSERT_LOG(size <= DataModel::kFilterMaxWindow);
  }

  /**
   * @brief Adds @p x, dropping the oldest sample once the window is full.
   */
  void push(double x) noexcept
  {
    auto* first = m_sorted.data();
    if (m_count == m_size) {
      auto* gone =
        std::lower_bound(first, first + m_count, m_ring[static_cast<std::size_t>(m_head)]);
      std::copy(gone + 1, first + m_count, gone);
      --m_count;
    }

    auto* slot = std::upper_bound(first, first + m_count, x);
    std::copy_backward(slot, first + m_count, first + m_count + 1);
    *slot = x;
    ++m_count;

    m_ring[static_cast<std::size_t>(m_head)] = x;
    m_head                                   = (m_head + 1) % m_size;
  }

  /**
   * @brief Returns the median of the samples held; an even count averages the middle pair.
   */
  [[nodiscard]] double median() const noexcept
  {
    if (m_count == 0) [[unlikely]]
      return 0.0;

    const auto mid = static_cast<std::size_t>(m_count / 2);
    if (m_count % 2 == 1)
      return m_sorted[mid];

    return 0.5 * (m_sorted[mid - 1] + m_sorted[mid]);
  }

  /**
   * @brief True once the window holds its full length.
   */
  [[nodiscard]] bool full() const noexcept { return m_count == m_size; }

  /**
   * @brief Returns the samples in ascending order; count() of them are valid.
   */
  [[nodiscard]] const double* sorted() const noexcept { return m_sorted.data(); }

  /**
   * @brief Returns how many samples the window holds.
   */
  [[nodiscard]] int count() const noexcept { return m_count; }

  /**
   * @brief Empties the window.
   */
  void reset() noexcept
  {
    m_count = 0;
    m_head  = 0;
  }

private:
  std::vector<double> m_ring;
  std::vector<double> m_sorted;
  int m_size;
  int m_count;
  int m_head;
};

//--------------------------------------------------------------------------------------------------
// Moving average
//--------------------------------------------------------------------------------------------------

/**
 * @brief Mean of the last N samples from a running sum. The sum is rebuilt from the buffer
 *        once per pass over it, so rounding error cannot accumulate over a long session.
 */
class MovingAverageFilter final : public IDatasetFilter {
public:
  /**
   * @brief Allocates the window for @p size samples.
   */
  explicit MovingAverageFilter(int size)
    : m_ring(static_cast<std::size_t>(size), 0.0), m_sum(0.0), m_size(size), m_count(0), m_head(0)
  {
    SS_ASSERT_LOG(size >= 1);
    SS_ASSERT_LOG(size <= DataModel::kFilterMaxWindow);
  }

  /**
   * @brief Returns the mean of the samples seen so far, at most the window length.
   */
  [[nodiscard]] double step(double x) noexcept override
  {
    auto& cell = m_ring[static_cast<std::size_t>(m_head)];
    if (m_count == m_size)
      m_sum -= cell;
    else
      ++m_count;

    cell   = x;
    m_sum += x;

    if (++m_head == m_size) {
      m_head = 0;
      m_sum  = std::accumulate(m_ring.cbegin(), m_ring.cend(), 0.0);
    }

    return m_sum / static_cast<double>(m_count);
  }

  /**
   * @brief Empties the window.
   */
  void reset() noexcept override
  {
    std::fill(m_ring.begin(), m_ring.end(), 0.0);
    m_sum   = 0.0;
    m_count = 0;
    m_head  = 0;
  }

private:
  std::vector<double> m_ring;
  double m_sum;
  int m_size;
  int m_count;
  int m_head;
};

/**
 * @brief Parameter schema of the moving average.
 */
[[nodiscard]] static QList<NativeParamSpec> movingAverageParams()
{
  return {DataModel::filterParam(
    "window",
    NativeParamType::Int,
    QT_TRANSLATE_NOOP("DatasetFilters", "Window (samples)"),
    QT_TRANSLATE_NOOP("DatasetFilters", "How many of the latest samples are averaged."),
    8,
    2,
    DataModel::kFilterMaxWindow)};
}

/**
 * @brief Builds a moving average from validated parameters.
 */
[[nodiscard]] static std::unique_ptr<IDatasetFilter> makeMovingAverage(const QJsonObject& params,
                                                                       QString& error)
{
  if (!DataModel::filterParamsValid(movingAverageParams(), params, error))
    return nullptr;

  return std::make_unique<MovingAverageFilter>(
    DataModel::nativeParamInt(params, QStringLiteral("window"), 8));
}

//--------------------------------------------------------------------------------------------------
// Exponential smoothing
//--------------------------------------------------------------------------------------------------

/**
 * @brief First-order lag y += a (x - y) whose coefficient comes from a time constant in
 *        seconds, a = 1 - exp(-1 / (rate * tau)), so the response is the same at any rate.
 */
class ExponentialFilter final : public IDatasetFilter {
public:
  /**
   * @brief Stores the time constant; the coefficient waits for the sample rate.
   */
  explicit ExponentialFilter(double timeConstant)
    : m_tau(timeConstant), m_alpha(1.0), m_y(0.0), m_primed(false)
  {
    SS_ASSERT_LOG(timeConstant > 0.0);
  }

  /**
   * @brief Starts at the first sample, then moves toward each new one by the coefficient.
   */
  [[nodiscard]] double step(double x) noexcept override
  {
    if (!m_primed) [[unlikely]] {
      m_primed = true;
      m_y      = x;
      return x;
    }

    m_y += m_alpha * (x - m_y);
    return m_y;
  }

  /**
   * @brief Recomputes the coefficient for @p sampleRate.
   */
  [[nodiscard]] bool retune(double sampleRate) noexcept override
  {
    if (sampleRate <= 0.0)
      return false;

    m_alpha = 1.0 - std::exp(-1.0 / (sampleRate * m_tau));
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
  double m_tau;
  double m_alpha;
  double m_y;
  bool m_primed;
};

/**
 * @brief Parameter schema of exponential smoothing.
 */
[[nodiscard]] static QList<NativeParamSpec> exponentialParams()
{
  return {DataModel::filterParam(
    "timeConstant",
    NativeParamType::Float,
    QT_TRANSLATE_NOOP("DatasetFilters", "Time constant (s)"),
    QT_TRANSLATE_NOOP("DatasetFilters",
                      "Time the output takes to cover 63 % of a step in the input."),
    0.1,
    1e-6,
    1e6)};
}

/**
 * @brief Builds exponential smoothing from validated parameters.
 */
[[nodiscard]] static std::unique_ptr<IDatasetFilter> makeExponential(const QJsonObject& params,
                                                                     QString& error)
{
  if (!DataModel::filterParamsValid(exponentialParams(), params, error))
    return nullptr;

  return std::make_unique<ExponentialFilter>(
    DataModel::nativeParamFloat(params, QStringLiteral("timeConstant"), 0.1));
}

//--------------------------------------------------------------------------------------------------
// Median
//--------------------------------------------------------------------------------------------------

/**
 * @brief Median of the last N samples: removes isolated spikes and keeps edges sharp.
 */
class MedianFilter final : public IDatasetFilter {
public:
  /**
   * @brief Allocates the window for @p size samples.
   */
  explicit MedianFilter(int size) : m_window(size) {}

  /**
   * @brief Returns the median of the samples seen so far, at most the window length.
   */
  [[nodiscard]] double step(double x) noexcept override
  {
    m_window.push(x);
    return m_window.median();
  }

  /**
   * @brief Empties the window.
   */
  void reset() noexcept override { m_window.reset(); }

private:
  SortedWindow m_window;
};

/**
 * @brief Parameter schema of the median filter.
 */
[[nodiscard]] static QList<NativeParamSpec> medianParams()
{
  return {DataModel::filterParam(
    "window",
    NativeParamType::Int,
    QT_TRANSLATE_NOOP("DatasetFilters", "Window (samples)"),
    QT_TRANSLATE_NOOP("DatasetFilters",
                      "Odd number of samples. A spike shorter than half the window is removed."),
    5,
    3,
    DataModel::kFilterMaxWindow)};
}

/**
 * @brief Builds a median filter from validated parameters.
 */
[[nodiscard]] static std::unique_ptr<IDatasetFilter> makeMedian(const QJsonObject& params,
                                                                QString& error)
{
  if (!DataModel::filterParamsValid(medianParams(), params, error))
    return nullptr;

  const int window = readOddWindow(params, 5, error);
  if (window == 0)
    return nullptr;

  return std::make_unique<MedianFilter>(window);
}

//--------------------------------------------------------------------------------------------------
// Savitzky-Golay
//--------------------------------------------------------------------------------------------------

/**
 * @brief Solves the symmetric system @p g w = e0 in place by Gaussian elimination with
 *        partial pivoting and returns false when it is singular. The size is at most
 *        kSavGolMaxOrder + 1, so every loop has a small fixed bound.
 */
[[nodiscard]] static bool solveFirstColumn(
  std::array<std::array<double, kSavGolMaxOrder + 1>, kSavGolMaxOrder + 1>& g,
  std::array<double, kSavGolMaxOrder + 1>& w,
  int n)
{
  SS_ASSERT(n >= 1 && n <= kSavGolMaxOrder + 1, return false);

  w.fill(0.0);
  w[0] = 1.0;

  for (int col = 0; col < n; ++col) {
    int pivot = col;
    for (int row = col + 1; row < n; ++row)
      if (std::abs(g[row][col]) > std::abs(g[pivot][col]))
        pivot = row;

    if (std::abs(g[pivot][col]) < 1e-300)
      return false;

    std::swap(g[col], g[pivot]);
    std::swap(w[col], w[pivot]);

    for (int row = col + 1; row < n; ++row) {
      const double factor  = g[row][col] / g[col][col];
      w[row]              -= factor * w[col];
      for (int k = col; k < n; ++k)
        g[row][k] -= factor * g[col][k];
    }
  }

  for (int row = n - 1; row >= 0; --row) {
    double sum = w[row];
    for (int k = row + 1; k < n; ++k)
      sum -= g[row][k] * w[k];

    w[row] = sum / g[row][row];
  }

  return true;
}

/**
 * @brief Least-squares polynomial fit over the last N samples, read at the window's centre:
 *        smooths like a moving average of the same length but keeps peak height and width.
 *        The output lags the input by (N - 1) / 2 samples. The fit reduces to one fixed set of
 *        weights, computed once here on positions scaled to [-1, 1] to stay well conditioned.
 */
class SavitzkyGolayFilter final : public IDatasetFilter {
public:
  /**
   * @brief Allocates the window and computes the weights for @p size and @p order.
   */
  SavitzkyGolayFilter(int size, int order)
    : m_ring(static_cast<std::size_t>(size), 0.0)
    , m_weights(static_cast<std::size_t>(size), 0.0)
    , m_size(size)
    , m_count(0)
    , m_head(0)
    , m_valid(false)
  {
    SS_ASSERT(size >= 3 && size <= DataModel::kFilterMaxWindow, return);
    SS_ASSERT(order >= 1 && order <= kSavGolMaxOrder && order < size, return);

    const int terms   = order + 1;
    const double half = 0.5 * static_cast<double>(size - 1);
    std::array<std::array<double, kSavGolMaxOrder + 1>, kSavGolMaxOrder + 1> gram{};
    for (int i = 0; i < size; ++i) {
      const double u = (static_cast<double>(i) - half) / half;
      double row     = 1.0;
      for (int j = 0; j < terms; ++j) {
        double cell = row;
        for (int k = 0; k < terms; ++k) {
          gram[static_cast<std::size_t>(j)][static_cast<std::size_t>(k)] += cell;
          cell                                                           *= u;
        }

        row *= u;
      }
    }

    std::array<double, kSavGolMaxOrder + 1> solved{};
    m_valid = solveFirstColumn(gram, solved, terms);
    for (int i = 0; i < size && m_valid; ++i) {
      const double u = (static_cast<double>(i) - half) / half;
      double power   = 1.0;
      double weight  = 0.0;
      for (int j = 0; j < terms; ++j) {
        weight += solved[static_cast<std::size_t>(j)] * power;
        power  *= u;
      }

      m_weights[static_cast<std::size_t>(i)] = weight;
    }
  }

  /**
   * @brief True when the weights could be computed.
   */
  [[nodiscard]] bool valid() const noexcept { return m_valid; }

  /**
   * @brief Passes the input through until the window is full, then returns the fitted value
   *        at the window's centre.
   */
  [[nodiscard]] double step(double x) noexcept override
  {
    m_ring[static_cast<std::size_t>(m_head)] = x;
    m_head                                   = (m_head + 1) % m_size;
    if (m_count < m_size) [[unlikely]] {
      ++m_count;
      if (m_count < m_size)
        return x;
    }

    const auto size  = static_cast<std::size_t>(m_size);
    const auto first = static_cast<std::size_t>(m_head);
    double sum       = 0.0;
    for (std::size_t i = 0; i < size; ++i) {
      const std::size_t at  = first + i < size ? first + i : first + i - size;
      sum                  += m_weights[i] * m_ring[at];
    }

    return sum;
  }

  /**
   * @brief Empties the window.
   */
  void reset() noexcept override
  {
    m_count = 0;
    m_head  = 0;
  }

private:
  std::vector<double> m_ring;
  std::vector<double> m_weights;
  int m_size;
  int m_count;
  int m_head;
  bool m_valid;
};

/**
 * @brief Parameter schema of the Savitzky-Golay filter.
 */
[[nodiscard]] static QList<NativeParamSpec> savitzkyGolayParams()
{
  auto window = DataModel::filterParam(
    "window",
    NativeParamType::Int,
    QT_TRANSLATE_NOOP("DatasetFilters", "Window (samples)"),
    QT_TRANSLATE_NOOP("DatasetFilters",
                      "Odd number of samples the polynomial is fitted to. Longer smooths more "
                      "and delays more."),
    11,
    5,
    DataModel::kFilterMaxWindow);

  auto order = DataModel::filterParam(
    "order",
    NativeParamType::Int,
    QT_TRANSLATE_NOOP("DatasetFilters", "Polynomial order"),
    QT_TRANSLATE_NOOP("DatasetFilters",
                      "Degree of the fitted polynomial. Higher follows sharp peaks more "
                      "closely and smooths less."),
    2,
    2,
    kSavGolMaxOrder);

  return {window, order};
}

/**
 * @brief Builds a Savitzky-Golay filter from validated parameters.
 */
[[nodiscard]] static std::unique_ptr<IDatasetFilter> makeSavitzkyGolay(const QJsonObject& params,
                                                                       QString& error)
{
  if (!DataModel::filterParamsValid(savitzkyGolayParams(), params, error))
    return nullptr;

  const int window = readOddWindow(params, 11, error);
  if (window == 0)
    return nullptr;

  const int order = DataModel::nativeParamInt(params, QStringLiteral("order"), 2);
  if (order >= window) {
    error = QCoreApplication::translate("DatasetFilters",
                                        "The polynomial order must be lower than the window.");
    return nullptr;
  }

  auto filter = std::make_unique<SavitzkyGolayFilter>(window, order);
  if (filter->valid())
    return filter;

  error =
    QCoreApplication::translate("DatasetFilters", "This window and order have no stable solution.");
  return nullptr;
}

//--------------------------------------------------------------------------------------------------
// Spike rejection
//--------------------------------------------------------------------------------------------------

/**
 * @brief Hampel identifier: a sample further from the window's median than a number of
 *        robust standard deviations is replaced by that median; every other sample passes
 *        untouched, so the signal is not smoothed. The raw sample stays in the window either
 *        way, which is what lets a real level change win after half a window.
 */
class SpikeRejectionFilter final : public IDatasetFilter {
public:
  /**
   * @brief Allocates the window and the deviation scratch for @p size samples.
   */
  SpikeRejectionFilter(int size, double threshold)
    : m_window(size), m_scratch(static_cast<std::size_t>(size), 0.0), m_threshold(threshold)
  {
    SS_ASSERT_LOG(size >= 3);
    SS_ASSERT_LOG(threshold > 0.0);
  }

  /**
   * @brief Passes the input through until the window is full, then replaces it by the median
   *        when it is an outlier.
   */
  [[nodiscard]] double step(double x) noexcept override
  {
    m_window.push(x);
    if (!m_window.full()) [[unlikely]]
      return x;

    const double median  = m_window.median();
    const double* sorted = m_window.sorted();
    const auto count     = static_cast<std::size_t>(m_window.count());
    for (std::size_t i = 0; i < count; ++i)
      m_scratch[i] = std::abs(sorted[i] - median);

    auto middle = m_scratch.begin() + static_cast<std::ptrdiff_t>(count / 2);
    std::nth_element(m_scratch.begin(), middle, m_scratch.end());

    const double limit = m_threshold * kMadToSigma * *middle;
    return std::abs(x - median) > limit ? median : x;
  }

  /**
   * @brief Empties the window.
   */
  void reset() noexcept override { m_window.reset(); }

private:
  SortedWindow m_window;
  std::vector<double> m_scratch;
  double m_threshold;
};

/**
 * @brief Parameter schema of spike rejection.
 */
[[nodiscard]] static QList<NativeParamSpec> spikeRejectionParams()
{
  auto window = DataModel::filterParam(
    "window",
    NativeParamType::Int,
    QT_TRANSLATE_NOOP("DatasetFilters", "Window (samples)"),
    QT_TRANSLATE_NOOP("DatasetFilters", "Odd number of samples a new value is compared against."),
    7,
    5,
    DataModel::kFilterMaxWindow);

  auto threshold = DataModel::filterParam(
    "threshold",
    NativeParamType::Float,
    QT_TRANSLATE_NOOP("DatasetFilters", "Threshold (standard deviations)"),
    QT_TRANSLATE_NOOP("DatasetFilters",
                      "How far from the window's median a value may be before it is replaced. "
                      "Lower rejects more."),
    3.0,
    0.5,
    100.0);

  return {window, threshold};
}

/**
 * @brief Builds spike rejection from validated parameters.
 */
[[nodiscard]] static std::unique_ptr<IDatasetFilter> makeSpikeRejection(const QJsonObject& params,
                                                                        QString& error)
{
  if (!DataModel::filterParamsValid(spikeRejectionParams(), params, error))
    return nullptr;

  const int window = readOddWindow(params, 7, error);
  if (window == 0)
    return nullptr;

  return std::make_unique<SpikeRejectionFilter>(
    window, DataModel::nativeParamFloat(params, QStringLiteral("threshold"), 3.0));
}

#endif

//--------------------------------------------------------------------------------------------------
// Family list
//--------------------------------------------------------------------------------------------------

/**
 * @brief Returns the smoothing family in display order. Empty in a GPL build.
 */
QList<const DataModel::FilterDescriptor*> DataModel::smoothingFilters()
{
#ifndef BUILD_COMMERCIAL
  return {};
#else
  static const FilterDescriptor s_movingAverage{
    "moving_average",
    QT_TRANSLATE_NOOP("DatasetFilters", "Moving Average"),
    QT_TRANSLATE_NOOP("DatasetFilters", "Averages the latest samples to reduce random noise."),
    FilterFamily::Smoothing,
    false,
    &movingAverageParams,
    &makeMovingAverage};

  static const FilterDescriptor s_exponential{
    "exponential",
    QT_TRANSLATE_NOOP("DatasetFilters", "Exponential Smoothing"),
    QT_TRANSLATE_NOOP("DatasetFilters",
                      "Follows the input with a first-order lag set by a time constant."),
    FilterFamily::Smoothing,
    true,
    &exponentialParams,
    &makeExponential};

  static const FilterDescriptor s_median{
    "median",
    QT_TRANSLATE_NOOP("DatasetFilters", "Median"),
    QT_TRANSLATE_NOOP("DatasetFilters", "Removes short spikes without blurring edges."),
    FilterFamily::Smoothing,
    false,
    &medianParams,
    &makeMedian};

  static const FilterDescriptor s_savitzkyGolay{
    "savitzky_golay",
    QT_TRANSLATE_NOOP("DatasetFilters", "Savitzky-Golay"),
    QT_TRANSLATE_NOOP("DatasetFilters", "Smooths while keeping the height and width of peaks."),
    FilterFamily::Smoothing,
    false,
    &savitzkyGolayParams,
    &makeSavitzkyGolay};

  static const FilterDescriptor s_spikeRejection{
    "spike_rejection",
    QT_TRANSLATE_NOOP("DatasetFilters", "Spike Rejection"),
    QT_TRANSLATE_NOOP("DatasetFilters",
                      "Replaces outliers with the local median and leaves other samples alone."),
    FilterFamily::Smoothing,
    false,
    &spikeRejectionParams,
    &makeSpikeRejection};

  return {&s_movingAverage, &s_exponential, &s_median, &s_savitzkyGolay, &s_spikeRejection};
#endif
}
