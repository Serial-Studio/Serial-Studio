/*
 * Serial Studio - https://serial-studio.com/
 *
 * Copyright (C) 2020-2026 Alex Spataru <https://aspatru.com>
 *
 * SPDX-License-Identifier: LicenseRef-SerialStudio-Commercial
 */

#include <limits>
#include <QTest>

#include "UI/Joysticks/JoystickRumble.h"

//--------------------------------------------------------------------------------------------------
// Test class
//--------------------------------------------------------------------------------------------------

/**
 * @brief The limits on a commanded rumble (spec 0149 AC12, AC13), with a clock the test moves
 *        by hand: no joystick library, no licence and no singleton.
 */
class JoystickRumbleTests : public QObject {
  Q_OBJECT

private slots:
  void strengthIsHeldBetweenZeroAndOne();
  void durationIsCutToTheLongestRumble();
  void firstRequestGoesOutAtOnce();
  void requestInsideTheIntervalIsDropped();
  void intervalIsCountedPerJoystick();
  void droppedRequestDoesNotExtendTheWait();
  void stopIsNeverHeldBack();
  void slotOutsideTheRangeIsRefused();
  void playingEndsWithTheDurationOrAStop();
};

//--------------------------------------------------------------------------------------------------
// Tests
//--------------------------------------------------------------------------------------------------

/**
 * @brief R16: a strength outside 0 to 1 is brought inside, and one that is not a number is 0.
 */
void JoystickRumbleTests::strengthIsHeldBetweenZeroAndOne()
{
  QCOMPARE(UI::JoystickRumbleLimiter::strength(-0.5), 0.0);
  QCOMPARE(UI::JoystickRumbleLimiter::strength(0.4), 0.4);
  QCOMPARE(UI::JoystickRumbleLimiter::strength(7.0), 1.0);
  QCOMPARE(UI::JoystickRumbleLimiter::strength(std::numeric_limits<double>::quiet_NaN()), 0.0);
  QCOMPARE(UI::JoystickRumbleLimiter::strength(std::numeric_limits<double>::infinity()), 0.0);
}

/**
 * @brief R16: no request starts a rumble longer than two seconds.
 */
void JoystickRumbleTests::durationIsCutToTheLongestRumble()
{
  QCOMPARE(UI::JoystickRumbleLimiter::duration(300), 300);
  QCOMPARE(UI::JoystickRumbleLimiter::duration(2000), 2000);
  QCOMPARE(UI::JoystickRumbleLimiter::duration(60000), UI::kRumbleMaxMs);
  QCOMPARE(UI::JoystickRumbleLimiter::duration(-5), 0);
}

/**
 * @brief AC13: the first request for a joystick is let through, even at time zero.
 */
void JoystickRumbleTests::firstRequestGoesOutAtOnce()
{
  UI::JoystickRumbleLimiter limiter;
  QVERIFY(limiter.admit(0, 0, 100));
}

/**
 * @brief AC12: a request sooner than 50 ms after the last one sent is dropped; at 50 ms it goes.
 */
void JoystickRumbleTests::requestInsideTheIntervalIsDropped()
{
  UI::JoystickRumbleLimiter limiter;
  QVERIFY(limiter.admit(0, 1000, 100));
  QVERIFY(!limiter.admit(0, 1001, 100));
  QVERIFY(!limiter.admit(0, 1049, 100));
  QVERIFY(limiter.admit(0, 1050, 100));
}

/**
 * @brief AC12: one joystick's rumble does not hold back another's.
 */
void JoystickRumbleTests::intervalIsCountedPerJoystick()
{
  UI::JoystickRumbleLimiter limiter;
  QVERIFY(limiter.admit(0, 1000, 100));
  QVERIFY(limiter.admit(1, 1000, 100));
  QVERIFY(!limiter.admit(1, 1010, 100));
  QVERIFY(limiter.admit(15, 1010, 100));
}

/**
 * @brief AC12: the interval runs from the last request sent, so a script that asks on every
 *        frame still gets one through every 50 ms.
 */
void JoystickRumbleTests::droppedRequestDoesNotExtendTheWait()
{
  UI::JoystickRumbleLimiter limiter;
  QVERIFY(limiter.admit(0, 1000, 100));
  QVERIFY(!limiter.admit(0, 1030, 100));
  QVERIFY(!limiter.admit(0, 1045, 100));
  QVERIFY(limiter.admit(0, 1050, 100));
}

/**
 * @brief R16: a request that stops a rumble goes out inside the interval, ends what was playing
 *        and does not delay the next rumble.
 */
void JoystickRumbleTests::stopIsNeverHeldBack()
{
  UI::JoystickRumbleLimiter limiter;
  QVERIFY(limiter.admit(0, 1000, 2000));
  QVERIFY(limiter.admit(0, 1010, 1, true));
  QVERIFY(!limiter.playing(0, 1011));
  QVERIFY(!limiter.admit(0, 1020, 100));
  QVERIFY(limiter.admit(0, 1050, 100));
}

/**
 * @brief A joystick number no binding can name is never admitted.
 */
void JoystickRumbleTests::slotOutsideTheRangeIsRefused()
{
  UI::JoystickRumbleLimiter limiter;
  QVERIFY(!limiter.admit(-1, 1000, 100));
  QVERIFY(!limiter.admit(16, 1000, 100));
  QVERIFY(!limiter.playing(-1, 1000));
  QVERIFY(!limiter.playing(16, 1000));
}

/**
 * @brief R17: the limiter knows which joysticks still have a commanded rumble playing, which
 *        is what gets stopped when Joystick Control turns off.
 */
void JoystickRumbleTests::playingEndsWithTheDurationOrAStop()
{
  UI::JoystickRumbleLimiter limiter;
  QVERIFY(limiter.admit(2, 1000, 500));
  QVERIFY(limiter.playing(2, 1499));
  QVERIFY(!limiter.playing(2, 1500));
  QVERIFY(!limiter.playing(3, 1200));

  QVERIFY(limiter.admit(2, 2000, 500));
  limiter.stopped();
  QVERIFY(!limiter.playing(2, 2100));
}

QTEST_APPLESS_MAIN(JoystickRumbleTests)

#include "tst_joystick_rumble.moc"
