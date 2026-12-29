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

#include <QtTest>

#include "UI/Alarms/SourceSilenceWatch.h"

using UI::Alarms::SourceSilenceWatch;
using Count = SourceSilenceWatch::Count;
using Limit = SourceSilenceWatch::Limit;

static constexpr int kSource      = 3;
static constexpr int kOther       = 7;
static constexpr qint64 kLimitMs  = 2000;
static constexpr qint64 kSecondMs = 1000;

/**
 * @brief The no-data rule (spec 0142 R2, R4 to R7): silent once the limit is exceeded, cleared by
 *        the next delivery, counted from link open, restarted by a counter reset, and inert while
 *        stopped or without a limit.
 */
class TstSourceSilenceWatch : public QObject {
  Q_OBJECT

private slots:
  void silentOnlyOnceTheLimitIsExceeded();
  void deliveryClearsSilence();
  void countsFromLinkOpenWhenNothingArrives();
  void zeroLimitIsNeverWatched();
  void counterResetRestartsTheCountAndRaisesNothing();
  void counterResetKeepsAnAlreadySilentSourceSilent();
  void stoppedWatchReportsNothing();
  void restartForgetsSilenceAndReseedsTheCount();
  void reconfigureKeepsTheCountOfAnUnchangedSource();
  void sourceMissingFromTheCountsHasDeliveredNothing();
  void sourcesAreIndependent();

private:
  [[nodiscard]] static SourceSilenceWatch watching(qint64 nowMs)
  {
    SourceSilenceWatch watch;
    watch.configure(limits(kLimitMs, 0), nowMs);
    watch.restart(nowMs);
    return watch;
  }

  [[nodiscard]] static std::vector<Limit> limits(qint64 sourceMs, qint64 otherMs)
  {
    std::vector<Limit> list;
    list.push_back(Limit{kSource, sourceMs});
    list.push_back(Limit{kOther, otherMs});
    return list;
  }

  [[nodiscard]] static std::vector<Count> both(quint64 source, quint64 other)
  {
    std::vector<Count> list;
    list.push_back(Count{kSource, source});
    list.push_back(Count{kOther, other});
    return list;
  }

  [[nodiscard]] static std::vector<Count> one(quint64 delivered)
  {
    return std::vector<Count>(1, Count{kSource, delivered});
  }
};

void TstSourceSilenceWatch::silentOnlyOnceTheLimitIsExceeded()
{
  auto watch = watching(0);
  QVERIFY(watch.sample(0, one(10)).empty());
  QVERIFY(watch.sample(kSecondMs, one(11)).empty());

  QVERIFY(watch.sample(2 * kSecondMs, one(11)).empty());
  QVERIFY(watch.sample(3 * kSecondMs, one(11)).empty());
  QVERIFY(!watch.silent(kSource));

  const auto changes = watch.sample(3 * kSecondMs + 1, one(11));
  QCOMPARE(changes.size(), size_t{1});
  QCOMPARE(changes.front().sourceId, kSource);
  QVERIFY(changes.front().silent);
  QVERIFY(watch.silent(kSource));

  QVERIFY(watch.sample(9 * kSecondMs, one(11)).empty());
}

void TstSourceSilenceWatch::deliveryClearsSilence()
{
  auto watch = watching(0);
  QVERIFY(watch.sample(0, one(10)).empty());
  QCOMPARE(watch.sample(3 * kSecondMs, one(10)).size(), size_t{1});

  const auto changes = watch.sample(4 * kSecondMs, one(12));
  QCOMPARE(changes.size(), size_t{1});
  QVERIFY(!changes.front().silent);
  QVERIFY(!watch.silent(kSource));

  QVERIFY(watch.sample(5 * kSecondMs, one(12)).empty());
  QVERIFY(watch.sample(6 * kSecondMs, one(12)).empty());
  QCOMPARE(watch.sample(6 * kSecondMs + 1, one(12)).size(), size_t{1});
}

void TstSourceSilenceWatch::countsFromLinkOpenWhenNothingArrives()
{
  auto watch = watching(500);
  QVERIFY(watch.sample(kSecondMs, one(0)).empty());
  QVERIFY(watch.sample(2 * kSecondMs, one(0)).empty());

  const auto changes = watch.sample(3 * kSecondMs, one(0));
  QCOMPARE(changes.size(), size_t{1});
  QVERIFY(changes.front().silent);
}

void TstSourceSilenceWatch::zeroLimitIsNeverWatched()
{
  SourceSilenceWatch watch;
  watch.configure(limits(0, -5), 0);
  watch.restart(0);

  QVERIFY(watch.empty());
  QVERIFY(!watch.watches(kSource));
  QVERIFY(watch.sample(3600 * kSecondMs, one(0)).empty());
}

void TstSourceSilenceWatch::counterResetRestartsTheCountAndRaisesNothing()
{
  auto watch = watching(0);
  QVERIFY(watch.sample(0, one(500)).empty());
  QVERIFY(watch.sample(1500, one(500)).empty());

  QVERIFY(watch.sample(1900, one(0)).empty());
  QVERIFY(watch.sample(3800, one(0)).empty());
  QVERIFY(!watch.silent(kSource));

  QCOMPARE(watch.sample(3901, one(0)).size(), size_t{1});
}

void TstSourceSilenceWatch::counterResetKeepsAnAlreadySilentSourceSilent()
{
  auto watch = watching(0);
  QVERIFY(watch.sample(0, one(500)).empty());
  QCOMPARE(watch.sample(3 * kSecondMs, one(500)).size(), size_t{1});

  QVERIFY(watch.sample(4 * kSecondMs, one(0)).empty());
  QVERIFY(watch.silent(kSource));

  const auto changes = watch.sample(5 * kSecondMs, one(1));
  QCOMPARE(changes.size(), size_t{1});
  QVERIFY(!changes.front().silent);
}

void TstSourceSilenceWatch::stoppedWatchReportsNothing()
{
  SourceSilenceWatch watch;
  watch.configure(limits(kLimitMs, 0), 0);
  QVERIFY(!watch.running());
  QVERIFY(watch.sample(60 * kSecondMs, one(0)).empty());

  watch.restart(60 * kSecondMs);
  QCOMPARE(watch.sample(63 * kSecondMs, one(0)).size(), size_t{1});

  watch.stop();
  QVERIFY(!watch.silent(kSource));
  QVERIFY(watch.sample(90 * kSecondMs, one(0)).empty());
}

void TstSourceSilenceWatch::restartForgetsSilenceAndReseedsTheCount()
{
  auto watch = watching(0);
  QVERIFY(watch.sample(0, one(900)).empty());
  QCOMPARE(watch.sample(3 * kSecondMs, one(900)).size(), size_t{1});

  watch.stop();
  watch.restart(10 * kSecondMs);
  QVERIFY(!watch.silent(kSource));

  QVERIFY(watch.sample(11 * kSecondMs, one(4)).empty());
  QVERIFY(watch.sample(12 * kSecondMs, one(4)).empty());
  QCOMPARE(watch.sample(12 * kSecondMs + 1, one(4)).size(), size_t{1});
}

void TstSourceSilenceWatch::reconfigureKeepsTheCountOfAnUnchangedSource()
{
  auto watch = watching(0);
  QVERIFY(watch.sample(0, one(10)).empty());
  QVERIFY(watch.sample(1500, one(10)).empty());

  watch.configure(limits(kLimitMs, kLimitMs), 1500);
  QVERIFY(watch.watches(kOther));

  const auto changes = watch.sample(2001, both(10, 1));
  QCOMPARE(changes.size(), size_t{1});
  QCOMPARE(changes.front().sourceId, kSource);

  watch.configure(limits(0, kLimitMs), 2001);
  QVERIFY(!watch.watches(kSource));
  QVERIFY(!watch.silent(kSource));
}

void TstSourceSilenceWatch::sourceMissingFromTheCountsHasDeliveredNothing()
{
  auto watch = watching(0);
  QVERIFY(watch.sample(0, {}).empty());
  QVERIFY(watch.sample(kLimitMs, {}).empty());
  QCOMPARE(watch.sample(kLimitMs + 1, {}).size(), size_t{1});

  const auto changes = watch.sample(kLimitMs + 2, one(1));
  QCOMPARE(changes.size(), size_t{1});
  QVERIFY(!changes.front().silent);
}

void TstSourceSilenceWatch::sourcesAreIndependent()
{
  SourceSilenceWatch watch;
  watch.configure(limits(kLimitMs, 5 * kSecondMs), 0);
  watch.restart(0);

  QVERIFY(watch.sample(0, both(1, 1)).empty());
  const auto first = watch.sample(3 * kSecondMs, both(1, 1));
  QCOMPARE(first.size(), size_t{1});
  QCOMPARE(first.front().sourceId, kSource);

  const auto second = watch.sample(6 * kSecondMs, both(2, 1));
  QCOMPARE(second.size(), size_t{2});
  QVERIFY(watch.silent(kOther));
  QVERIFY(!watch.silent(kSource));
}

QTEST_APPLESS_MAIN(TstSourceSilenceWatch)
#include "tst_source_silence_watch.moc"
