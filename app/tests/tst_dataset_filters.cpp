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

#include <array>
#include <cmath>
#include <limits>
#include <numbers>
#include <QFile>
#include <QJsonDocument>
#include <QJsonObject>
#include <QSet>
#include <QString>
#include <QTest>
#include <vector>

#include "DataModel/Filters/DatasetFilter.h"
#include "DataModel/Filters/FilterRegistry.h"

/**
 * @file tst_dataset_filters.cpp
 * @brief The built-in dataset filters (spec 0133): every catalog entry against an independent
 *        reference (SciPy for the Butterworth, notch, Savitzky-Golay and lead-lag responses,
 *        textbook forms for the rest), the parameter refusals, the Nyquist refusal, the
 *        frame-lane rate measurement and the not-finite pass-through rule.
 */

namespace {

using namespace DataModel;

/**
 * @brief Sample rate, length and probe points of the reference runs. The references were
 *        computed once at these indices by the generator kept with the spec's premise notes.
 */
constexpr double kRate = 1000.0;
constexpr int kSamples = 400;
constexpr int kProbes  = 12;
constexpr double kTol  = 1e-9;
constexpr std::array<int, kProbes> kProbeIndex{0, 1, 2, 5, 10, 20, 50, 100, 150, 200, 300, 399};

/**
 * @brief One reference run: filter id, parameters as JSON and the expected output at
 *        kProbeIndex for the input of testInput().
 */
struct Reference {
  const char* id;
  const char* params;
  std::array<double, kProbes> expected;
};

// clang-format off
// code-verify off
const Reference kReferences[] = {
  {"moving_average", "{\"window\":8}",
   {-0.125, 0.08390097955064807, 0.2309470456541308, 0.22952658760252242, 0.1868749222584546, 0.4694502335937531, 1.0013571340961944, 0.10655192935469915, -1.007153737014987, -0.1380838263911377, 0.11758134111940369, -0.15546517963305392}},
  {"exponential", "{\"timeConstant\":0.02}",
   {-0.125, -0.10462355800990064, -0.07391454401101721, -0.03307275576250387, 0.01751261072060988, 0.221895551001856, 0.7211209986081014, 0.4057547119106904, -0.7617652949115218, -0.4773025035267185, 0.4081254353080666, -0.5055418283623179}},
  {"median", "{\"window\":5}",
   {-0.125, 0.08390097955064807, 0.29280195910129614, 0.29280195910129614, 0.10228612005301535, 0.8771084047888276, 0.6939977132837386, -0.3182157350626914, -1.2705244683439094, -0.4131884641181719, -0.24468632329798745, -0.39574313557188223}},
  {"savitzky_golay", "{\"window\":11,\"order\":2}",
   {-0.125, 0.29280195910129614, 0.5250391778610962, -0.041869925811888004, 0.012907156772599335, 0.19830146912699143, 1.1389594637113902, 0.2915623956907516, -0.8512201715915358, -0.01280431843446474, 0.2852549776186295, 0.02837387232377345}},
  {"savitzky_golay", "{\"window\":21,\"order\":4}",
   {-0.125, 0.29280195910129614, 0.5250391778610962, -0.041869925811888004, 0.8507217231107594, 0.2937978726637941, 0.9687879482028635, 0.3173624521781993, -0.9398063735151042, -0.3083768392618659, 0.30953021173053863, -0.32620989589390853}},
  {"spike_rejection", "{\"window\":7,\"threshold\":1.5}",
   {-0.125, 0.29280195910129614, 0.5250391778610962, -0.041869925811888004, 0.8507217231107594, 0.8890308196151805, 1.0808823529411757, 0.0367647058823516, -1.0073529411764799, -0.0514705882352973, 0.11029411764704057, -0.39574313557188223}},
  {"low_pass", "{\"cutoff\":10,\"order\":2}",
   {-0.124999999999995, -0.12460530589689159, -0.12284218687190462, -0.10706113013605471, -0.08154795798636809, 0.04128451068480045, 0.6711619830936807, 0.6550078239760526, -0.7129431310149826, -0.6730837004542828, 0.6571682328059628, -0.6929657655899008}},
  {"low_pass", "{\"cutoff\":40,\"order\":5}",
   {-0.1250000000000002, -0.12499106064576143, -0.12490396313329426, -0.12009844371820472, -0.05375832772300494, 0.22651708056818762, 0.9101432814523179, 0.3820973931030683, -0.9296042026485978, -0.4014465547793644, 0.38496628428379864, -0.4278286382482914}},
  {"low_pass", "{\"cutoff\":25,\"order\":8}",
   {-0.12499999999999967, -0.12499999958906678, -0.12499999311655312, -0.12499865367554656, -0.12484476246296398, -0.11311332324891368, 0.4959570946205088, 0.8523458960220792, -0.5232825073822966, -0.8637551274212698, 0.848900251667685, -0.8794178805716251}},
  {"high_pass", "{\"cutoff\":50,\"order\":3}",
   {2.7755575615628914e-17, 0.3047617629668738, 0.28341305828534213, -0.4433987197580517, 0.5065902309400585, -0.03998476627595807, 0.42268010667687295, 0.41333533519864496, 0.3814044604889594, 0.3201158221046982, 0.4178573064335504, 0.05253608301678217}},
  {"band_pass", "{\"lowCutoff\":80,\"highCutoff\":160,\"order\":2}",
   {0.0, 0.01927395729145941, 0.07796241875827972, -0.07178536865953355, 0.40758354758723997, 0.3679188944523467, -0.1039018052011987, -0.13958446736371843, -0.13256806619026185, -0.08562255066782717, -0.05584248526307911, -0.451943275848252}},
  {"band_pass", "{\"lowCutoff\":100,\"highCutoff\":140,\"order\":3}",
   {-2.168404344971009e-19, 0.0006546999944077894, 0.0036637180067790234, -0.0028600070658055896, 0.07832491336515572, 0.25011290367015593, -0.09741393870591487, -0.08255260569423567, -0.06506290707661239, -0.051087705857574744, -0.05506417234034493, -0.40099711506871216}},
  {"band_stop", "{\"lowCutoff\":100,\"highCutoff\":140,\"order\":4}",
   {-0.1250000000000001, 0.17554983046251887, 0.19776060258640138, 0.16417085735297612, 0.10935963661019378, 0.577132280752146, 1.018784536410455, 0.09491281577549979, -0.9245734985654515, -0.020428863585855828, 0.05405352895336933, -0.014918653147586391}},
  {"notch", "{\"frequency\":120,\"quality\":10}",
   {-0.125, 0.27761648069992007, 0.4800779878233597, -0.00824780938017202, 0.6881257456935475, 0.7212204328448457, 1.0878664388856862, 0.06062478000394508, -0.9902486154606572, -0.05502740451210654, 0.08860439699134712, -0.037033950007547375}},
  {"kalman_value", "{\"processNoise\":0.5,\"measurementNoise\":0.04}",
   {-0.125, 0.08519850116276387, 0.2348313034758434, 0.22646904396082584, 0.22167485075964571, 0.46544760960298404, 0.8734024197339016, 0.17797165234717913, -1.003673868290406, -0.3192618152609292, 0.18937666951829782, -0.3642484239120703}},
  {"kalman_rate", "{\"processNoise\":400,\"measurementNoise\":0.04}",
   {-0.125, 0.15353479414215848, 0.4476273477721343, 0.24420275585495604, 0.30887589582358105, 0.6633689122391698, 1.0744849580996427, 0.16446092082386085, -1.2420090236991506, -0.2717845096007714, 0.17101989284570365, -0.3173404343431449}},
  {"one_euro", "{\"minCutoff\":2,\"beta\":0.05,\"derivativeCutoff\":1}",
   {-0.125, -0.11948120673715852, -0.11068509213638292, -0.09739832498078566, -0.07879825430455306, -0.00016861989237385022, 0.29461382432782146, 0.42967865597880717, -0.16397066051087983, -0.38048835913399554, 0.36867556856286665, -0.4024546607818121}},
  {"rate_limiter", "{\"risingRate\":20,\"fallingRate\":5}",
   {-0.125, -0.105, -0.08499999999999999, -0.041869925811888004, 0.008130074188112006, 0.158130074188112, 0.6335840077337473, 0.8085840077337475, 0.5585840077337473, 0.30858400773374706, 0.8665911587226747, 0.37159115872267423}},
  {"deadband", "{\"threshold\":0.3}",
   {-0.125, 0.29280195910129614, 0.29280195910129614, -0.041869925811888004, 0.8507217231107594, 0.8771084047888276, 1.0808823529411757, 0.0367647058823516, -1.0073529411764799, -0.0514705882352973, 0.11029411764704057, -0.5896590523534454}},
  {"derivative", "{\"timeConstant\":0.01}",
   {0.0, 37.98199628193601, 55.64156196174184, -7.084876356750011, 74.70820409954894, 50.287269564580974, 22.480051615901296, -18.658530716327405, -3.6781366263592914, 29.5948147687471, -12.260510149616762, -0.7122824440910956}},
  {"lead_lag", "{\"gain\":2,\"leadTime\":0.05,\"lagTime\":0.2}",
   {-0.2500000000000009, -0.039536170228275644, 0.08056906260549335, -0.19298760259714634, 0.2603484071102703, 0.3249265306999018, 0.6095313455502025, 0.27231539707702024, -0.5278974255076899, -0.2518811694939676, 0.2862627628689008, -0.43861001721193754}},
};
// code-verify on
// clang-format on

/**
 * @brief The deterministic test signal: a 5 Hz tone, a 120 Hz tone and a small repeating
 *        sawtooth, the same formula the reference generator uses.
 */
[[nodiscard]] double testInput(int n)
{
  const double t = static_cast<double>(n) / kRate;
  return std::sin(2.0 * std::numbers::pi * 5.0 * t)
       + 0.5 * std::sin(2.0 * std::numbers::pi * 120.0 * t)
       + 0.25 * (static_cast<double>((n * 37) % 17) / 17.0 - 0.5);
}

/**
 * @brief Parses a JSON object literal.
 */
[[nodiscard]] QJsonObject parseParams(const char* json)
{
  return QJsonDocument::fromJson(QByteArray(json)).object();
}

/**
 * @brief Builds a channel tuned to @p rate; a refused build fails the calling test through
 *        the returned optional.
 */
[[nodiscard]] std::optional<FilterChannel> tunedChannel(const char* id,
                                                        const char* params,
                                                        double rate)
{
  QString error;
  auto channel = makeFilterChannel(QString::fromLatin1(id), parseParams(params), error);
  if (channel)
    channel->setRate(rate);

  return channel;
}

/**
 * @brief True when @p actual matches @p expected to kTol, relative with an absolute floor.
 */
[[nodiscard]] bool closeTo(double actual, double expected)
{
  return std::abs(actual - expected) <= kTol * std::max(1.0, std::abs(expected));
}

/**
 * @brief Returns the gain in dB of a second-order 10 Hz low-pass at a 100 Hz tone sampled at
 *        @p rate, measured as RMS over the last second (a whole number of cycles).
 */
[[nodiscard]] double lowPassGainDb(double rate)
{
  auto channel = tunedChannel("low_pass", "{\"cutoff\":10,\"order\":2}", rate);
  if (!channel)
    return std::numeric_limits<double>::quiet_NaN();

  const int total = static_cast<int>(2.0 * rate);
  const int tail  = static_cast<int>(rate);
  double energy   = 0.0;
  for (int n = 0; n < total; ++n) {
    const double x = std::sin(2.0 * std::numbers::pi * 100.0 * static_cast<double>(n) / rate);
    const double y = channel->step(x);
    if (n >= total - tail)
      energy += y * y;
  }

  const double amplitude = std::sqrt(2.0 * energy / static_cast<double>(tail));
  return 20.0 * std::log10(amplitude);
}

}  // namespace

/**
 * @brief Unit tests of the built-in dataset filters.
 */
class TstDatasetFilters : public QObject {
  Q_OBJECT

private slots:
  void catalogIsComplete();
  void everyFilterHasAHelpPage();
  void referenceVectors_data();
  void referenceVectors();
  void cutoffIsInHertzAtAnyRate();
  void invalidParametersAreRefused();
  void cutoffAboveNyquistPassesThrough();
  void designsWithoutAStableSolutionAreRefused();
  void lateStampsDoNotRestartTheMeasurement();
  void rateEstimatorMeasuresAndRetunes();
  void frameLaneWaitsForTheRate();
  void frameAndStreamStepsAgree();
  void notFiniteInputsPassThrough();
  void resetRestoresTheInitialState();
};

/**
 * @brief The catalog holds the 17 filters of spec 0133 R2 in four families, with unique ids,
 *        and each builds and tunes with its own defaults.
 */
void TstDatasetFilters::catalogIsComplete()
{
  const auto& filters = datasetFilters();
  QCOMPARE(filters.size(), 17);

  QSet<QString> ids;
  std::array<int, 4> families{};
  for (const auto* descriptor : filters) {
    QVERIFY(descriptor != nullptr);
    const QString id = QString::fromLatin1(descriptor->id);
    QVERIFY2(!ids.contains(id), descriptor->id);
    ids.insert(id);
    ++families[static_cast<std::size_t>(descriptor->family)];

    QVERIFY2(!descriptor->params().isEmpty(), descriptor->id);
    QCOMPARE(datasetFilterById(id), descriptor);
    QCOMPARE(datasetFilterSchema(id).value(QStringLiteral("id")).toString(), id);

    QString error;
    auto channel = makeFilterChannel(id, datasetFilterDefaults(*descriptor), error);
    QVERIFY2(channel.has_value(), qPrintable(id + QStringLiteral(": ") + error));
    channel->setRate(kRate);
    QVERIFY2(!channel->failed(), descriptor->id);
    QVERIFY2(std::isfinite(channel->step(1.0)), descriptor->id);
  }

  QCOMPARE(families[0], 5);
  QCOMPARE(families[1], 5);
  QCOMPARE(families[2], 3);
  QCOMPARE(families[3], 4);
  QCOMPARE(datasetFilterCatalog().size(), 17);
  QVERIFY(datasetFilterById(QStringLiteral("no_such_filter")) == nullptr);
}

/**
 * @brief Every catalog entry has its help page in the resource tree (spec 0133 R5).
 */
void TstDatasetFilters::everyFilterHasAHelpPage()
{
  for (const auto* descriptor : datasetFilters()) {
    const QString path = QStringLiteral(SS_FILTER_DOCS_DIR "/")
                       + QString::fromLatin1(descriptor->id) + QStringLiteral(".md");
    QVERIFY2(QFile::exists(path), qPrintable(path));
  }
}

/**
 * @brief One row per reference run.
 */
void TstDatasetFilters::referenceVectors_data()
{
  QTest::addColumn<int>("row");

  int row = 0;
  for (const auto& reference : kReferences) {
    const QString tag =
      QString::fromLatin1(reference.id) + QLatin1Char(' ') + QString::fromLatin1(reference.params);
    QTest::newRow(qPrintable(tag)) << row;
    ++row;
  }
}

/**
 * @brief Each filter reproduces its independent reference at every probe point.
 */
void TstDatasetFilters::referenceVectors()
{
  QFETCH(int, row);

  const Reference& reference = kReferences[row];
  auto channel               = tunedChannel(reference.id, reference.params, kRate);
  QVERIFY(channel.has_value());
  QVERIFY(!channel->failed());

  std::vector<double> output(static_cast<std::size_t>(kSamples));
  for (int n = 0; n < kSamples; ++n)
    output[static_cast<std::size_t>(n)] = channel->step(testInput(n));

  for (int probe = 0; probe < kProbes; ++probe) {
    const int at          = kProbeIndex[static_cast<std::size_t>(probe)];
    const double actual   = output[static_cast<std::size_t>(at)];
    const double expected = reference.expected[static_cast<std::size_t>(probe)];
    QVERIFY2(closeTo(actual, expected),
             qPrintable(QStringLiteral("sample %1: got %2, expected %3")
                          .arg(at)
                          .arg(actual, 0, 'g', 17)
                          .arg(expected, 0, 'g', 17)));
  }
}

/**
 * @brief A 10 Hz low-pass attenuates a 100 Hz tone as its design predicts at 1 kHz and at
 *        48 kHz (spec 0133 R3). The two differ by the bilinear transform's frequency warping,
 *        0.58 dB at the lower rate, which the per-rate predictions account for.
 */
void TstDatasetFilters::cutoffIsInHertzAtAnyRate()
{
  const auto predicted = [](double rate) {
    const double ratio =
      std::tan(std::numbers::pi * 100.0 / rate) / std::tan(std::numbers::pi * 10.0 / rate);
    return -10.0 * std::log10(1.0 + ratio * ratio * ratio * ratio);
  };

  const double slow = lowPassGainDb(1000.0);
  const double fast = lowPassGainDb(48000.0);
  QVERIFY2(std::abs(slow - predicted(1000.0)) < 0.05, qPrintable(QString::number(slow)));
  QVERIFY2(std::abs(fast - predicted(48000.0)) < 0.05, qPrintable(QString::number(fast)));
  QVERIFY2(std::abs(slow - fast) < 1.0, qPrintable(QString::number(slow - fast)));
}

/**
 * @brief Each documented invalid combination is refused with a message (spec 0133 R4).
 */
void TstDatasetFilters::invalidParametersAreRefused()
{
  const std::array<std::pair<const char*, const char*>, 11> refused{
    {
     {"median", "{\"window\":4}"},
     {"median", "{\"window\":2001}"},
     {"savitzky_golay", "{\"window\":5,\"order\":5}"},
     {"spike_rejection", "{\"window\":7,\"threshold\":0}"},
     {"low_pass", "{\"cutoff\":-1,\"order\":2}"},
     {"low_pass", "{\"cutoff\":10,\"order\":9}"},
     {"band_pass", "{\"lowCutoff\":50,\"highCutoff\":50,\"order\":2}"},
     {"band_stop", "{\"lowCutoff\":80,\"highCutoff\":20,\"order\":2}"},
     {"moving_average", "{\"window\":9.5}"},
     {"low_pass", "{\"cutoff\":10,\"order\":2.5}"},
     {"no_such_filter", "{}"},
     }
  };

  for (const auto& [id, params] : refused) {
    QString error;
    const auto channel = makeFilterChannel(QString::fromLatin1(id), parseParams(params), error);
    QVERIFY2(!channel.has_value(), id);
    QVERIFY2(!error.isEmpty(), id);
  }
}

/**
 * @brief A cutoff at or above half the sample rate marks the channel failed and passes the
 *        input through unchanged (spec 0133 R15).
 */
void TstDatasetFilters::cutoffAboveNyquistPassesThrough()
{
  auto channel = tunedChannel("low_pass", "{\"cutoff\":600,\"order\":2}", kRate);
  QVERIFY(channel.has_value());
  QVERIFY(channel->failed());
  QCOMPARE(channel->step(3.25), 3.25);
  QCOMPARE(channel->step(-7.5), -7.5);

  channel->setRate(48000.0);
  QVERIFY(!channel->failed());
}

/**
 * @brief A notch whose stop band would reach half the rate and a cutoff too far below the
 *        rate for double precision both fail and pass the input through, rather than run
 *        with coefficients that diverge.
 */
void TstDatasetFilters::designsWithoutAStableSolutionAreRefused()
{
  auto wide = tunedChannel("notch", "{\"frequency\":60,\"quality\":0.1}", kRate);
  QVERIFY(wide.has_value());
  QVERIFY(wide->failed());
  QCOMPARE(wide->step(3.25), 3.25);

  auto narrow = tunedChannel("notch", "{\"frequency\":60,\"quality\":30}", kRate);
  QVERIFY(narrow.has_value());
  QVERIFY(!narrow->failed());
  double y = 0.0;
  for (int n = 0; n < 20000; ++n)
    y = narrow->step(1.0);

  QVERIFY(std::abs(y - 1.0) < 1e-6);

  auto slow = tunedChannel("low_pass", "{\"cutoff\":0.000001,\"order\":2}", kRate);
  QVERIFY(slow.has_value());
  QVERIFY(slow->failed());
  QCOMPARE(slow->step(-7.5), -7.5);
}

/**
 * @brief A stamp a few milliseconds behind the last one is delivery jitter: it counts as a
 *        sample and the window survives, so a rate is still measured.
 */
void TstDatasetFilters::lateStampsDoNotRestartTheMeasurement()
{
  RateEstimator estimator;
  qint64 stamp = 5000;
  for (int n = 0; n < 500; ++n) {
    const qint64 late = (n % 10 == 9) ? -5 : 0;
    (void)estimator.note(stamp + late);
    stamp += 2;
  }

  QVERIFY(estimator.rate() > 0.0);
  QVERIFY(std::abs(estimator.rate() - 500.0) < 0.02 * 500.0);

  (void)estimator.note(stamp - 60000);
  QVERIFY(std::abs(estimator.rate() - 500.0) < 0.02 * 500.0);
}

/**
 * @brief From millisecond stamps at 500 Hz with one millisecond of jitter the measured rate
 *        is within 2 % after one second, and a jump to 1 kHz is adopted within two seconds
 *        (spec 0133 R7).
 */
void TstDatasetFilters::rateEstimatorMeasuresAndRetunes()
{
  RateEstimator estimator;
  QCOMPARE(estimator.rate(), 0.0);

  qint64 stamp = 5000;
  for (int n = 0; n < 500; ++n) {
    const qint64 jitter = (n * 7) % 3 - 1;
    (void)estimator.note(stamp + jitter);
    stamp += 2;
  }

  QVERIFY2(std::abs(estimator.rate() - 500.0) < 10.0,
           qPrintable(QString::number(estimator.rate())));

  int retunes = 0;
  for (int n = 0; n < 2000; ++n) {
    if (estimator.note(stamp))
      ++retunes;

    stamp += 1;
  }

  QCOMPARE(retunes, 1);
  QVERIFY2(std::abs(estimator.rate() - 1000.0) < 20.0,
           qPrintable(QString::number(estimator.rate())));

  QVERIFY(!estimator.note(stamp - 500));
  estimator.reset();
  QCOMPARE(estimator.rate(), 0.0);
}

/**
 * @brief Before the first rate measurement a filter that needs the rate returns its input;
 *        one that does not need it filters from the first sample.
 */
void TstDatasetFilters::frameLaneWaitsForTheRate()
{
  auto low_pass = tunedChannel("low_pass", "{\"cutoff\":10,\"order\":2}", kRate);
  auto median   = tunedChannel("median", "{\"window\":3}", kRate);
  QVERIFY(low_pass.has_value() && median.has_value());
  low_pass->reset();
  median->reset();

  for (int n = 0; n < 100; ++n) {
    const double x = testInput(n);
    QCOMPARE(low_pass->step(x, 1000 + n), x);
  }

  QCOMPARE(low_pass->rate(), 0.0);
  QCOMPARE(median->step(1.0, 1000), 1.0);
  QCOMPARE(median->step(9.0, 1001), 5.0);
  QCOMPARE(median->step(2.0, 1002), 2.0);
}

/**
 * @brief Once the frame lane has measured the rate its output equals a stream-lane channel
 *        started at the same sample with the same rate (spec 0133 R6).
 */
void TstDatasetFilters::frameAndStreamStepsAgree()
{
  auto frame  = tunedChannel("low_pass", "{\"cutoff\":40,\"order\":5}", kRate);
  auto stream = tunedChannel("low_pass", "{\"cutoff\":40,\"order\":5}", kRate);
  QVERIFY(frame.has_value() && stream.has_value());
  frame->reset();

  int first = -1;
  for (int n = 0; n < 1200; ++n) {
    const double x = testInput(n);
    const double y = frame->step(x, 7000 + n);
    if (first < 0 && frame->rate() > 0.0) {
      first = n;
      QCOMPARE(frame->rate(), kRate);
    }

    if (first >= 0)
      QVERIFY2(closeTo(y, stream->step(x)), qPrintable(QString::number(n)));
  }

  QVERIFY(first > 0 && first <= 260);
}

/**
 * @brief A not-finite sample is returned as it came and leaves the following outputs exactly
 *        as they are without it (spec 0133 R8).
 */
void TstDatasetFilters::notFiniteInputsPassThrough()
{
  for (const auto* descriptor : datasetFilters()) {
    QString error;
    const auto params = datasetFilterDefaults(*descriptor);
    auto clean        = makeFilterChannel(QString::fromLatin1(descriptor->id), params, error);
    auto dirty        = makeFilterChannel(QString::fromLatin1(descriptor->id), params, error);
    QVERIFY(clean.has_value() && dirty.has_value());
    clean->setRate(kRate);
    dirty->setRate(kRate);

    for (int n = 0; n < 60; ++n) {
      if (n == 20)
        QVERIFY(std::isnan(dirty->step(std::numeric_limits<double>::quiet_NaN())));

      if (n == 40)
        QVERIFY(std::isinf(dirty->step(std::numeric_limits<double>::infinity())));

      const double x = testInput(n);
      QCOMPARE(dirty->step(x), clean->step(x));
    }
  }
}

/**
 * @brief After a reset and the same rate a filter repeats its first run exactly.
 */
void TstDatasetFilters::resetRestoresTheInitialState()
{
  for (const auto* descriptor : datasetFilters()) {
    QString error;
    auto channel = makeFilterChannel(
      QString::fromLatin1(descriptor->id), datasetFilterDefaults(*descriptor), error);
    QVERIFY(channel.has_value());
    channel->setRate(kRate);

    std::array<double, 80> first{};
    for (int n = 0; n < 80; ++n)
      first[static_cast<std::size_t>(n)] = channel->step(testInput(n));

    channel->reset();
    channel->setRate(kRate);
    for (int n = 0; n < 80; ++n)
      QCOMPARE(channel->step(testInput(n)), first[static_cast<std::size_t>(n)]);
  }
}

QTEST_APPLESS_MAIN(TstDatasetFilters)

#include "tst_dataset_filters.moc"
