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

#include "DataModel/Filters/FrequencyFilters.h"

#ifdef BUILD_COMMERCIAL

#  include <array>
#  include <cmath>
#  include <complex>
#  include <numbers>
#  include <QCoreApplication>

#  include "Core/SSAssert.h"

using DataModel::FilterDescriptor;
using DataModel::FilterFamily;
using DataModel::IDatasetFilter;
using DataModel::NativeParamSpec;
using DataModel::NativeParamType;

//--------------------------------------------------------------------------------------------------
// Second-order sections
//--------------------------------------------------------------------------------------------------

/**
 * @brief Limits of the frequency parameters, in Hz, and of the notch quality factor.
 */
static constexpr double kMinFrequency = 1e-6;
static constexpr double kMaxFrequency = 1e9;
static constexpr double kMinQuality   = 0.1;
static constexpr double kMaxQuality   = 1000.0;

/**
 * @brief Smallest warped edge tan(pi f / fs) a section is designed for: below it 1 + a1 + a2
 *        cancels to rounding noise and the section's gain at rest is no longer its design's.
 */
static constexpr double kMinWarpedEdge = 1e-6;

/**
 * @brief Coefficients of one second-order section, denominator normalized to a0 = 1.
 */
struct FilterSection {
  double b0;
  double b1;
  double b2;
  double a1;
  double a2;
};

/**
 * @brief A cascade of second-order sections in transposed direct form II, the form whose
 *        state stays small for narrow filters. The first sample starts every section at its
 *        steady state for that input, so a filter switched on over a constant signal shows no
 *        start-up swing.
 */
class BiquadCascade {
public:
  /**
   * @brief Starts empty: no section, no state.
   */
  BiquadCascade() noexcept : m_sections(), m_z1(), m_z2(), m_count(0), m_primed(false) {}

  /**
   * @brief Removes every section and keeps the state, so a redesign continues from the
   *        values the old coefficients left.
   */
  void clear() noexcept { m_count = 0; }

  /**
   * @brief Appends one section; a section past the fixed capacity is dropped.
   */
  void add(const FilterSection& section) noexcept
  {
    SS_ASSERT(m_count < DataModel::kFilterMaxBiquads, return);

    m_sections[static_cast<std::size_t>(m_count)] = section;
    ++m_count;
  }

  /**
   * @brief Runs one sample through every section.
   */
  [[nodiscard]] double step(double x) noexcept
  {
    if (!m_primed) [[unlikely]]
      prime(x);

    double value = x;
    for (int i = 0; i < m_count; ++i) {
      const auto at          = static_cast<std::size_t>(i);
      const FilterSection& s = m_sections[at];
      const double y         = s.b0 * value + m_z1[at];
      m_z1[at]               = s.b1 * value - s.a1 * y + m_z2[at];
      m_z2[at]               = s.b2 * value - s.a2 * y;
      value                  = y;
    }

    return value;
  }

  /**
   * @brief Clears the state; the next sample primes it again.
   */
  void reset() noexcept
  {
    m_z1.fill(0.0);
    m_z2.fill(0.0);
    m_primed = false;
  }

private:
  /**
   * @brief Sets each section's state to its steady state for a constant input @p x. A stable
   *        section has 1 + a1 + a2 > 0, so the division is safe.
   */
  void prime(double x) noexcept
  {
    double value = x;
    for (int i = 0; i < m_count; ++i) {
      const auto at          = static_cast<std::size_t>(i);
      const FilterSection& s = m_sections[at];
      const double y         = value * (s.b0 + s.b1 + s.b2) / (1.0 + s.a1 + s.a2);
      m_z2[at]               = s.b2 * value - s.a2 * y;
      m_z1[at]               = s.b1 * value - s.a1 * y + m_z2[at];
      value                  = y;
    }

    m_primed = true;
  }

private:
  std::array<FilterSection, DataModel::kFilterMaxBiquads> m_sections;
  std::array<double, DataModel::kFilterMaxBiquads> m_z1;
  std::array<double, DataModel::kFilterMaxBiquads> m_z2;
  int m_count;
  bool m_primed;
};

//--------------------------------------------------------------------------------------------------
// Butterworth design
//--------------------------------------------------------------------------------------------------

/**
 * @brief The four responses one Butterworth class designs.
 */
enum class ButterworthKind : quint8 {
  LowPass,
  HighPass,
  BandPass,
  BandStop,
};

/**
 * @brief Returns pole @p k of the upper-half-plane poles of the normalized analog Butterworth
 *        low-pass of order @p order; there are order / 2 of them, plus one real pole at -1
 *        when the order is odd.
 */
[[nodiscard]] static std::complex<double> butterworthPole(int order, int k) noexcept
{
  const double angle =
    std::numbers::pi * 0.5
    + std::numbers::pi * static_cast<double>(2 * k + 1) / static_cast<double>(2 * order);
  return std::polar(1.0, angle);
}

/**
 * @brief Maps two analog poles (a conjugate pair or two real poles) through the bilinear
 *        transform s = (z - 1) / (z + 1) into one section with numerator @p b, scaled to unity
 *        gain at the point @p reference of the unit circle.
 */
[[nodiscard]] static FilterSection sectionFromPoles(std::complex<double> poleA,
                                                    std::complex<double> poleB,
                                                    const std::array<double, 3>& b,
                                                    std::complex<double> reference) noexcept
{
  const std::complex<double> zA = (1.0 + poleA) / (1.0 - poleA);
  const std::complex<double> zB = (1.0 + poleB) / (1.0 - poleB);
  const double a1               = -(zA + zB).real();
  const double a2               = (zA * zB).real();

  const std::complex<double> numerator   = b[0] * reference * reference + b[1] * reference + b[2];
  const std::complex<double> denominator = reference * reference + a1 * reference + a2;
  const double gain                      = std::abs(numerator / denominator);
  if (!(gain > 0.0) || !std::isfinite(gain)) [[unlikely]]
    return {b[0], b[1], b[2], a1, a2};

  return {b[0] / gain, b[1] / gain, b[2] / gain, a1, a2};
}

/**
 * @brief Designs a low-pass or high-pass of @p order with warped cutoff @p k = tan(pi f / fs)
 *        into @p out: one section per conjugate pole pair, plus a first-order section when
 *        the order is odd. The closed forms are the bilinear transform of 1 / (s^2 + d s + 1).
 */
static void designLowHigh(BiquadCascade& out, int order, double k, bool high) noexcept
{
  SS_ASSERT(order >= 1 && order <= DataModel::kFilterMaxOrder, return);
  SS_ASSERT(k > 0.0, return);

  for (int i = 0; i < order / 2; ++i) {
    const double d    = -2.0 * butterworthPole(order, i).real();
    const double norm = 1.0 / (1.0 + d * k + k * k);
    const double a1   = 2.0 * (k * k - 1.0) * norm;
    const double a2   = (1.0 - d * k + k * k) * norm;
    if (high)
      out.add({norm, -2.0 * norm, norm, a1, a2});
    else
      out.add({k * k * norm, 2.0 * k * k * norm, k * k * norm, a1, a2});
  }

  if (order % 2 == 0)
    return;

  const double norm = 1.0 / (1.0 + k);
  if (high)
    out.add({norm, -norm, 0.0, (k - 1.0) * norm, 0.0});
  else
    out.add({k * norm, k * norm, 0.0, (k - 1.0) * norm, 0.0});
}

/**
 * @brief Designs a band-pass or band-stop of @p order per edge between warped edges @p w1 and
 *        @p w2 into @p out, @p order sections in all. Each prototype pole p becomes the two
 *        roots of s^2 - q s + w1 w2 = 0, with q = bw p (pass) or bw / p (stop). Band-pass
 *        zeros sit at z = +1 and -1; band-stop zeros sit on the unit circle at the centre.
 */
static void designBand(BiquadCascade& out, int order, double w1, double w2, bool stop) noexcept
{
  SS_ASSERT(order >= 1 && order <= DataModel::kFilterMaxOrder, return);
  SS_ASSERT(w1 > 0.0 && w2 > w1, return);

  const double bw     = w2 - w1;
  const double centre = w1 * w2;
  const double cosine = (1.0 - centre) / (1.0 + centre);
  const double sine   = std::sqrt(std::max(0.0, 1.0 - cosine * cosine));

  const std::array<double, 3> b =
    stop ? std::array<double, 3>{1.0, -2.0 * cosine, 1.0} : std::array<double, 3>{1.0, 0.0, -1.0};
  const std::complex<double> reference =
    stop ? std::complex<double>(1.0, 0.0) : std::complex<double>(cosine, sine);

  for (int i = 0; i < order / 2; ++i) {
    const std::complex<double> pole = butterworthPole(order, i);
    const std::complex<double> q    = stop ? bw / pole : bw * pole;
    const std::complex<double> root = std::sqrt(q * q - 4.0 * centre);
    const std::complex<double> sA   = (q + root) * 0.5;
    const std::complex<double> sB   = (q - root) * 0.5;
    out.add(sectionFromPoles(sA, std::conj(sA), b, reference));
    out.add(sectionFromPoles(sB, std::conj(sB), b, reference));
  }

  if (order % 2 == 0)
    return;

  const std::complex<double> q(-bw, 0.0);
  const std::complex<double> root = std::sqrt(q * q - 4.0 * centre);
  out.add(sectionFromPoles((q + root) * 0.5, (q - root) * 0.5, b, reference));
}

//--------------------------------------------------------------------------------------------------
// Butterworth filter
//--------------------------------------------------------------------------------------------------

/**
 * @brief Butterworth low-pass, high-pass, band-pass or band-stop: the flattest passband a
 *        given order allows. Frequencies are in Hz and are warped per sample rate, so a
 *        retune keeps the same cutoff at any rate below half of which the cutoff still fits.
 */
class ButterworthFilter final : public IDatasetFilter {
public:
  /**
   * @brief Stores the response, the order and the edge frequencies; a low-pass or high-pass
   *        uses only @p low.
   */
  ButterworthFilter(ButterworthKind kind, int order, double low, double high)
    : m_cascade(), m_low(low), m_high(high), m_order(order), m_kind(kind)
  {
    SS_ASSERT_LOG(order >= 1 && order <= DataModel::kFilterMaxOrder);
    SS_ASSERT_LOG(low > 0.0);
  }

  /**
   * @brief Runs one sample through the designed sections.
   */
  [[nodiscard]] double step(double x) noexcept override { return m_cascade.step(x); }

  /**
   * @brief Redesigns the sections for @p sampleRate; refuses a rate whose half does not lie
   *        above every edge frequency or that puts the lower edge under kMinWarpedEdge, and
   *        then keeps the previous design.
   */
  [[nodiscard]] bool retune(double sampleRate) noexcept override
  {
    const bool band    = m_kind == ButterworthKind::BandPass || m_kind == ButterworthKind::BandStop;
    const double upper = band ? m_high : m_low;
    if (sampleRate <= 0.0 || upper >= 0.5 * sampleRate)
      return false;

    const double w1 = std::tan(std::numbers::pi * m_low / sampleRate);
    if (w1 < kMinWarpedEdge)
      return false;

    m_cascade.clear();
    if (band)
      designBand(m_cascade,
                 m_order,
                 w1,
                 std::tan(std::numbers::pi * m_high / sampleRate),
                 m_kind == ButterworthKind::BandStop);
    else
      designLowHigh(m_cascade, m_order, w1, m_kind == ButterworthKind::HighPass);

    return true;
  }

  /**
   * @brief Clears the sections' state.
   */
  void reset() noexcept override { m_cascade.reset(); }

private:
  BiquadCascade m_cascade;
  double m_low;
  double m_high;
  int m_order;
  ButterworthKind m_kind;
};

/**
 * @brief Returns the order parameter every Butterworth response shares.
 */
[[nodiscard]] static NativeParamSpec orderParam()
{
  return DataModel::filterParam(
    "order",
    NativeParamType::Int,
    QT_TRANSLATE_NOOP("DatasetFilters", "Order"),
    QT_TRANSLATE_NOOP("DatasetFilters",
                      "Steepness of the roll-off: each step adds 6 dB per octave and more "
                      "delay."),
    2,
    1,
    DataModel::kFilterMaxOrder);
}

/**
 * @brief Parameter schema of the low-pass and the high-pass.
 */
[[nodiscard]] static QList<NativeParamSpec> cutoffParams()
{
  auto cutoff = DataModel::filterParam(
    "cutoff",
    NativeParamType::Float,
    QT_TRANSLATE_NOOP("DatasetFilters", "Cutoff (Hz)"),
    QT_TRANSLATE_NOOP("DatasetFilters",
                      "Frequency where the response is 3 dB down. Must be below half the "
                      "sample rate."),
    10.0,
    kMinFrequency,
    kMaxFrequency);

  return {cutoff, orderParam()};
}

/**
 * @brief Parameter schema of the band-pass and the band-stop.
 */
[[nodiscard]] static QList<NativeParamSpec> bandParams()
{
  auto low =
    DataModel::filterParam("lowCutoff",
                           NativeParamType::Float,
                           QT_TRANSLATE_NOOP("DatasetFilters", "Low edge (Hz)"),
                           QT_TRANSLATE_NOOP("DatasetFilters", "Lower 3 dB frequency of the band."),
                           5.0,
                           kMinFrequency,
                           kMaxFrequency);

  auto high = DataModel::filterParam(
    "highCutoff",
    NativeParamType::Float,
    QT_TRANSLATE_NOOP("DatasetFilters", "High edge (Hz)"),
    QT_TRANSLATE_NOOP("DatasetFilters",
                      "Upper 3 dB frequency of the band. Must be below half the sample rate."),
    50.0,
    kMinFrequency,
    kMaxFrequency);

  return {low, high, orderParam()};
}

/**
 * @brief Builds a low-pass or high-pass from validated parameters.
 */
[[nodiscard]] static std::unique_ptr<IDatasetFilter> makeCutoffFilter(const QJsonObject& params,
                                                                      QString& error,
                                                                      ButterworthKind kind)
{
  if (!DataModel::filterParamsValid(cutoffParams(), params, error))
    return nullptr;

  return std::make_unique<ButterworthFilter>(
    kind,
    DataModel::nativeParamInt(params, QStringLiteral("order"), 2),
    DataModel::nativeParamFloat(params, QStringLiteral("cutoff"), 10.0),
    0.0);
}

/**
 * @brief Builds a band-pass or band-stop from validated parameters; the low edge must lie
 *        below the high edge.
 */
[[nodiscard]] static std::unique_ptr<IDatasetFilter> makeBandFilter(const QJsonObject& params,
                                                                    QString& error,
                                                                    ButterworthKind kind)
{
  if (!DataModel::filterParamsValid(bandParams(), params, error))
    return nullptr;

  const double low  = DataModel::nativeParamFloat(params, QStringLiteral("lowCutoff"), 5.0);
  const double high = DataModel::nativeParamFloat(params, QStringLiteral("highCutoff"), 50.0);
  if (low >= high) {
    error =
      QCoreApplication::translate("DatasetFilters", "The low edge must be below the high edge.");
    return nullptr;
  }

  return std::make_unique<ButterworthFilter>(
    kind, DataModel::nativeParamInt(params, QStringLiteral("order"), 2), low, high);
}

/**
 * @brief Factory of the low-pass.
 */
[[nodiscard]] static std::unique_ptr<IDatasetFilter> makeLowPass(const QJsonObject& params,
                                                                 QString& error)
{
  return makeCutoffFilter(params, error, ButterworthKind::LowPass);
}

/**
 * @brief Factory of the high-pass.
 */
[[nodiscard]] static std::unique_ptr<IDatasetFilter> makeHighPass(const QJsonObject& params,
                                                                  QString& error)
{
  return makeCutoffFilter(params, error, ButterworthKind::HighPass);
}

/**
 * @brief Factory of the band-pass.
 */
[[nodiscard]] static std::unique_ptr<IDatasetFilter> makeBandPass(const QJsonObject& params,
                                                                  QString& error)
{
  return makeBandFilter(params, error, ButterworthKind::BandPass);
}

/**
 * @brief Factory of the band-stop.
 */
[[nodiscard]] static std::unique_ptr<IDatasetFilter> makeBandStop(const QJsonObject& params,
                                                                  QString& error)
{
  return makeBandFilter(params, error, ButterworthKind::BandStop);
}

//--------------------------------------------------------------------------------------------------
// Notch
//--------------------------------------------------------------------------------------------------

/**
 * @brief Second-order notch: removes one frequency, such as mains hum, and passes the rest.
 *        The width of the removed band is the centre frequency divided by Q.
 */
class NotchFilter final : public IDatasetFilter {
public:
  /**
   * @brief Stores the centre frequency in Hz and the quality factor.
   */
  NotchFilter(double frequency, double quality)
    : m_cascade(), m_frequency(frequency), m_quality(quality)
  {
    SS_ASSERT_LOG(frequency > 0.0);
    SS_ASSERT_LOG(quality > 0.0);
  }

  /**
   * @brief Runs one sample through the notch.
   */
  [[nodiscard]] double step(double x) noexcept override { return m_cascade.step(x); }

  /**
   * @brief Redesigns the notch for @p sampleRate; refuses a rate whose half does not lie
   *        above the centre frequency, and a quality so low that the stop band w0 / Q would
   *        reach that half, where the design has no stable solution.
   */
  [[nodiscard]] bool retune(double sampleRate) noexcept override
  {
    if (sampleRate <= 0.0 || m_frequency >= 0.5 * sampleRate)
      return false;

    const double w0   = 2.0 * std::numbers::pi * m_frequency / sampleRate;
    const double half = w0 / (2.0 * m_quality);
    if (half >= 0.5 * std::numbers::pi || std::tan(0.5 * w0) < kMinWarpedEdge)
      return false;

    const double gain   = 1.0 / (1.0 + std::tan(half));
    const double centre = -2.0 * gain * std::cos(w0);

    m_cascade.clear();
    m_cascade.add({gain, centre, gain, centre, 2.0 * gain - 1.0});
    return true;
  }

  /**
   * @brief Clears the notch's state.
   */
  void reset() noexcept override { m_cascade.reset(); }

private:
  BiquadCascade m_cascade;
  double m_frequency;
  double m_quality;
};

/**
 * @brief Parameter schema of the notch.
 */
[[nodiscard]] static QList<NativeParamSpec> notchParams()
{
  auto frequency = DataModel::filterParam(
    "frequency",
    NativeParamType::Float,
    QT_TRANSLATE_NOOP("DatasetFilters", "Frequency (Hz)"),
    QT_TRANSLATE_NOOP("DatasetFilters",
                      "Frequency to remove, such as 50 or 60 for mains hum. Must be below "
                      "half the sample rate."),
    50.0,
    kMinFrequency,
    kMaxFrequency);

  auto quality = DataModel::filterParam(
    "quality",
    NativeParamType::Float,
    QT_TRANSLATE_NOOP("DatasetFilters", "Q"),
    QT_TRANSLATE_NOOP("DatasetFilters",
                      "Sharpness: the removed band is the frequency divided by Q. Higher is "
                      "narrower and rings longer."),
    30.0,
    kMinQuality,
    kMaxQuality);

  return {frequency, quality};
}

/**
 * @brief Builds a notch from validated parameters.
 */
[[nodiscard]] static std::unique_ptr<IDatasetFilter> makeNotch(const QJsonObject& params,
                                                               QString& error)
{
  if (!DataModel::filterParamsValid(notchParams(), params, error))
    return nullptr;

  return std::make_unique<NotchFilter>(
    DataModel::nativeParamFloat(params, QStringLiteral("frequency"), 50.0),
    DataModel::nativeParamFloat(params, QStringLiteral("quality"), 30.0));
}

#endif

//--------------------------------------------------------------------------------------------------
// Family list
//--------------------------------------------------------------------------------------------------

/**
 * @brief Returns the frequency family in display order. Empty in a GPL build.
 */
QList<const DataModel::FilterDescriptor*> DataModel::frequencyFilters()
{
#ifndef BUILD_COMMERCIAL
  return {};
#else
  static const FilterDescriptor s_lowPass{
    "low_pass",
    QT_TRANSLATE_NOOP("DatasetFilters", "Low-Pass"),
    QT_TRANSLATE_NOOP("DatasetFilters",
                      "Keeps slow changes and removes everything above a cutoff frequency."),
    FilterFamily::Frequency,
    true,
    &cutoffParams,
    &makeLowPass};

  static const FilterDescriptor s_highPass{
    "high_pass",
    QT_TRANSLATE_NOOP("DatasetFilters", "High-Pass"),
    QT_TRANSLATE_NOOP("DatasetFilters",
                      "Removes offset and slow drift and keeps everything above a cutoff "
                      "frequency."),
    FilterFamily::Frequency,
    true,
    &cutoffParams,
    &makeHighPass};

  static const FilterDescriptor s_bandPass{
    "band_pass",
    QT_TRANSLATE_NOOP("DatasetFilters", "Band-Pass"),
    QT_TRANSLATE_NOOP("DatasetFilters", "Keeps only the frequencies between two edges."),
    FilterFamily::Frequency,
    true,
    &bandParams,
    &makeBandPass};

  static const FilterDescriptor s_bandStop{
    "band_stop",
    QT_TRANSLATE_NOOP("DatasetFilters", "Band-Stop"),
    QT_TRANSLATE_NOOP("DatasetFilters", "Removes the frequencies between two edges."),
    FilterFamily::Frequency,
    true,
    &bandParams,
    &makeBandStop};

  static const FilterDescriptor s_notch{
    "notch",
    QT_TRANSLATE_NOOP("DatasetFilters", "Notch"),
    QT_TRANSLATE_NOOP("DatasetFilters",
                      "Removes one frequency, such as mains hum, and passes the rest."),
    FilterFamily::Frequency,
    true,
    &notchParams,
    &makeNotch};

  return {&s_lowPass, &s_highPass, &s_bandPass, &s_bandStop, &s_notch};
#endif
}
