/*
 * Serial Studio
 * https://serial-studio.com/
 *
 * Copyright (C) 2020–2025 Alex Spataru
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
#include <limits>
#include <QJsonObject>
#include <QTest>

#include "Core/DataModel/Frame.h"
#include "Core/DataModel/JoystickBinding.h"

//--------------------------------------------------------------------------------------------------
// Fixtures
//--------------------------------------------------------------------------------------------------

using namespace DataModel;

/**
 * @brief A stick axis bound in position mode with a 10 % dead zone.
 */
static JoystickBinding stick()
{
  JoystickBinding b;
  b.input    = JoystickInput::Axis;
  b.deadzone = 0.1;
  return b;
}

/**
 * @brief A trigger axis: rests at one end, no dead zone unless a test sets one.
 */
static JoystickBinding trigger()
{
  JoystickBinding b;
  b.input    = JoystickInput::Axis;
  b.rest     = JoystickAxisRest::End;
  b.deadzone = 0.0;
  return b;
}

/**
 * @brief A button binding on button 0.
 */
static JoystickBinding button(const bool hold = false)
{
  JoystickBinding b;
  b.input = JoystickInput::Button;
  b.hold  = hold;
  return b;
}

/**
 * @brief An output control of the given type; a button can be latching or an emergency stop.
 */
static OutputWidget control(const OutputWidgetType type,
                            const bool checkable          = false,
                            const OutputWidgetStyle style = OutputWidgetStyle::Standard)
{
  OutputWidget w;
  w.type      = type;
  w.checkable = checkable;
  w.style     = style;
  return w;
}

/**
 * @brief The shaping rules of spec 0140 (AC2) and the binding's JSON (AC3): pure functions, so
 *        the test needs no joystick, no control and no licence.
 */
class JoystickBindingTests : public QObject {
  Q_OBJECT

private slots:
  void deadZoneReadsAsRestAndRescales();
  void invertFlipsACentreAxis();
  void aFaultyReadingReadsAsRest();
  void positionMapsTheStickOntoTheRange();
  void positionMapsATriggerFromMin();
  void positionStaysInsideInvertedBounds();
  void rateMovesAndHolds();
  void rateClampsAndIgnoresABadClock();
  void hatDirectionsOwnTheirDiagonals();
  void momentaryButtonClicksOnPress();
  void latchFlipsOnPress();
  void holdFollowsTheButton();
  void anEmergencyStopIsOnlyEngaged();
  void axisBindingsDoNotActOnButtons();
  void restOnLossIsForPositionAndHold();
  void bindingFitsItsControlType();
  void jsonRoundTripsEachKind();
  void jsonWritesOnlyWhatTheKindUses();
  void unknownOrEmptyJsonIsUnbound();
  void normalizeClampsEveryField();
};

//--------------------------------------------------------------------------------------------------
// Axis shaping
//--------------------------------------------------------------------------------------------------

/**
 * @brief Inside the dead zone the axis is exactly 0; outside, the remaining travel still reaches
 *        full scale.
 */
void JoystickBindingTests::deadZoneReadsAsRestAndRescales()
{
  const auto b = stick();

  QCOMPARE(joystickShapedAxis(b, 0.0), 0.0);
  QCOMPARE(joystickShapedAxis(b, 0.1), 0.0);
  QCOMPARE(joystickShapedAxis(b, -0.09), 0.0);
  QCOMPARE(joystickShapedAxis(b, 1.0), 1.0);
  QCOMPARE(joystickShapedAxis(b, -1.0), -1.0);
  QCOMPARE(joystickShapedAxis(b, 0.55), 0.5);
  QCOMPARE(joystickShapedAxis(b, -0.55), -0.5);
  QCOMPARE(joystickShapedAxis(b, 3.0), 1.0);
}

/**
 * @brief Invert mirrors a stick around its centre.
 */
void JoystickBindingTests::invertFlipsACentreAxis()
{
  auto b   = stick();
  b.invert = true;

  QCOMPARE(joystickShapedAxis(b, 1.0), -1.0);
  QCOMPARE(joystickShapedAxis(b, -0.55), 0.5);
  QCOMPARE(joystickShapedAxis(b, 0.05), 0.0);
}

/**
 * @brief A reading that is not a number is rest, never a command.
 */
void JoystickBindingTests::aFaultyReadingReadsAsRest()
{
  const auto b   = stick();
  const auto nan = std::numeric_limits<double>::quiet_NaN();
  const auto inf = std::numeric_limits<double>::infinity();

  QCOMPARE(joystickShapedAxis(b, nan), 0.0);
  QCOMPARE(joystickShapedAxis(b, inf), 0.0);
  QCOMPARE(joystickPositionValue(b, nan, -100, 100), 0.0);
  QCOMPARE(joystickRateValue(b, nan, 25, 0, 100, 0.02), 25.0);
}

//--------------------------------------------------------------------------------------------------
// Position mode
//--------------------------------------------------------------------------------------------------

/**
 * @brief A stick's centre lands on the middle of the range and its ends on Min and Max.
 */
void JoystickBindingTests::positionMapsTheStickOntoTheRange()
{
  const auto b = stick();

  QCOMPARE(joystickPositionValue(b, 0.0, -100, 100), 0.0);
  QCOMPARE(joystickPositionValue(b, 1.0, -100, 100), 100.0);
  QCOMPARE(joystickPositionValue(b, -1.0, -100, 100), -100.0);
  QCOMPARE(joystickPositionValue(b, 0.55, -100, 100), 50.0);
  QCOMPARE(joystickPositionValue(b, 0.0, 0, 180), 90.0);
  QCOMPARE(joystickPositionValue(b, -1.0, 0, 180), 0.0);
}

/**
 * @brief A trigger rests on Min and reaches Max fully pressed; inverted, the other way round.
 *        A reading below zero is rest, which is what a raw trigger axis needs.
 */
void JoystickBindingTests::positionMapsATriggerFromMin()
{
  auto b = trigger();

  QCOMPARE(joystickPositionValue(b, 0.0, 0, 255), 0.0);
  QCOMPARE(joystickPositionValue(b, 1.0, 0, 255), 255.0);
  QCOMPARE(joystickPositionValue(b, 0.5, 0, 100), 50.0);
  QCOMPARE(joystickPositionValue(b, -1.0, 0, 255), 0.0);

  b.invert = true;
  QCOMPARE(joystickPositionValue(b, 0.0, 0, 255), 255.0);
  QCOMPARE(joystickPositionValue(b, 1.0, 0, 255), 0.0);

  b.invert   = false;
  b.deadzone = 0.2;
  QCOMPARE(joystickPositionValue(b, 0.2, 0, 100), 0.0);
  QCOMPARE(joystickPositionValue(b, 0.6, 0, 100), 50.0);
}

/**
 * @brief Bounds stored in the wrong order still produce a value between them.
 */
void JoystickBindingTests::positionStaysInsideInvertedBounds()
{
  const auto b = stick();

  QCOMPARE(joystickPositionValue(b, 1.0, 100, -100), 100.0);
  QCOMPARE(joystickPositionValue(b, -1.0, 100, -100), -100.0);
  QCOMPARE(joystickPositionValue(b, 0.0, 5, 5), 5.0);
}

//--------------------------------------------------------------------------------------------------
// Rate mode
//--------------------------------------------------------------------------------------------------

/**
 * @brief Full stick moves the value at `speed` units per second, and a released stick holds it:
 *        the step inside the dead zone is exactly zero, so drift cannot creep.
 */
void JoystickBindingTests::rateMovesAndHolds()
{
  auto b  = stick();
  b.mode  = JoystickAxisMode::Rate;
  b.speed = 50;

  QCOMPARE(joystickRateValue(b, 1.0, 10, 0, 100, 0.1), 15.0);
  QCOMPARE(joystickRateValue(b, -1.0, 10, 0, 100, 0.1), 5.0);
  QCOMPARE(joystickRateValue(b, 0.55, 10, 0, 100, 0.1), 12.5);
  QCOMPARE(joystickRateValue(b, 0.0, 42, 0, 100, 0.1), 42.0);
  QCOMPARE(joystickRateValue(b, 0.08, 42, 0, 100, 10.0), 42.0);

  auto t  = trigger();
  t.mode  = JoystickAxisMode::Rate;
  t.speed = 50;
  QCOMPARE(joystickRateValue(t, 1.0, 10, 0, 100, 0.1), 15.0);

  t.invert = true;
  QCOMPARE(joystickRateValue(t, 1.0, 10, 0, 100, 0.1), 5.0);
}

/**
 * @brief The value never leaves Min to Max, and a clock that runs backwards or is not a number
 *        moves nothing.
 */
void JoystickBindingTests::rateClampsAndIgnoresABadClock()
{
  auto b  = stick();
  b.mode  = JoystickAxisMode::Rate;
  b.speed = 1000;

  QCOMPARE(joystickRateValue(b, 1.0, 90, 0, 100, 1.0), 100.0);
  QCOMPARE(joystickRateValue(b, -1.0, 10, 0, 100, 1.0), 0.0);
  QCOMPARE(joystickRateValue(b, 1.0, 500, 0, 100, 0.0), 100.0);
  QCOMPARE(joystickRateValue(b, 1.0, 50, 0, 100, -1.0), 50.0);
  QCOMPARE(joystickRateValue(b, 1.0, 50, 0, 100, std::numeric_limits<double>::quiet_NaN()), 50.0);
}

//--------------------------------------------------------------------------------------------------
// Buttons and hats
//--------------------------------------------------------------------------------------------------

/**
 * @brief Each hat direction is pressed by its own angle and the two diagonals beside it.
 */
void JoystickBindingTests::hatDirectionsOwnTheirDiagonals()
{
  QVERIFY(joystickHatPressed(JoystickHatDirection::Up, 0));
  QVERIFY(joystickHatPressed(JoystickHatDirection::Up, 45));
  QVERIFY(joystickHatPressed(JoystickHatDirection::Up, 315));
  QVERIFY(!joystickHatPressed(JoystickHatDirection::Up, 90));
  QVERIFY(!joystickHatPressed(JoystickHatDirection::Up, 180));
  QVERIFY(!joystickHatPressed(JoystickHatDirection::Up, -1));

  QVERIFY(joystickHatPressed(JoystickHatDirection::Right, 90));
  QVERIFY(joystickHatPressed(JoystickHatDirection::Right, 45));
  QVERIFY(joystickHatPressed(JoystickHatDirection::Right, 135));
  QVERIFY(!joystickHatPressed(JoystickHatDirection::Right, 0));

  QVERIFY(joystickHatPressed(JoystickHatDirection::Down, 180));
  QVERIFY(joystickHatPressed(JoystickHatDirection::Down, 225));
  QVERIFY(!joystickHatPressed(JoystickHatDirection::Down, 270));

  QVERIFY(joystickHatPressed(JoystickHatDirection::Left, 270));
  QVERIFY(joystickHatPressed(JoystickHatDirection::Left, 315));
  QVERIFY(joystickHatPressed(JoystickHatDirection::Left, 225));
  QVERIFY(!joystickHatPressed(JoystickHatDirection::Left, -1));
}

/**
 * @brief A momentary button pulses on press and ignores the release, Hold or not.
 */
void JoystickBindingTests::momentaryButtonClicksOnPress()
{
  const auto w = control(OutputWidgetType::Button);

  QCOMPARE(joystickButtonAction(button(), w, true, false), JoystickButtonAction::Click);
  QCOMPARE(joystickButtonAction(button(), w, false, false), JoystickButtonAction::None);
  QCOMPARE(joystickButtonAction(button(true), w, true, false), JoystickButtonAction::Click);
  QCOMPARE(joystickButtonAction(button(true), w, false, false), JoystickButtonAction::None);
}

/**
 * @brief A latching button and a toggle flip on each press and ignore the release.
 */
void JoystickBindingTests::latchFlipsOnPress()
{
  const auto latch  = control(OutputWidgetType::Button, true);
  const auto toggle = control(OutputWidgetType::Toggle);

  QCOMPARE(joystickButtonAction(button(), latch, true, false), JoystickButtonAction::SetOn);
  QCOMPARE(joystickButtonAction(button(), latch, true, true), JoystickButtonAction::SetOff);
  QCOMPARE(joystickButtonAction(button(), latch, false, true), JoystickButtonAction::None);
  QCOMPARE(joystickButtonAction(button(), toggle, true, false), JoystickButtonAction::SetOn);
  QCOMPARE(joystickButtonAction(button(), toggle, true, true), JoystickButtonAction::SetOff);
  QCOMPARE(joystickButtonAction(button(), toggle, false, false), JoystickButtonAction::None);
}

/**
 * @brief With Hold, the control is on exactly while the button is down.
 */
void JoystickBindingTests::holdFollowsTheButton()
{
  const auto toggle = control(OutputWidgetType::Toggle);

  QCOMPARE(joystickButtonAction(button(true), toggle, true, false), JoystickButtonAction::SetOn);
  QCOMPARE(joystickButtonAction(button(true), toggle, false, true), JoystickButtonAction::SetOff);
  QCOMPARE(joystickButtonAction(button(true), toggle, true, true), JoystickButtonAction::SetOn);
}

/**
 * @brief No edge of a joystick button releases an emergency stop, with or without Hold.
 */
void JoystickBindingTests::anEmergencyStopIsOnlyEngaged()
{
  const auto stop = control(OutputWidgetType::Button, true, OutputWidgetStyle::EmergencyStop);

  QCOMPARE(joystickButtonAction(button(), stop, true, false), JoystickButtonAction::SetOn);
  QCOMPARE(joystickButtonAction(button(), stop, true, true), JoystickButtonAction::None);
  QCOMPARE(joystickButtonAction(button(), stop, false, true), JoystickButtonAction::None);
  QCOMPARE(joystickButtonAction(button(true), stop, false, true), JoystickButtonAction::None);
  QCOMPARE(joystickButtonAction(button(true), stop, true, true), JoystickButtonAction::None);
}

/**
 * @brief An axis binding, an unbound one, and a button bound to a slider do nothing here.
 */
void JoystickBindingTests::axisBindingsDoNotActOnButtons()
{
  const auto toggle = control(OutputWidgetType::Toggle);
  const auto slider = control(OutputWidgetType::Slider);

  QCOMPARE(joystickButtonAction(stick(), toggle, true, false), JoystickButtonAction::None);
  QCOMPARE(joystickButtonAction(JoystickBinding(), toggle, true, false),
           JoystickButtonAction::None);
  QCOMPARE(joystickButtonAction(button(), slider, true, false), JoystickButtonAction::None);
}

/**
 * @brief Only a value that is the stick's position, or a held button, goes back to rest when
 *        the joystick is lost.
 */
void JoystickBindingTests::restOnLossIsForPositionAndHold()
{
  auto rate = stick();
  rate.mode = JoystickAxisMode::Rate;

  QVERIFY(joystickRestsOnLoss(stick()));
  QVERIFY(!joystickRestsOnLoss(rate));
  QVERIFY(joystickRestsOnLoss(button(true)));
  QVERIFY(!joystickRestsOnLoss(button()));
  QVERIFY(!joystickRestsOnLoss(JoystickBinding()));
}

/**
 * @brief An axis drives a slider or knob, a button or hat a button or toggle, nothing a text
 *        field; an unbound binding fits anything.
 */
void JoystickBindingTests::bindingFitsItsControlType()
{
  auto hat  = button();
  hat.input = JoystickInput::Hat;

  QVERIFY(joystickBindingFits(stick(), OutputWidgetType::Slider));
  QVERIFY(joystickBindingFits(stick(), OutputWidgetType::Knob));
  QVERIFY(!joystickBindingFits(stick(), OutputWidgetType::Button));
  QVERIFY(!joystickBindingFits(stick(), OutputWidgetType::TextField));
  QVERIFY(joystickBindingFits(button(), OutputWidgetType::Button));
  QVERIFY(joystickBindingFits(hat, OutputWidgetType::Toggle));
  QVERIFY(!joystickBindingFits(button(), OutputWidgetType::Slider));
  QVERIFY(!joystickBindingFits(hat, OutputWidgetType::TextField));
  QVERIFY(joystickBindingFits(JoystickBinding(), OutputWidgetType::TextField));
}

//--------------------------------------------------------------------------------------------------
// JSON
//--------------------------------------------------------------------------------------------------

/**
 * @brief Each kind of binding reads back as it was written.
 */
void JoystickBindingTests::jsonRoundTripsEachKind()
{
  auto axis     = stick();
  axis.slot     = 1;
  axis.index    = 3;
  axis.mode     = JoystickAxisMode::Rate;
  axis.rest     = JoystickAxisRest::End;
  axis.invert   = true;
  axis.deadzone = 0.25;
  axis.speed    = 90;

  JoystickBinding back;
  QVERIFY(read(back, serialize(axis)));
  QCOMPARE(back.input, JoystickInput::Axis);
  QCOMPARE(back.slot, 1);
  QCOMPARE(back.index, 3);
  QCOMPARE(back.mode, JoystickAxisMode::Rate);
  QCOMPARE(back.rest, JoystickAxisRest::End);
  QCOMPARE(back.invert, true);
  QCOMPARE(back.deadzone, 0.25);
  QCOMPARE(back.speed, 90.0);

  auto hat      = button(true);
  hat.input     = JoystickInput::Hat;
  hat.index     = 2;
  hat.direction = JoystickHatDirection::Left;

  QVERIFY(read(back, serialize(hat)));
  QCOMPARE(back.input, JoystickInput::Hat);
  QCOMPARE(back.index, 2);
  QCOMPARE(back.direction, JoystickHatDirection::Left);
  QCOMPARE(back.hold, true);
  QCOMPARE(back.invert, false);

  QVERIFY(read(back, serialize(button())));
  QCOMPARE(back.input, JoystickInput::Button);
  QCOMPARE(back.hold, false);
}

/**
 * @brief A button binding carries no axis fields and an unbound binding is an empty object.
 */
void JoystickBindingTests::jsonWritesOnlyWhatTheKindUses()
{
  QVERIFY(serialize(JoystickBinding()).isEmpty());

  const auto buttonJson = serialize(button());
  QCOMPARE(buttonJson.value(QLatin1StringView("input")).toString(), QStringLiteral("button"));
  QVERIFY(!buttonJson.contains(QLatin1StringView("deadzone")));
  QVERIFY(!buttonJson.contains(QLatin1StringView("mode")));
  QVERIFY(!buttonJson.contains(QLatin1StringView("hold")));
  QVERIFY(!buttonJson.contains(QLatin1StringView("direction")));

  const auto axisJson = serialize(stick());
  QCOMPARE(axisJson.value(QLatin1StringView("mode")).toString(), QStringLiteral("position"));
  QCOMPARE(axisJson.value(QLatin1StringView("rest")).toString(), QStringLiteral("centre"));
  QVERIFY(axisJson.contains(QLatin1StringView("deadzone")));
  QVERIFY(!axisJson.contains(QLatin1StringView("speed")));
  QVERIFY(!axisJson.contains(QLatin1StringView("invert")));
  QVERIFY(!axisJson.contains(QLatin1StringView("hold")));
}

/**
 * @brief An empty object, or one naming an input this version does not know, reads as unbound
 *        and resets whatever the binding held.
 */
void JoystickBindingTests::unknownOrEmptyJsonIsUnbound()
{
  auto b = stick();
  QVERIFY(!read(b, QJsonObject()));
  QVERIFY(!joystickBound(b));

  b = stick();
  QJsonObject future;
  future.insert(QLatin1StringView("input"), QStringLiteral("gyro"));
  future.insert(QLatin1StringView("slot"), 3);
  QVERIFY(!read(b, future));
  QVERIFY(!joystickBound(b));
  QCOMPARE(b.slot, 0);
}

/**
 * @brief Out-of-range numbers, a number written as text that is not one, and unknown words all
 *        come back inside the ranges the router assumes.
 */
void JoystickBindingTests::normalizeClampsEveryField()
{
  QJsonObject obj;
  obj.insert(QLatin1StringView("input"), QStringLiteral("axis"));
  obj.insert(QLatin1StringView("slot"), 9999);
  obj.insert(QLatin1StringView("index"), -4);
  obj.insert(QLatin1StringView("deadzone"), 0.9);
  obj.insert(QLatin1StringView("speed"), -5);
  obj.insert(QLatin1StringView("mode"), QStringLiteral("warp"));
  obj.insert(QLatin1StringView("rest"), QStringLiteral("sideways"));

  JoystickBinding b;
  QVERIFY(read(b, obj));
  QCOMPARE(b.slot, kMaxJoystickSlot);
  QCOMPARE(b.index, 0);
  QCOMPARE(b.deadzone, kMaxJoystickDeadzone);
  QCOMPARE(b.speed, 0.0);
  QCOMPARE(b.mode, JoystickAxisMode::Position);
  QCOMPARE(b.rest, JoystickAxisRest::Centre);

  obj.insert(QLatin1StringView("deadzone"), QStringLiteral("nan"));
  QVERIFY(read(b, obj));
  QVERIFY(std::isfinite(b.deadzone));
  QVERIFY(b.deadzone >= 0.0 && b.deadzone <= kMaxJoystickDeadzone);

  JoystickBinding wild;
  wild.input     = static_cast<JoystickInput>(200);
  wild.direction = static_cast<JoystickHatDirection>(77);
  wild.deadzone  = std::numeric_limits<double>::infinity();
  normalize(wild);
  QCOMPARE(wild.input, JoystickInput::Hat);
  QCOMPARE(wild.direction, JoystickHatDirection::Left);
  QVERIFY(std::isfinite(wild.deadzone));
}

QTEST_APPLESS_MAIN(JoystickBindingTests)

#include "tst_joystick_binding.moc"
