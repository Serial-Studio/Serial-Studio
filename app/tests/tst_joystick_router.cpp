/*
 * Serial Studio - https://serial-studio.com/
 *
 * Copyright (C) 2020-2026 Alex Spataru <https://aspatru.com>
 *
 * SPDX-License-Identifier: LicenseRef-SerialStudio-Commercial
 */

#include <QStringList>
#include <QTest>
#include <vector>

#include "UI/Joysticks/JoystickRouter.h"

//--------------------------------------------------------------------------------------------------
// Fixtures
//--------------------------------------------------------------------------------------------------

using namespace DataModel;

/**
 * @brief Controls that only record what was done to them: the router's whole reach is this
 *        interface, so what it records is everything a joystick can cause.
 */
class FakeControls : public Widgets::Output::ControlPort {
public:
  struct Control {
    OutputWidget config;
    double value   = 0;
    bool latched   = false;
    int valueSends = 0;
    int latchSends = 0;
    int clicks     = 0;
    int flushes    = 0;
  };

  [[nodiscard]] int controlCount() const override { return static_cast<int>(controls.size()); }

  [[nodiscard]] const OutputWidget& controlConfig(int i) const override
  {
    return controls[static_cast<size_t>(i)].config;
  }

  [[nodiscard]] double controlValue(int i) const override
  {
    return controls[static_cast<size_t>(i)].value;
  }

  [[nodiscard]] bool controlLatched(int i) const override
  {
    return controls[static_cast<size_t>(i)].latched;
  }

  void setControlValue(int i, double value) override
  {
    controls[static_cast<size_t>(i)].value = value;
    ++controls[static_cast<size_t>(i)].valueSends;
  }

  void setControlLatched(int i, bool on) override
  {
    controls[static_cast<size_t>(i)].latched = on;
    ++controls[static_cast<size_t>(i)].latchSends;
  }

  void clickControl(int i) override { ++controls[static_cast<size_t>(i)].clicks; }

  void flushControl(int i) override { ++controls[static_cast<size_t>(i)].flushes; }

  int add(const OutputWidget& config)
  {
    Control control;
    control.config          = config;
    control.config.groupId  = 0;
    control.config.widgetId = static_cast<int>(controls.size());
    control.value           = config.initialValue;
    controls.push_back(control);
    return control.config.widgetId;
  }

  [[nodiscard]] int sends() const
  {
    int total = 0;
    for (const auto& c : controls)
      total += c.valueSends + c.latchSends + c.clicks;

    return total;
  }

  std::vector<Control> controls;
};

/**
 * @brief A slider from 0 to 100 resting at 50, bound to axis @p axis of joystick 1.
 */
static OutputWidget slider(const int axis, const JoystickAxisMode mode = JoystickAxisMode::Position)
{
  OutputWidget w;
  w.type              = OutputWidgetType::Slider;
  w.title             = QStringLiteral("Throttle");
  w.minValue          = 0;
  w.maxValue          = 100;
  w.initialValue      = 50;
  w.joystick.input    = JoystickInput::Axis;
  w.joystick.index    = axis;
  w.joystick.mode     = mode;
  w.joystick.deadzone = 0.1;
  w.joystick.speed    = 20;
  return w;
}

/**
 * @brief A control of @p type bound to button @p button of joystick 1.
 */
static OutputWidget pressed(const OutputWidgetType type, const int button, const bool hold = false)
{
  OutputWidget w;
  w.type           = type;
  w.title          = QStringLiteral("Gripper");
  w.joystick.input = JoystickInput::Button;
  w.joystick.index = button;
  w.joystick.hold  = hold;
  return w;
}

//--------------------------------------------------------------------------------------------------
// Test class
//--------------------------------------------------------------------------------------------------

/**
 * @brief The router's rules (spec 0140 AC4): nothing moves while disarmed, a lost joystick or
 *        control is put at rest exactly once, and an emergency stop is never released.
 */
class JoystickRouterTests : public QObject {
  Q_OBJECT

private slots:
  void disarmedInputChangesNothing();
  void armingIgnoresAStickAlreadyHeld();
  void positionAxisFollowsTheStick();
  void untouchedStickSendsNothingAfterArming();
  void repeatedReadingSendsOnce();
  void rateAxisIntegratesAndHolds();
  void valuesLandOnTheControlsStep();
  void slowRateStillAdvancesASteppedControl();
  void triggerCoversTheRangeInEitherAxisConvention();
  void armingForgetsAHatHeldBefore();
  void buttonClicksFlipsAndHolds();
  void hatDirectionActsAsAButton();
  void emergencyStopIsNeverReleased();
  void lostJoystickRestsEachControlOnce();
  void lostJoystickLeavesOtherSlotsAlone();
  void leavingControlIsRestedWhileStillThere();
  void disarmingRestsWhatTheJoystickHeld();
  void outOfRangeInputIsIgnored();
  void tickIsWantedOnlyForRateBindingsWhileArmed();
  void bindingForAnotherLayoutChangesNothing();
  void standardBindingDrivesOnAStandardSlot();
  void slotChangingLayoutRestsWhatItHeld();
  void restBoundRestsEveryHeldControlButAnEmergencyStop();
};

/**
 * @brief AC4: with the switch off, every kind of input reaches the router and nothing is sent.
 */
void JoystickRouterTests::disarmedInputChangesNothing()
{
  FakeControls port;
  port.add(slider(0));
  port.add(slider(1, JoystickAxisMode::Rate));
  port.add(pressed(OutputWidgetType::Toggle, 0));
  UI::JoystickRouter router(port);

  router.axisMoved(0, 0, 1.0);
  router.axisMoved(0, 1, 1.0);
  router.buttonChanged(0, 0, true);
  router.hatChanged(0, 0, 0);
  router.tick(1.0);

  QCOMPARE(port.sends(), 0);
  QVERIFY(router.slotLost(0).isEmpty());
  QCOMPARE(port.sends(), 0);
}

/**
 * @brief A stick pushed over before arming does not act on arming: only movement after it does.
 */
void JoystickRouterTests::armingIgnoresAStickAlreadyHeld()
{
  FakeControls port;
  port.add(slider(0, JoystickAxisMode::Rate));
  UI::JoystickRouter router(port);

  router.axisMoved(0, 0, 1.0);
  router.setArmed(true);
  router.tick(1.0);

  QCOMPARE(port.sends(), 0);
}

/**
 * @brief R4: full stick reaches the ends of the control's range and the centre its midpoint.
 */
void JoystickRouterTests::positionAxisFollowsTheStick()
{
  FakeControls port;
  port.add(slider(0));
  UI::JoystickRouter router(port);
  router.setArmed(true);

  router.axisMoved(0, 0, 1.0);
  QCOMPARE(port.controls[0].value, 100.0);

  router.axisMoved(0, 0, -1.0);
  QCOMPARE(port.controls[0].value, 0.0);

  router.axisMoved(0, 0, 0.0);
  QCOMPARE(port.controls[0].value, 50.0);
  QCOMPARE(port.controls[0].valueSends, 3);
}

/**
 * @brief A stick that only jitters inside its dead zone after arming never takes the control.
 */
void JoystickRouterTests::untouchedStickSendsNothingAfterArming()
{
  FakeControls port;
  port.add(slider(0));
  port.controls[0].value = 80;
  UI::JoystickRouter router(port);
  router.setArmed(true);

  router.axisMoved(0, 0, 0.02);
  router.axisMoved(0, 0, -0.03);

  QCOMPARE(port.sends(), 0);
  QCOMPARE(port.controls[0].value, 80.0);
}

/**
 * @brief Readings that map to the value already sent are not sent again.
 */
void JoystickRouterTests::repeatedReadingSendsOnce()
{
  FakeControls port;
  port.add(slider(0));
  UI::JoystickRouter router(port);
  router.setArmed(true);

  router.axisMoved(0, 0, 1.0);
  router.axisMoved(0, 0, 1.0);
  router.axisMoved(0, 0, 1.0);

  QCOMPARE(port.controls[0].valueSends, 1);
}

/**
 * @brief R5: a rate axis moves the value at its speed, clamps at the range and holds on release.
 */
void JoystickRouterTests::rateAxisIntegratesAndHolds()
{
  FakeControls port;
  port.add(slider(0, JoystickAxisMode::Rate));
  UI::JoystickRouter router(port);
  router.setArmed(true);

  router.axisMoved(0, 0, 1.0);
  QCOMPARE(port.sends(), 0);

  router.tick(1.0);
  QCOMPARE(port.controls[0].value, 70.0);

  router.tick(10.0);
  QCOMPARE(port.controls[0].value, 100.0);

  const int sent = port.controls[0].valueSends;
  router.axisMoved(0, 0, 0.0);
  router.tick(1.0);
  QCOMPARE(port.controls[0].value, 100.0);
  QCOMPARE(port.controls[0].valueSends, sent);
}

/**
 * @brief R13: a joystick sends the stepped values a drag would, counted from Min.
 */
void JoystickRouterTests::valuesLandOnTheControlsStep()
{
  FakeControls port;
  auto stepped     = slider(0);
  stepped.stepSize = 10;
  port.add(stepped);
  UI::JoystickRouter router(port);
  router.setArmed(true);

  router.axisMoved(0, 0, 0.5);
  QCOMPARE(port.controls[0].value, 70.0);

  router.axisMoved(0, 0, 0.52);
  QCOMPARE(port.controls[0].valueSends, 1);
}

/**
 * @brief R5 with R13: a rate too slow to cross a step in one tick still gets there, because the
 *        exact value is carried between ticks instead of being rounded away each time.
 */
void JoystickRouterTests::slowRateStillAdvancesASteppedControl()
{
  FakeControls port;
  auto slow           = slider(0, JoystickAxisMode::Rate);
  slow.joystick.speed = 10;
  port.add(slow);
  UI::JoystickRouter router(port);
  router.setArmed(true);
  router.axisMoved(0, 0, 1.0);

  for (int i = 0; i < 12; ++i)
    router.tick(0.02);

  QCOMPARE(port.controls[0].value, 52.0);
  QCOMPARE(port.controls[0].valueSends, 2);
}

/**
 * @brief R4: a trigger reaches Min released and Max pressed whether its axis reports 0 to 1 (a
 *        gamepad) or -1 to 1 (a plain joystick), with no dead first half in the second case.
 */
void JoystickRouterTests::triggerCoversTheRangeInEitherAxisConvention()
{
  FakeControls port;
  auto gamepad              = slider(0);
  gamepad.joystick.rest     = JoystickAxisRest::End;
  gamepad.joystick.deadzone = 0;
  auto joystick             = gamepad;
  joystick.joystick.index   = 1;
  port.add(gamepad);
  port.add(joystick);
  UI::JoystickRouter router(port);
  router.setArmed(true);

  router.axisMoved(0, 0, 0.5);
  QCOMPARE(port.controls[0].value, 50.0);
  router.axisMoved(0, 0, 1.0);
  QCOMPARE(port.controls[0].value, 100.0);

  router.axisMoved(0, 1, -0.5);
  QCOMPARE(port.controls[1].value, 25.0);
  router.axisMoved(0, 1, 0.0);
  QCOMPARE(port.controls[1].value, 50.0);
  router.axisMoved(0, 1, 1.0);
  QCOMPARE(port.controls[1].value, 100.0);
}

/**
 * @brief A hat direction held before arming is not remembered across it: the first push after
 *        arming is a press, whichever joystick now fills the slot.
 */
void JoystickRouterTests::armingForgetsAHatHeldBefore()
{
  FakeControls port;
  auto up               = pressed(OutputWidgetType::Button, 0);
  up.joystick.input     = JoystickInput::Hat;
  up.joystick.direction = JoystickHatDirection::Up;
  port.add(up);
  UI::JoystickRouter router(port);

  router.hatChanged(0, 0, 0);
  router.setArmed(true);
  router.hatChanged(0, 0, 0);

  QCOMPARE(port.controls[0].clicks, 1);
}

/**
 * @brief R6: a momentary button clicks on press, a toggle flips on press, and Hold follows the
 *        button down and up.
 */
void JoystickRouterTests::buttonClicksFlipsAndHolds()
{
  FakeControls port;
  port.add(pressed(OutputWidgetType::Button, 0));
  port.add(pressed(OutputWidgetType::Toggle, 1));
  port.add(pressed(OutputWidgetType::Toggle, 2, true));
  UI::JoystickRouter router(port);
  router.setArmed(true);

  router.buttonChanged(0, 0, true);
  router.buttonChanged(0, 0, false);
  QCOMPARE(port.controls[0].clicks, 1);

  router.buttonChanged(0, 1, true);
  router.buttonChanged(0, 1, false);
  QVERIFY(port.controls[1].latched);
  router.buttonChanged(0, 1, true);
  QVERIFY(!port.controls[1].latched);

  router.buttonChanged(0, 2, true);
  QVERIFY(port.controls[2].latched);
  router.buttonChanged(0, 2, false);
  QVERIFY(!port.controls[2].latched);
}

/**
 * @brief R6: one hat direction is a button, and a diagonal presses both neighbours.
 */
void JoystickRouterTests::hatDirectionActsAsAButton()
{
  FakeControls port;
  auto up                  = pressed(OutputWidgetType::Button, 0);
  up.joystick.input        = JoystickInput::Hat;
  up.joystick.direction    = JoystickHatDirection::Up;
  auto right               = up;
  right.joystick.direction = JoystickHatDirection::Right;
  port.add(up);
  port.add(right);
  UI::JoystickRouter router(port);
  router.setArmed(true);

  router.hatChanged(0, 0, 0);
  QCOMPARE(port.controls[0].clicks, 1);
  QCOMPARE(port.controls[1].clicks, 0);

  router.hatChanged(0, 0, 45);
  QCOMPARE(port.controls[0].clicks, 1);
  QCOMPARE(port.controls[1].clicks, 1);

  router.hatChanged(0, 0, -1);
  router.hatChanged(0, 0, 90);
  QCOMPARE(port.controls[0].clicks, 1);
  QCOMPARE(port.controls[1].clicks, 2);
}

/**
 * @brief R6: a joystick button engages an emergency stop, and no release, loss or disarm lets
 *        go of it, even when the binding carries Hold.
 */
void JoystickRouterTests::emergencyStopIsNeverReleased()
{
  FakeControls port;
  auto stop      = pressed(OutputWidgetType::Button, 0, true);
  stop.checkable = true;
  stop.style     = OutputWidgetStyle::EmergencyStop;
  port.add(stop);
  UI::JoystickRouter router(port);
  router.setArmed(true);

  router.buttonChanged(0, 0, true);
  QVERIFY(port.controls[0].latched);

  router.buttonChanged(0, 0, false);
  router.buttonChanged(0, 0, true);
  (void)router.slotLost(0);
  router.setArmed(false);

  QVERIFY(port.controls[0].latched);
}

/**
 * @brief AC4: pulling the joystick sends Initial Value (or off) once to each control it was
 *        holding, flushed past the pacing window, and names them; a rate control keeps its value.
 */
void JoystickRouterTests::lostJoystickRestsEachControlOnce()
{
  FakeControls port;
  port.add(slider(0));
  port.add(slider(1, JoystickAxisMode::Rate));
  port.add(pressed(OutputWidgetType::Toggle, 0, true));
  UI::JoystickRouter router(port);
  router.setArmed(true);

  router.axisMoved(0, 0, 1.0);
  router.axisMoved(0, 1, 1.0);
  router.tick(1.0);
  router.buttonChanged(0, 0, true);

  const auto rested = router.slotLost(0);
  QCOMPARE(rested.size(), 2);
  QCOMPARE(port.controls[0].value, 50.0);
  QCOMPARE(port.controls[0].flushes, 1);
  QCOMPARE(port.controls[1].value, 70.0);
  QCOMPARE(port.controls[1].flushes, 0);
  QVERIFY(!port.controls[2].latched);
  QCOMPARE(port.controls[2].flushes, 1);

  const int sent = port.sends();
  QVERIFY(router.slotLost(0).isEmpty());
  QCOMPARE(port.sends(), sent);
}

/**
 * @brief Losing one joystick does not touch a control another joystick drives.
 */
void JoystickRouterTests::lostJoystickLeavesOtherSlotsAlone()
{
  FakeControls port;
  auto other          = slider(0);
  other.joystick.slot = 1;
  port.add(other);
  UI::JoystickRouter router(port);
  router.setArmed(true);

  router.axisMoved(1, 0, 1.0);
  QVERIFY(router.slotLost(0).isEmpty());
  QCOMPARE(port.controls[0].value, 100.0);

  router.axisMoved(0, 0, -1.0);
  QCOMPARE(port.controls[0].value, 100.0);
}

/**
 * @brief R8: a control leaving the dashboard is rested through the port while it is still
 *        registered, and only if the joystick was holding it.
 */
void JoystickRouterTests::leavingControlIsRestedWhileStillThere()
{
  FakeControls port;
  const int driven    = port.add(slider(0));
  const int untouched = port.add(slider(1));
  UI::JoystickRouter router(port);
  router.setArmed(true);

  router.axisMoved(0, 0, 1.0);
  router.controlLeaving(0, driven);
  router.controlLeaving(0, untouched);

  QCOMPARE(port.controls[0].value, 50.0);
  QCOMPARE(port.controls[0].flushes, 1);
  QCOMPARE(port.controls[1].valueSends, 0);
  QCOMPARE(port.controls[1].flushes, 0);
}

/**
 * @brief Switching joystick control off, which a disconnect also does, rests what it held and
 *        leaves everything inert afterwards.
 */
void JoystickRouterTests::disarmingRestsWhatTheJoystickHeld()
{
  FakeControls port;
  port.add(slider(0));
  UI::JoystickRouter router(port);
  router.setArmed(true);
  router.axisMoved(0, 0, 1.0);

  router.setArmed(false);
  QCOMPARE(port.controls[0].value, 50.0);
  QCOMPARE(port.controls[0].flushes, 1);

  const int sent = port.sends();
  router.axisMoved(0, 0, -1.0);
  router.setArmed(false);
  QCOMPARE(port.sends(), sent);
}

/**
 * @brief An input number or slot no binding can name is dropped instead of indexing anything.
 */
void JoystickRouterTests::outOfRangeInputIsIgnored()
{
  FakeControls port;
  port.add(slider(0));
  UI::JoystickRouter router(port);
  router.setArmed(true);

  router.axisMoved(-1, 0, 1.0);
  router.axisMoved(kMaxJoystickSlot + 1, 0, 1.0);
  router.axisMoved(0, kMaxJoystickInputIndex + 1, 1.0);
  router.buttonChanged(0, -1, true);
  router.hatChanged(99, 0, 0);
  QVERIFY(router.slotLost(-1).isEmpty());

  QCOMPARE(port.sends(), 0);
}

/**
 * @brief The owner's timer runs only while armed with a rate binding on the dashboard.
 */
void JoystickRouterTests::tickIsWantedOnlyForRateBindingsWhileArmed()
{
  FakeControls port;
  port.add(slider(0));
  UI::JoystickRouter router(port);
  router.setArmed(true);
  QVERIFY(!router.wantsTick());

  port.add(slider(1, JoystickAxisMode::Rate));
  QVERIFY(router.wantsTick());

  router.setArmed(false);
  QVERIFY(!router.wantsTick());
}

//--------------------------------------------------------------------------------------------------
// Layouts (spec 0148)
//--------------------------------------------------------------------------------------------------

/**
 * @brief AC3: a number saved for one kind of device is never acted on with the other kind in
 *        the slot, in either direction, for an axis, a rate tick or a button. An emergency
 *        stop bound that way is not engaged.
 */
void JoystickRouterTests::bindingForAnotherLayoutChangesNothing()
{
  FakeControls port;
  auto standardSlider            = slider(0);
  standardSlider.joystick.layout = JoystickLayout::Standard;
  auto standardRate              = slider(1, JoystickAxisMode::Rate);
  standardRate.joystick.layout   = JoystickLayout::Standard;
  auto stop                      = pressed(OutputWidgetType::Button, 4);
  stop.checkable                 = true;
  stop.style                     = OutputWidgetStyle::EmergencyStop;
  stop.joystick.layout           = JoystickLayout::Standard;
  port.add(standardSlider);
  port.add(standardRate);
  port.add(stop);

  auto deviceToggle          = pressed(OutputWidgetType::Toggle, 4);
  deviceToggle.joystick.slot = 1;
  port.add(deviceToggle);

  UI::JoystickRouter router(port);
  router.setSlotLayout(0, JoystickLayout::Device);
  router.setSlotLayout(1, JoystickLayout::Standard);
  router.setArmed(true);

  router.axisMoved(0, 0, 1.0);
  router.axisMoved(0, 1, 1.0);
  router.tick(1.0);
  router.buttonChanged(0, 4, true);
  router.buttonChanged(1, 4, true);

  QCOMPARE(port.sends(), 0);
  QVERIFY(!port.controls[2].latched);
  QVERIFY(!port.controls[3].latched);
  QVERIFY(router.slotLost(0).isEmpty());
}

/**
 * @brief The same bindings drive once the slot holds a device of their layout.
 */
void JoystickRouterTests::standardBindingDrivesOnAStandardSlot()
{
  FakeControls port;
  auto standardSlider            = slider(0);
  standardSlider.joystick.layout = JoystickLayout::Standard;
  auto toggle                    = pressed(OutputWidgetType::Toggle, 11);
  toggle.joystick.layout         = JoystickLayout::Standard;
  port.add(standardSlider);
  port.add(toggle);

  UI::JoystickRouter router(port);
  router.setSlotLayout(0, JoystickLayout::Standard);
  router.setArmed(true);

  router.axisMoved(0, 0, 1.0);
  router.buttonChanged(0, 11, true);

  QCOMPARE(port.controls[0].value, 100.0);
  QVERIFY(port.controls[1].latched);
}

/**
 * @brief A slot that changes layout holds a different kind of device: what the old one was
 *        holding goes to rest, as if it had been pulled, and its readings are forgotten.
 */
void JoystickRouterTests::slotChangingLayoutRestsWhatItHeld()
{
  FakeControls port;
  port.add(slider(0));
  UI::JoystickRouter router(port);
  router.setArmed(true);

  router.axisMoved(0, 0, 1.0);
  QCOMPARE(port.controls[0].value, 100.0);

  router.setSlotLayout(0, JoystickLayout::Device);
  QCOMPARE(port.controls[0].value, 100.0);

  router.setSlotLayout(0, JoystickLayout::Standard);
  QCOMPARE(port.controls[0].value, 50.0);
  QCOMPARE(port.controls[0].flushes, 1);

  const int sent = port.sends();
  router.axisMoved(0, 0, -1.0);
  router.tick(1.0);
  QCOMPARE(port.sends(), sent);
}

/**
 * @brief Spec 0149 R12: after a link came back by itself, every control a joystick holds by
 *        position or by a held button is sent its rest value, driven or not, since the device
 *        may have missed the first one. A rate control keeps its value and an emergency stop
 *        stays engaged.
 */
void JoystickRouterTests::restBoundRestsEveryHeldControlButAnEmergencyStop()
{
  FakeControls port;
  port.add(slider(0));
  port.add(slider(1, JoystickAxisMode::Rate));
  port.add(pressed(OutputWidgetType::Toggle, 0, true));
  port.add(pressed(OutputWidgetType::Button, 1, false));
  auto stop      = pressed(OutputWidgetType::Button, 2, true);
  stop.checkable = true;
  stop.style     = OutputWidgetStyle::EmergencyStop;
  port.add(stop);
  port.controls[0].value   = 80;
  port.controls[1].value   = 70;
  port.controls[4].latched = true;
  UI::JoystickRouter router(port);

  router.restBound();

  QCOMPARE(port.controls[0].value, 50.0);
  QCOMPARE(port.controls[0].flushes, 1);
  QCOMPARE(port.controls[1].value, 70.0);
  QCOMPARE(port.controls[1].flushes, 0);
  QCOMPARE(port.controls[2].latchSends, 1);
  QVERIFY(!port.controls[2].latched);
  QCOMPARE(port.controls[3].latchSends + port.controls[3].clicks, 0);
  QVERIFY(port.controls[4].latched);
  QCOMPARE(port.controls[4].latchSends, 0);
  QVERIFY(!router.armed());
}

QTEST_APPLESS_MAIN(JoystickRouterTests)

#include "tst_joystick_router.moc"
