/*
 * Serial Studio - https://serial-studio.com/
 *
 * Copyright (C) 2020-2026 Alex Spataru <https://aspatru.com>
 *
 * SPDX-License-Identifier: LicenseRef-SerialStudio-Commercial
 */

#include "UI/Joysticks/JoystickRouter.h"

#include <QVariant>

#include "Core/SSAssert.h"

//--------------------------------------------------------------------------------------------------
// Keys
//--------------------------------------------------------------------------------------------------

static constexpr double kBipolarBelow = -0.05;

/**
 * @brief One key per joystick input: slots and input numbers are both bounded by the binding's
 *        own ceilings, so the pair packs into an int without colliding.
 */
[[nodiscard]] static int inputKey(const int slot, const int index)
{
  SS_ASSERT_LOG(slot >= 0 && slot <= DataModel::kMaxJoystickSlot);
  SS_ASSERT_LOG(index >= 0 && index <= DataModel::kMaxJoystickInputIndex);
  return slot * (DataModel::kMaxJoystickInputIndex + 1) + index;
}

/**
 * @brief True when @p slot and @p index are inside what a binding can name; anything else is
 *        an input no control can be bound to.
 */
[[nodiscard]] static bool inputInRange(const int slot, const int index)
{
  return slot >= 0 && slot <= DataModel::kMaxJoystickSlot && index >= 0
      && index <= DataModel::kMaxJoystickInputIndex;
}

/**
 * @brief One key per control. A control's id is its position in its group, so the key is good
 *        for as long as the dashboard that registered it stands, which is as long as it is kept.
 */
[[nodiscard]] static quint64 controlKey(const DataModel::OutputWidget& config)
{
  SS_ASSERT_LOG(config.groupId >= 0);
  SS_ASSERT_LOG(config.widgetId >= 0);
  return (static_cast<quint64>(static_cast<quint32>(config.groupId)) << 32)
       | static_cast<quint32>(config.widgetId);
}

/**
 * @brief True when @p b is an input of @p kind at @p slot and @p index. Whether the number
 *        means the same thing to the binding and to the device is drives()'s question.
 */
[[nodiscard]] static bool bindingMatches(const DataModel::JoystickBinding& b,
                                         const DataModel::JoystickInput kind,
                                         const int slot,
                                         const int index)
{
  return b.input == kind && b.slot == slot && b.index == index;
}

/**
 * @brief @p value on the control's nearest step, counted from Min, which is where the on-screen
 *        slider lands a drag (a Step of zero counts as 1 there too). The model itself only
 *        clamps, so without this a joystick would send values the mouse never can.
 */
[[nodiscard]] static double snapped(const DataModel::OutputWidget& config, const double value)
{
  SS_ASSERT_LOG(config.minValue <= config.maxValue);

  const DataModel::OutputLimits limits{.minValue = config.minValue,
                                       .maxValue = config.maxValue,
                                       .stepSize = config.stepSize > 0 ? config.stepSize : 1.0,
                                       .quantize = true};
  double admitted = value;
  if (DataModel::admitOutputValue(limits, QVariant(value), admitted)
      != DataModel::OutputAdmission::Accepted)
    return qBound(config.minValue, value, config.maxValue);

  return admitted;
}

//--------------------------------------------------------------------------------------------------
// Constructor & state
//--------------------------------------------------------------------------------------------------

/**
 * @brief Constructs a disarmed router acting on @p port, which must outlive it.
 */
UI::JoystickRouter::JoystickRouter(Widgets::Output::ControlPort& port)
  : m_port(port), m_armed(false)
{}

/**
 * @brief True while joystick input drives controls.
 */
bool UI::JoystickRouter::armed() const noexcept
{
  return m_armed;
}

/**
 * @brief True when tick() has work: armed, with a rate-mode control on the dashboard. The owner
 *        runs its timer only then, so an idle or disarmed router costs nothing.
 */
bool UI::JoystickRouter::wantsTick() const
{
  if (!m_armed)
    return false;

  const int count = m_port.controlCount();
  for (int i = 0; i < count; ++i) {
    const auto& b = m_port.controlConfig(i).joystick;
    if (b.input == DataModel::JoystickInput::Axis && b.mode == DataModel::JoystickAxisMode::Rate)
      return true;
  }

  return false;
}

/**
 * @brief Arms or disarms. Arming forgets every reading taken before it, so a stick already held
 *        over does nothing until it moves; disarming puts back to rest each control the
 *        joystick was holding, because a command left standing with nobody driving it is the
 *        failure this switch exists for.
 */
void UI::JoystickRouter::setArmed(const bool armed)
{
  if (m_armed == armed)
    return;

  if (!armed) {
    const int count = m_port.controlCount();
    for (int i = 0; i < count; ++i)
      (void)restControl(i);
  }

  m_armed = armed;
  m_axes.clear();
  m_hats.clear();
  m_rates.clear();
  m_bipolar.clear();
  m_driven.clear();
  m_held.clear();
}

/**
 * @brief Sends its rest value to every control a joystick holds by position or by a held
 *        button, whether or not it was driven: after a link came back by itself the device
 *        may have missed the rest values sent while it was gone (spec 0149 R12). An emergency
 *        stop is never let go of.
 */
void UI::JoystickRouter::restBound()
{
  const int count = m_port.controlCount();
  SS_ASSERT_LOG(count >= 0);

  for (int i = 0; i < count; ++i) {
    const auto& config = m_port.controlConfig(i);
    const bool stop    = config.style == DataModel::OutputWidgetStyle::EmergencyStop;
    if (stop || !DataModel::joystickRestsOnLoss(config.joystick))
      continue;

    if (config.joystick.input == DataModel::JoystickInput::Axis)
      m_port.setControlValue(i, config.initialValue);
    else
      m_port.setControlLatched(i, false);

    m_port.flushControl(i);
  }
}

/**
 * @brief Says which layout the joystick in @p slot reports in (spec 0148). A slot whose layout
 *        changes holds a different kind of device, so what the old one was holding goes to
 *        rest and its readings are forgotten, exactly as if it had been pulled.
 */
void UI::JoystickRouter::setSlotLayout(const int slot, const DataModel::JoystickLayout layout)
{
  SS_ASSERT(slot >= 0 && slot <= DataModel::kMaxJoystickSlot, return);
  SS_ASSERT_LOG(layout <= DataModel::JoystickLayout::Standard);

  if (m_layouts.value(slot, DataModel::JoystickLayout::Device) == layout)
    return;

  (void)slotLost(slot);
  m_layouts.insert(slot, layout);
}

/**
 * @brief True when @p b was made for the layout its slot's joystick reports in. Without this a
 *        number saved for one kind of device would fire whatever input carries that number on
 *        another, and the control may be an emergency stop.
 */
bool UI::JoystickRouter::drives(const DataModel::JoystickBinding& b) const
{
  SS_ASSERT_LOG(b.layout <= DataModel::JoystickLayout::Standard);
  SS_ASSERT_LOG(b.slot >= 0);

  return m_layouts.value(b.slot, DataModel::JoystickLayout::Device) == b.layout;
}

//--------------------------------------------------------------------------------------------------
// Input
//--------------------------------------------------------------------------------------------------

/**
 * @brief An axis moved. Position-mode controls bound to it follow at once; rate-mode controls
 *        read the stored value on the next tick. A position control is left alone until the
 *        stick first leaves its dead zone, so arming with an untouched controller sends nothing.
 */
void UI::JoystickRouter::axisMoved(const int slot, const int axis, const double value)
{
  if (!inputInRange(slot, axis) || !m_armed)
    return;

  m_axes.insert(inputKey(slot, axis), value);
  if (value < kBipolarBelow)
    m_bipolar.insert(inputKey(slot, axis));

  const int count = m_port.controlCount();
  for (int i = 0; i < count; ++i) {
    const auto& config = m_port.controlConfig(i);
    const auto& b      = config.joystick;
    if (!bindingMatches(b, DataModel::JoystickInput::Axis, slot, axis) || !drives(b)
        || b.mode != DataModel::JoystickAxisMode::Position)
      continue;

    const auto key   = controlKey(config);
    const auto known = m_driven.constFind(key);
    const double raw = reading(b, value);
    if (known == m_driven.constEnd() && DataModel::joystickShapedAxis(b, raw) == 0.0)
      continue;

    const double target =
      snapped(config, DataModel::joystickPositionValue(b, raw, config.minValue, config.maxValue));
    if (known != m_driven.constEnd() && qFuzzyCompare(1.0 + *known, 1.0 + target))
      continue;

    m_driven.insert(key, target);
    m_port.setControlValue(i, target);
  }
}

/**
 * @brief A button went down or up.
 */
void UI::JoystickRouter::buttonChanged(const int slot, const int button, const bool pressed)
{
  if (!inputInRange(slot, button) || !m_armed)
    return;

  const int count = m_port.controlCount();
  for (int i = 0; i < count; ++i) {
    const auto& b = m_port.controlConfig(i).joystick;
    if (bindingMatches(b, DataModel::JoystickInput::Button, slot, button) && drives(b))
      applyPress(i, pressed);
  }
}

/**
 * @brief A hat turned. Each of its four directions acts as a button, so the angle before is
 *        kept, armed or not, to tell which directions changed.
 */
void UI::JoystickRouter::hatChanged(const int slot, const int hat, const int angle)
{
  if (!inputInRange(slot, hat))
    return;

  const int key    = inputKey(slot, hat);
  const int before = m_hats.value(key, -1);
  m_hats.insert(key, angle);
  if (!m_armed)
    return;

  const int count = m_port.controlCount();
  for (int i = 0; i < count; ++i) {
    const auto& b = m_port.controlConfig(i).joystick;
    if (!bindingMatches(b, DataModel::JoystickInput::Hat, slot, hat) || !drives(b))
      continue;

    const bool was = DataModel::joystickHatPressed(b.direction, before);
    const bool now = DataModel::joystickHatPressed(b.direction, angle);
    if (was != now)
      applyPress(i, now);
  }
}

/**
 * @brief Moves every rate-mode control by what its axis asks for over @p dtSeconds. An axis
 *        that has not reported since arming moves nothing. The exact value is carried between
 *        ticks and only its step is sent, or a slow rate would round back to where it started
 *        on every tick; the carry is dropped when something else has moved the control.
 */
void UI::JoystickRouter::tick(const double dtSeconds)
{
  SS_ASSERT(dtSeconds >= 0.0, return);
  if (!m_armed)
    return;

  const int count = m_port.controlCount();
  for (int i = 0; i < count; ++i) {
    const auto& config = m_port.controlConfig(i);
    const auto& b      = config.joystick;
    if (b.input != DataModel::JoystickInput::Axis || b.mode != DataModel::JoystickAxisMode::Rate
        || !drives(b))
      continue;

    const auto raw = m_axes.constFind(inputKey(b.slot, b.index));
    if (raw == m_axes.constEnd())
      continue;

    const auto key       = controlKey(config);
    const double current = m_port.controlValue(i);
    const auto carried   = m_rates.constFind(key);
    const bool ours      = carried != m_rates.constEnd()
                        && qFuzzyCompare(1.0 + snapped(config, *carried), 1.0 + current);
    const double exact   = DataModel::joystickRateValue(
      b, reading(b, *raw), ours ? *carried : current, config.minValue, config.maxValue, dtSeconds);
    const double target = snapped(config, exact);
    m_rates.insert(key, exact);
    if (!qFuzzyCompare(1.0 + current, 1.0 + target))
      m_port.setControlValue(i, target);
  }
}

//--------------------------------------------------------------------------------------------------
// Loss
//--------------------------------------------------------------------------------------------------

/**
 * @brief The joystick in @p slot is gone. Returns the titles of the controls put back to rest,
 *        for the operator to be told; empty while disarmed.
 */
QStringList UI::JoystickRouter::slotLost(const int slot)
{
  QStringList rested;
  if (slot < 0 || slot > DataModel::kMaxJoystickSlot)
    return rested;

  const int count = m_port.controlCount();
  for (int i = 0; i < count && m_armed; ++i) {
    const auto& config = m_port.controlConfig(i);
    if (config.joystick.slot == slot && restControl(i))
      rested.append(config.title);
  }

  for (int index = 0; index <= DataModel::kMaxJoystickInputIndex; ++index) {
    m_axes.remove(inputKey(slot, index));
    m_hats.remove(inputKey(slot, index));
    m_bipolar.remove(inputKey(slot, index));
  }

  return rested;
}

/**
 * @brief A control is about to leave the dashboard and is still alive: the last moment its rest
 *        value can be sent.
 */
void UI::JoystickRouter::controlLeaving(const int groupId, const int widgetId)
{
  SS_ASSERT(groupId >= 0, return);
  SS_ASSERT(widgetId >= 0, return);

  const int count = m_port.controlCount();
  for (int i = 0; i < count; ++i) {
    const auto& config = m_port.controlConfig(i);
    if (config.groupId != groupId || config.widgetId != widgetId)
      continue;

    if (m_armed)
      (void)restControl(i);

    m_rates.remove(controlKey(config));
    m_driven.remove(controlKey(config));
    m_held.remove(controlKey(config));
    return;
  }
}

/**
 * @brief The reading a binding's shaping rules expect. A trigger comes in two ranges: a gamepad
 *        reports 0 (released) to 1, a plain joystick -1 to 1. An End binding expects 0 to 1,
 *        so an axis that has gone negative since arming is of the second kind and is rescaled;
 *        otherwise the first half of such a trigger's travel would do nothing.
 */
double UI::JoystickRouter::reading(const DataModel::JoystickBinding& b, const double raw) const
{
  SS_ASSERT_LOG(b.input == DataModel::JoystickInput::Axis);
  if (b.rest != DataModel::JoystickAxisRest::End || !inputInRange(b.slot, b.index))
    return raw;

  return m_bipolar.contains(inputKey(b.slot, b.index)) ? (raw + 1.0) * 0.5 : raw;
}

/**
 * @brief Puts control @p i at rest if the joystick is holding it: Initial Value for a
 *        position-mode axis that has driven it, off for a Hold button that is down. The value
 *        is flushed past the pacing window, since the control or the application may be gone
 *        before that window closes. Returns true when a rest value was sent.
 */
bool UI::JoystickRouter::restControl(const int i)
{
  SS_ASSERT(i >= 0 && i < m_port.controlCount(), return false);

  const auto& config = m_port.controlConfig(i);
  if (!DataModel::joystickRestsOnLoss(config.joystick))
    return false;

  const auto key = controlKey(config);
  if (config.joystick.input == DataModel::JoystickInput::Axis) {
    if (m_driven.remove(key) == 0)
      return false;

    m_port.setControlValue(i, config.initialValue);
  } else {
    if (!m_held.remove(key))
      return false;

    m_port.setControlLatched(i, false);
  }

  m_port.flushControl(i);
  return true;
}

/**
 * @brief Applies a press or release to control @p i. A Hold control that went on is remembered
 *        so it can be released on loss; an emergency stop never is, because nothing the
 *        joystick does may release one.
 */
void UI::JoystickRouter::applyPress(const int i, const bool pressed)
{
  SS_ASSERT(i >= 0 && i < m_port.controlCount(), return);
  SS_ASSERT(m_armed, return);

  const auto& config = m_port.controlConfig(i);
  const auto action =
    DataModel::joystickButtonAction(config.joystick, config, pressed, m_port.controlLatched(i));
  const bool stop = config.style == DataModel::OutputWidgetStyle::EmergencyStop;

  switch (action) {
    case DataModel::JoystickButtonAction::Click:
      m_port.clickControl(i);
      break;
    case DataModel::JoystickButtonAction::SetOn:
      if (config.joystick.hold && !stop)
        m_held.insert(controlKey(config));

      m_port.setControlLatched(i, true);
      break;
    case DataModel::JoystickButtonAction::SetOff:
      m_held.remove(controlKey(config));
      m_port.setControlLatched(i, false);
      break;
    default:
      break;
  }
}
