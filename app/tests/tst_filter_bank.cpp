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

#include <cmath>
#include <QJsonObject>
#include <QString>
#include <QTest>

#include "Core/DataModel/Frame.h"
#include "DataModel/Filters/FilterRegistry.h"
#include "DataModel/FrameBuilder/DatasetFilterBank.h"

/**
 * @file tst_filter_bank.cpp
 * @brief The frame lane's filter bank (spec 0133): slot stamping, the refusals it keeps for
 *        the Problem Center, per-sample filtering against a bare channel, the in-place value
 *        text, the reprocess rule, the start over after a text value and the reset on a
 *        connection edge.
 */

namespace {

using namespace DataModel;

/**
 * @brief Builds a numeric dataset with @p filter and one optional parameter.
 */
[[nodiscard]] Dataset makeDataset(int uniqueId,
                                  const QString& filter,
                                  const QString& key = QString(),
                                  double value       = 0.0)
{
  Dataset dataset;
  dataset.uniqueId  = uniqueId;
  dataset.filter    = filter;
  dataset.isNumeric = true;
  if (!key.isEmpty())
    dataset.filterParams.insert(key, value);

  return dataset;
}

/**
 * @brief Wraps @p datasets in a one-group frame.
 */
[[nodiscard]] Frame makeFrame(std::initializer_list<Dataset> datasets)
{
  Group group;
  for (const auto& dataset : datasets)
    group.datasets.push_back(dataset);

  Frame frame;
  frame.groups.push_back(group);
  return frame;
}

/**
 * @brief Gives @p dataset a parsed sample: the number and the text the device sent.
 */
void setSample(Dataset& dataset, double value, const QString& text)
{
  dataset.numericValue = value;
  dataset.value        = text;
  dataset.isNumeric    = true;
}

/**
 * @brief Gives @p dataset a text value, as a transform that returns a string leaves it.
 */
void setText(Dataset& dataset, const QString& text)
{
  dataset.numericValue = 0.0;
  dataset.value        = text;
  dataset.isNumeric    = false;
}

}  // namespace

/**
 * @brief Unit tests of DataModel::DatasetFilterBank.
 */
class TstFilterBank : public QObject {
  Q_OBJECT

private slots:
  void buildStampsSlotsAndKeepsRefusals();
  void filterMatchesABareChannel();
  void textValuesAreLeftAlone();
  void textStartsTheFilterOver();
  void textKeepsTheMeasuredRate();
  void reprocessTextStartsOnlyComputedOver();
  void copiesOfTheTemplateShareOneState();
  void reprocessHoldsChannelFedAndStepsComputed();
  void computedStepsOncePerReprocessStamp();
  void repeatStepsWithTheLastSample();
  void reprocessRepeatStepsComputedOncePerStamp();
  void aValueAtASteppedStampIsNotLost();
  void resetClearsStateAndKeepsSlots();
  void rateFailureIsAProblem();
};

/**
 * @brief Only a dataset whose filter builds gets a slot; a blank id is no filter, and an
 *        unknown id or invalid parameters are kept as problems naming the dataset.
 */
void TstFilterBank::buildStampsSlotsAndKeepsRefusals()
{
  Frame frame = makeFrame({makeDataset(1, QString()),
                           makeDataset(2, QStringLiteral("low_pass")),
                           makeDataset(3, QStringLiteral("   ")),
                           makeDataset(4, QStringLiteral("from_a_newer_version")),
                           makeDataset(5, QStringLiteral("median"), QStringLiteral("window"), 4),
                           makeDataset(6, QStringLiteral("median"), QStringLiteral("window"), 3)});

  DatasetFilterBank bank;
  QVERIFY(bank.empty());
  bank.build(frame);
  QVERIFY(!bank.empty());

  const auto& datasets = frame.groups.front().datasets;
  QCOMPARE(datasets[0].filterSlot, -1);
  QCOMPARE(datasets[1].filterSlot, 0);
  QCOMPARE(datasets[2].filterSlot, -1);
  QCOMPARE(datasets[3].filterSlot, -1);
  QCOMPARE(datasets[4].filterSlot, -1);
  QCOMPARE(datasets[5].filterSlot, 1);

  const auto problems = bank.problems();
  QCOMPARE(problems.size(), std::size_t(2));
  QCOMPARE(problems[0].uniqueId, 4);
  QCOMPARE(problems[1].uniqueId, 5);
  QVERIFY(!problems[0].message.isEmpty());
  QVERIFY(!problems[1].message.isEmpty());

  Frame plain = makeFrame({makeDataset(1, QString())});
  bank.build(plain);
  QVERIFY(bank.empty());
  QVERIFY(bank.problems().empty());
}

/**
 * @brief The bank's output equals a bare channel fed the same samples and stamps, the number
 *        and its text are written together, and a value the filter returns unchanged keeps
 *        the text the device sent.
 */
void TstFilterBank::filterMatchesABareChannel()
{
  Frame frame = makeFrame({makeDataset(7, QStringLiteral("median"), QStringLiteral("window"), 3)});
  DatasetFilterBank bank;
  bank.build(frame);
  auto& dataset = frame.groups.front().datasets.front();

  QString error;
  auto reference = makeFilterChannel(QStringLiteral("median"),
                                     QJsonObject{
                                       {QStringLiteral("window"), 3}
  },
                                     error);
  QVERIFY(reference.has_value());

  setSample(dataset, 1.0, QStringLiteral("1.00"));
  bank.filter(dataset, 1000);
  QCOMPARE(dataset.numericValue, reference->step(1.0, 1000));
  QCOMPARE(dataset.value, QStringLiteral("1.00"));

  setSample(dataset, 9.0, QStringLiteral("9.00"));
  bank.filter(dataset, 1001);
  QCOMPARE(dataset.numericValue, reference->step(9.0, 1001));
  QCOMPARE(dataset.numericValue, 5.0);
  QCOMPARE(dataset.value, QStringLiteral("5"));

  setSample(dataset, 2.5, QStringLiteral("2.5"));
  bank.filter(dataset, 1002);
  QCOMPARE(dataset.numericValue, reference->step(2.5, 1002));
  QCOMPARE(dataset.value, QStringLiteral("2.5"));
}

/**
 * @brief A text value is not filtered, and a dataset carrying a slot the bank does not hold
 *        (a copy that outlived a rebuild) is left as it is.
 */
void TstFilterBank::textValuesAreLeftAlone()
{
  Frame frame = makeFrame({makeDataset(7, QStringLiteral("median"), QStringLiteral("window"), 3)});
  DatasetFilterBank bank;
  bank.build(frame);
  auto& dataset = frame.groups.front().datasets.front();

  dataset.value        = QStringLiteral("OPEN");
  dataset.numericValue = 0.0;
  dataset.isNumeric    = false;
  bank.filter(dataset, 1000);
  QCOMPARE(dataset.value, QStringLiteral("OPEN"));
  QCOMPARE(dataset.numericValue, 0.0);

  Dataset stale = dataset;
  setSample(stale, 4.0, QStringLiteral("4"));
  stale.filterSlot = 12;
  bank.filter(stale, 1001);
  bank.refilter(stale, 1002);
  QCOMPARE(stale.numericValue, 4.0);
  QCOMPARE(stale.value, QStringLiteral("4"));
}

/**
 * @brief A text value starts the filter over (spec 0133 R8 as amended 2026-12-23): the number
 *        that follows is taken as a first sample and owes nothing to the ones from before the
 *        text. A reading that says "Disconnected" at 12 and returns at 4 shows 4, where the
 *        filter that kept its memory showed 8.
 */
void TstFilterBank::textStartsTheFilterOver()
{
  Frame frame =
    makeFrame({makeDataset(7, QStringLiteral("moving_average"), QStringLiteral("window"), 2)});
  DatasetFilterBank bank;
  bank.build(frame);
  auto& dataset = frame.groups.front().datasets.front();

  setSample(dataset, 12.0, QStringLiteral("12"));
  bank.filter(dataset, 1000);
  setSample(dataset, 12.0, QStringLiteral("12"));
  bank.filter(dataset, 1001);
  QCOMPARE(dataset.numericValue, 12.0);

  for (qint64 stamp = 1002; stamp < 1005; ++stamp) {
    setText(dataset, QStringLiteral("Disconnected"));
    bank.filter(dataset, stamp);
    QCOMPARE(dataset.value, QStringLiteral("Disconnected"));
    QCOMPARE(dataset.numericValue, 0.0);
  }

  setSample(dataset, 4.0, QStringLiteral("4"));
  bank.repeat(dataset, 1005);
  QCOMPARE(dataset.numericValue, 4.0);

  bank.filter(dataset, 1006);
  QCOMPARE(dataset.numericValue, 4.0);
  QCOMPARE(dataset.value, QStringLiteral("4"));

  setSample(dataset, 6.0, QStringLiteral("6"));
  bank.filter(dataset, 1007);
  QCOMPARE(dataset.numericValue, 5.0);
}

/**
 * @brief Starting over keeps the rate the filter is tuned to: the first number after the text
 *        is taken as it comes and the second is already filtered. A filter that lost its rate
 *        would pass every value through until it had measured the rate again.
 */
void TstFilterBank::textKeepsTheMeasuredRate()
{
  Frame frame =
    makeFrame({makeDataset(7, QStringLiteral("exponential"), QStringLiteral("timeConstant"), 0.1)});
  DatasetFilterBank bank;
  bank.build(frame);
  auto& dataset = frame.groups.front().datasets.front();

  qint64 stamp = 1000;
  for (int n = 0; n < 100; ++n, stamp += 10) {
    setSample(dataset, 10.0, QStringLiteral("10"));
    bank.filter(dataset, stamp);
  }

  setSample(dataset, 20.0, QStringLiteral("20"));
  bank.filter(dataset, stamp);
  QVERIFY(dataset.numericValue > 10.0 && dataset.numericValue < 20.0);

  setText(dataset, QStringLiteral("Disconnected"));
  bank.filter(dataset, stamp + 10);

  setSample(dataset, 50.0, QStringLiteral("50"));
  bank.filter(dataset, stamp + 20);
  QCOMPARE(dataset.numericValue, 50.0);

  setSample(dataset, 60.0, QStringLiteral("60"));
  bank.filter(dataset, stamp + 30);
  QVERIFY(dataset.numericValue > 50.0 && dataset.numericValue < 60.0);
  QCOMPARE(bank.failedCount(), 0);
}

/**
 * @brief In the reprocess pass a computed dataset that shows text starts its filter over, once
 *        for the two copies of a refresh; a channel-fed one does not, because the copy the pass
 *        holds can show a text its source has since replaced with numbers.
 */
void TstFilterBank::reprocessTextStartsOnlyComputedOver()
{
  Dataset computed  = makeDataset(8, QStringLiteral("moving_average"), QStringLiteral("window"), 2);
  computed.virtual_ = true;
  Frame frame       = makeFrame(
    {makeDataset(7, QStringLiteral("moving_average"), QStringLiteral("window"), 2), computed});
  DatasetFilterBank bank;
  bank.build(frame);
  Frame copy   = frame;
  auto& fed    = frame.groups.front().datasets[0];
  auto& made   = frame.groups.front().datasets[1];
  auto& second = copy.groups.front().datasets[1];

  setSample(made, 12.0, QStringLiteral("12"));
  bank.refilter(made, 1000);
  setSample(made, 12.0, QStringLiteral("12"));
  bank.refilter(made, 1001);
  QCOMPARE(made.numericValue, 12.0);

  for (Dataset* each : {&made, &second}) {
    setText(*each, QStringLiteral("No data"));
    bank.refilter(*each, 1002);
    QCOMPARE(each->value, QStringLiteral("No data"));
  }

  setSample(made, 4.0, QStringLiteral("4"));
  bank.refilter(made, 1003);
  QCOMPARE(made.numericValue, 4.0);
  setSample(second, 4.0, QStringLiteral("4"));
  bank.refilter(second, 1003);
  QCOMPARE(second.numericValue, 4.0);

  setSample(fed, 12.0, QStringLiteral("12"));
  bank.filter(fed, 1000);
  setSample(fed, 12.0, QStringLiteral("12"));
  bank.filter(fed, 1001);

  Dataset old = fed;
  setText(old, QStringLiteral("OPEN"));
  bank.refilter(old, 1002);

  setSample(fed, 4.0, QStringLiteral("4"));
  bank.filter(fed, 1003);
  QCOMPARE(fed.numericValue, 8.0);
}

/**
 * @brief A per-source or pooled copy of the template carries the slot, so whichever copy a
 *        lane writes steps the same filter.
 */
void TstFilterBank::copiesOfTheTemplateShareOneState()
{
  Frame frame = makeFrame({makeDataset(7, QStringLiteral("median"), QStringLiteral("window"), 3)});
  DatasetFilterBank bank;
  bank.build(frame);

  Frame copy   = frame;
  auto& first  = frame.groups.front().datasets.front();
  auto& second = copy.groups.front().datasets.front();
  QCOMPARE(second.filterSlot, first.filterSlot);

  setSample(first, 1.0, QStringLiteral("1"));
  bank.filter(first, 1000);
  setSample(second, 9.0, QStringLiteral("9"));
  bank.filter(second, 1001);
  QCOMPARE(second.numericValue, 5.0);
}

/**
 * @brief In the reprocess pass a channel-fed dataset gets the value its filter last produced
 *        and the filter is not stepped; a computed dataset's recomputed value is a sample.
 */
void TstFilterBank::reprocessHoldsChannelFedAndStepsComputed()
{
  Dataset computed  = makeDataset(8, QStringLiteral("median"), QStringLiteral("window"), 3);
  computed.virtual_ = true;
  Frame frame =
    makeFrame({makeDataset(7, QStringLiteral("median"), QStringLiteral("window"), 3), computed});
  DatasetFilterBank bank;
  bank.build(frame);
  auto& fed  = frame.groups.front().datasets[0];
  auto& made = frame.groups.front().datasets[1];

  setSample(fed, 100.0, QStringLiteral("100"));
  bank.refilter(fed, 900);
  QCOMPARE(fed.numericValue, 100.0);

  setSample(fed, 1.0, QStringLiteral("1"));
  bank.filter(fed, 1000);
  setSample(fed, 9.0, QStringLiteral("9"));
  bank.filter(fed, 1001);
  QCOMPARE(fed.numericValue, 5.0);

  setSample(fed, 100.0, QStringLiteral("100"));
  bank.refilter(fed, 1002);
  QCOMPARE(fed.numericValue, 5.0);
  QCOMPARE(fed.value, QStringLiteral("5"));

  setSample(fed, 2.0, QStringLiteral("2"));
  bank.filter(fed, 1003);
  QCOMPARE(fed.numericValue, 2.0);

  setSample(made, 1.0, QStringLiteral("1"));
  bank.refilter(made, 1000);
  setSample(made, 9.0, QStringLiteral("9"));
  bank.refilter(made, 1001);
  QCOMPARE(made.numericValue, 5.0);
}

/**
 * @brief One refresh reprocesses a source frame and the combined frame, two copies with one
 *        slot: the second copy at the same stamp takes the held value and does not step.
 */
void TstFilterBank::computedStepsOncePerReprocessStamp()
{
  Dataset computed  = makeDataset(8, QStringLiteral("moving_average"), QStringLiteral("window"), 2);
  computed.virtual_ = true;
  Frame frame       = makeFrame({computed});
  DatasetFilterBank bank;
  bank.build(frame);
  Frame copy = frame;
  auto& made = frame.groups.front().datasets.front();
  auto& twin = copy.groups.front().datasets.front();

  setSample(made, 2.0, QStringLiteral("2"));
  bank.refilter(made, 1000);
  QCOMPARE(made.numericValue, 2.0);

  setSample(made, 4.0, QStringLiteral("4"));
  bank.refilter(made, 1001);
  setSample(twin, 4.0, QStringLiteral("4"));
  bank.refilter(twin, 1001);
  QCOMPARE(made.numericValue, 3.0);
  QCOMPARE(twin.numericValue, 3.0);

  setSample(made, 4.0, QStringLiteral("4"));
  bank.refilter(made, 1002);
  QCOMPARE(made.numericValue, 4.0);
}

/**
 * @brief A frame on which a change-driven transform was skipped repeats the last sample, so
 *        a filter that works over samples keeps moving toward the value that still stands.
 */
void TstFilterBank::repeatStepsWithTheLastSample()
{
  Frame frame =
    makeFrame({makeDataset(7, QStringLiteral("moving_average"), QStringLiteral("window"), 2)});
  DatasetFilterBank bank;
  bank.build(frame);
  auto& dataset = frame.groups.front().datasets.front();

  bank.repeat(dataset, 999);
  QCOMPARE(dataset.numericValue, 0.0);

  setSample(dataset, 2.0, QStringLiteral("2"));
  bank.filter(dataset, 1000);
  setSample(dataset, 4.0, QStringLiteral("4"));
  bank.filter(dataset, 1001);
  QCOMPARE(dataset.numericValue, 3.0);

  bank.repeat(dataset, 1002);
  QCOMPARE(dataset.numericValue, 4.0);
  QCOMPARE(dataset.value, QStringLiteral("4"));
}

/**
 * @brief A computed dataset skipped by a reprocess pass keeps moving toward its last sample,
 *        once per stamp whichever copy asks; a channel-fed one is not stepped there.
 */
void TstFilterBank::reprocessRepeatStepsComputedOncePerStamp()
{
  Dataset computed  = makeDataset(8, QStringLiteral("moving_average"), QStringLiteral("window"), 4);
  computed.virtual_ = true;
  Frame frame       = makeFrame(
    {computed, makeDataset(7, QStringLiteral("moving_average"), QStringLiteral("window"), 4)});
  DatasetFilterBank bank;
  bank.build(frame);
  Frame copy = frame;
  auto& made = frame.groups.front().datasets[0];
  auto& twin = copy.groups.front().datasets[0];
  auto& fed  = frame.groups.front().datasets[1];

  bank.repeatReprocessed(made, 999);
  QCOMPARE(made.numericValue, 0.0);

  setSample(made, 12.0, QStringLiteral("12"));
  bank.refilter(made, 1000);
  setSample(made, 0.0, QStringLiteral("0"));
  bank.refilter(made, 1001);
  QCOMPARE(made.numericValue, 6.0);
  QCOMPARE(made.value, QStringLiteral("6"));

  bank.repeatReprocessed(made, 1002);
  bank.repeatReprocessed(twin, 1002);
  QCOMPARE(made.numericValue, 4.0);
  QCOMPARE(twin.numericValue, 4.0);

  for (int stamp = 1003; stamp < 1010; ++stamp)
    bank.repeatReprocessed(made, stamp);

  QCOMPARE(made.numericValue, 0.0);
  QCOMPARE(made.value, QStringLiteral("0"));

  setSample(fed, 12.0, QStringLiteral("12"));
  bank.filter(fed, 1000);
  setSample(fed, 0.0, QStringLiteral("0"));
  bank.filter(fed, 1001);
  bank.repeatReprocessed(fed, 1002);
  QCOMPARE(fed.numericValue, 6.0);
}

/**
 * @brief A value recomputed at a stamp that was already stepped is the sample the next repeat
 *        takes, so two refreshes within one millisecond cannot lose the newer value.
 */
void TstFilterBank::aValueAtASteppedStampIsNotLost()
{
  Dataset computed  = makeDataset(8, QStringLiteral("moving_average"), QStringLiteral("window"), 2);
  computed.virtual_ = true;
  Frame frame       = makeFrame({computed});
  DatasetFilterBank bank;
  bank.build(frame);
  auto& made = frame.groups.front().datasets.front();

  setSample(made, 2.0, QStringLiteral("2"));
  bank.refilter(made, 1000);
  setSample(made, 8.0, QStringLiteral("8"));
  bank.refilter(made, 1000);
  QCOMPARE(made.numericValue, 2.0);

  bank.repeatReprocessed(made, 1001);
  QCOMPARE(made.numericValue, 5.0);
  bank.repeatReprocessed(made, 1002);
  QCOMPARE(made.numericValue, 8.0);
}

/**
 * @brief A reset returns every filter to its first sample and forgets the held values, and
 *        the datasets keep their slots.
 */
void TstFilterBank::resetClearsStateAndKeepsSlots()
{
  Frame frame = makeFrame({makeDataset(7, QStringLiteral("median"), QStringLiteral("window"), 3)});
  DatasetFilterBank bank;
  bank.build(frame);
  auto& dataset = frame.groups.front().datasets.front();

  setSample(dataset, 1.0, QStringLiteral("1"));
  bank.filter(dataset, 1000);
  setSample(dataset, 9.0, QStringLiteral("9"));
  bank.filter(dataset, 1001);
  QCOMPARE(dataset.numericValue, 5.0);

  bank.reset();
  QCOMPARE(dataset.filterSlot, 0);

  setSample(dataset, 100.0, QStringLiteral("100"));
  bank.refilter(dataset, 1002);
  QCOMPARE(dataset.numericValue, 100.0);

  setSample(dataset, 9.0, QStringLiteral("9"));
  bank.filter(dataset, 1003);
  QCOMPARE(dataset.numericValue, 9.0);
}

/**
 * @brief A cutoff above half the rate the source turns out to have leaves the value
 *        unfiltered and lists the dataset as a problem (spec 0133 R15).
 */
void TstFilterBank::rateFailureIsAProblem()
{
  Frame frame =
    makeFrame({makeDataset(9, QStringLiteral("low_pass"), QStringLiteral("cutoff"), 400)});
  DatasetFilterBank bank;
  bank.build(frame);
  QVERIFY(bank.problems().empty());
  QCOMPARE(bank.failedCount(), 0);
  auto& dataset = frame.groups.front().datasets.front();

  for (int n = 0; n < 600; ++n) {
    const double x = std::sin(0.37 * n);
    setSample(dataset, x, QStringLiteral("x"));
    bank.filter(dataset, 5000 + 2 * n);
    QCOMPARE(dataset.numericValue, x);
  }

  QCOMPARE(bank.failedCount(), 1);
  const auto problems = bank.problems();
  QCOMPARE(problems.size(), std::size_t(1));
  QCOMPARE(problems[0].uniqueId, 9);
  QVERIFY(!problems[0].message.isEmpty());
}

QTEST_APPLESS_MAIN(TstFilterBank)

#include "tst_filter_bank.moc"
