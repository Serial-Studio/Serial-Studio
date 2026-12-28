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

#include "Core/DataModel/JoystickBinding.h"

#include <cmath>
#include <QString>

#include "Core/DataModel/FrameKeys.h"
#include "Core/DataModel/OutputWidget.h"
#include "Core/SerialStudio.h"
#include "Core/SSAssert.h"

//--------------------------------------------------------------------------------------------------
// Tokens
//--------------------------------------------------------------------------------------------------

static constexpr QLatin1StringView kInputAxis("axis");
static constexpr QLatin1StringView kInputButton("button");
static constexpr QLatin1StringView kInputHat("hat");
static constexpr QLatin1StringView kModeRate("rate");
static constexpr QLatin1StringView kModePosition("position");
static constexpr QLatin1StringView kRestEnd("end");
static constexpr QLatin1StringView kRestCentre("centre");
static constexpr QLatin1StringView kDirectionUp("up");
static constexpr QLatin1StringView kDirectionRight("right");
static constexpr QLatin1StringView kDirectionDown("down");
static constexpr QLatin1StringView kDirectionLeft("left");

/**
 * @brief The project-file word for an input kind; empty for None, which is never written.
 */
[[nodiscard]] static QLatin1StringView inputToken(const DataModel::JoystickInput input)
{
  SS_ASSERT_LOG(input <= DataModel::JoystickInput::Hat);
  switch (input) {
    case DataModel::JoystickInput::Axis:
      return kInputAxis;
    case DataModel::JoystickInput::Button:
      return kInputButton;
    case DataModel::JoystickInput::Hat:
      return kInputHat;
    default:
      return QLatin1StringView();
  }
}

/**
 * @brief The input kind a project-file word names; None for anything unknown, so a binding
 *        written by a newer version with a new kind reads back unbound instead of misbound.
 */
[[nodiscard]] static DataModel::JoystickInput inputFromToken(const QString& token)
{
  if (token == kInputAxis)
    return DataModel::JoystickInput::Axis;

  if (token == kInputButton)
    return DataModel::JoystickInput::Button;

  if (token == kInputHat)
    return DataModel::JoystickInput::Hat;

  return DataModel::JoystickInput::None;
}

/**
 * @brief The project-file word for a hat direction.
 */
[[nodiscard]] static QLatin1StringView directionToken(const DataModel::JoystickHatDirection d)
{
  SS_ASSERT_LOG(d <= DataModel::JoystickHatDirection::Left);
  switch (d) {
    case DataModel::JoystickHatDirection::Right:
      return kDirectionRight;
    case DataModel::JoystickHatDirection::Down:
      return kDirectionDown;
    case DataModel::JoystickHatDirection::Left:
      return kDirectionLeft;
    default:
      return kDirectionUp;
  }
}

/**
 * @brief The hat direction a project-file word names; Up for anything unknown.
 */
[[nodiscard]] static DataModel::JoystickHatDirection directionFromToken(const QString& token)
{
  if (token == kDirectionRight)
    return DataModel::JoystickHatDirection::Right;

  if (token == kDirectionDown)
    return DataModel::JoystickHatDirection::Down;

  if (token == kDirectionLeft)
    return DataModel::JoystickHatDirection::Left;

  return DataModel::JoystickHatDirection::Up;
}

/**
 * @brief @p value when it is finite, else @p fallback: a JSON number can be written as a string
 *        the parser turns into NaN, and NaN defeats every clamp after it.
 */
[[nodiscard]] static double finiteOr(const double value, const double fallback)
{
  return std::isfinite(value) ? value : fallback;
}

//--------------------------------------------------------------------------------------------------
// Binding
//--------------------------------------------------------------------------------------------------

/**
 * @brief True when the binding names an input.
 */
bool DataModel::joystickBound(const JoystickBinding& b)
{
  SS_ASSERT_LOG(b.input <= JoystickInput::Hat);
  return b.input != JoystickInput::None;
}

/**
 * @brief Clamps every field; see the header for why both doors into the model call it.
 */
void DataModel::normalize(JoystickBinding& b)
{
  b.input = static_cast<JoystickInput>(
    qBound(0, static_cast<int>(b.input), static_cast<int>(JoystickInput::Hat)));
  b.mode = static_cast<JoystickAxisMode>(
    qBound(0, static_cast<int>(b.mode), static_cast<int>(JoystickAxisMode::Rate)));
  b.rest = static_cast<JoystickAxisRest>(
    qBound(0, static_cast<int>(b.rest), static_cast<int>(JoystickAxisRest::End)));
  b.direction = static_cast<JoystickHatDirection>(
    qBound(0, static_cast<int>(b.direction), static_cast<int>(JoystickHatDirection::Left)));

  b.slot     = qBound(0, b.slot, kMaxJoystickSlot);
  b.index    = qBound(0, b.index, kMaxJoystickInputIndex);
  b.deadzone = qBound(0.0, finiteOr(b.deadzone, 0.1), kMaxJoystickDeadzone);
  b.speed    = qBound(0.0, finiteOr(b.speed, 10.0), kMaxJoystickSpeed);

  SS_ASSERT_LOG(b.deadzone >= 0.0 && b.deadzone <= kMaxJoystickDeadzone);
  SS_ASSERT_LOG(b.speed >= 0.0);
}

/**
 * @brief Writes only the fields the input kind uses, so a button binding carries no dead zone
 *        and the project file says what the binding does and nothing else.
 */
QJsonObject DataModel::serialize(const JoystickBinding& b)
{
  SS_ASSERT_LOG(b.input <= JoystickInput::Hat);
  SS_ASSERT_LOG(b.slot >= 0);

  QJsonObject obj;
  if (!joystickBound(b))
    return obj;

  obj.insert(Keys::JoystickSlot, b.slot);
  obj.insert(Keys::JoystickInputKind, QString(inputToken(b.input)));
  obj.insert(Keys::JoystickIndex, b.index);

  if (b.input != JoystickInput::Axis) {
    if (b.input == JoystickInput::Hat)
      obj.insert(Keys::JoystickDirection, QString(directionToken(b.direction)));

    if (b.hold)
      obj.insert(Keys::JoystickHold, true);

    return obj;
  }

  const bool rate = b.mode == JoystickAxisMode::Rate;
  const bool end  = b.rest == JoystickAxisRest::End;
  obj.insert(Keys::JoystickMode, QString(rate ? kModeRate : kModePosition));
  obj.insert(Keys::JoystickRest, QString(end ? kRestEnd : kRestCentre));
  obj.insert(Keys::JoystickDeadzone, b.deadzone);
  if (b.invert)
    obj.insert(Keys::JoystickInvert, true);

  if (rate)
    obj.insert(Keys::JoystickSpeed, b.speed);

  return obj;
}

/**
 * @brief Reads a binding and normalizes it. An object that names no known input leaves a
 *        default, unbound binding behind, whatever else it carries.
 */
bool DataModel::read(JoystickBinding& b, const QJsonObject& obj)
{
  b       = JoystickBinding();
  b.input = inputFromToken(obj.value(Keys::JoystickInputKind).toString());
  if (!joystickBound(b))
    return false;

  b.slot      = obj.value(Keys::JoystickSlot).toInt(0);
  b.index     = obj.value(Keys::JoystickIndex).toInt(0);
  b.hold      = obj.value(Keys::JoystickHold).toBool(false);
  b.invert    = obj.value(Keys::JoystickInvert).toBool(false);
  b.deadzone  = SerialStudio::toDouble(obj.value(Keys::JoystickDeadzone), 0.1);
  b.speed     = SerialStudio::toDouble(obj.value(Keys::JoystickSpeed), 10.0);
  b.direction = directionFromToken(obj.value(Keys::JoystickDirection).toString());
  if (obj.value(Keys::JoystickMode).toString() == kModeRate)
    b.mode = JoystickAxisMode::Rate;

  if (obj.value(Keys::JoystickRest).toString() == kRestEnd)
    b.rest = JoystickAxisRest::End;

  normalize(b);
  SS_ASSERT_LOG(joystickBound(b));
  return true;
}

/**
 * @brief An axis needs a control with a range; a button needs one with a state or a pulse.
 */
bool DataModel::joystickBindingFits(const JoystickBinding& b, const OutputWidgetType type)
{
  SS_ASSERT_LOG(b.input <= JoystickInput::Hat);
  SS_ASSERT_LOG(type <= OutputWidgetType::Knob);

  if (b.input == JoystickInput::None)
    return true;

  if (b.input == JoystickInput::Axis)
    return type == OutputWidgetType::Slider || type == OutputWidgetType::Knob;

  return type == OutputWidgetType::Button || type == OutputWidgetType::Toggle;
}

//--------------------------------------------------------------------------------------------------
// Shaping rules
//--------------------------------------------------------------------------------------------------

/**
 * @brief Rest, dead zone and (for a Centre axis) invert. A reading that is not a number reads
 *        as rest: a device fault must never look like a command.
 */
double DataModel::joystickShapedAxis(const JoystickBinding& b, const double raw)
{
  SS_ASSERT_LOG(b.deadzone >= 0.0 && b.deadzone <= kMaxJoystickDeadzone);
  SS_ASSERT_LOG(b.rest <= JoystickAxisRest::End);

  if (!std::isfinite(raw))
    return 0.0;

  const double span = 1.0 - b.deadzone;
  if (b.rest == JoystickAxisRest::End) {
    const double travel = qBound(0.0, raw, 1.0);
    return travel <= b.deadzone ? 0.0 : (travel - b.deadzone) / span;
  }

  const double signedRaw = qBound(-1.0, b.invert ? -raw : raw, 1.0);
  const double magnitude = std::abs(signedRaw);
  if (magnitude <= b.deadzone)
    return 0.0;

  const double shaped = (magnitude - b.deadzone) / span;
  return signedRaw < 0.0 ? -shaped : shaped;
}

/**
 * @brief Position mode. Inverted bounds are read as their ordered pair, so the result is inside
 *        the control's range whatever order the project stored them in.
 */
double DataModel::joystickPositionValue(const JoystickBinding& b,
                                        const double raw,
                                        const double minValue,
                                        const double maxValue)
{
  SS_ASSERT(std::isfinite(minValue) && std::isfinite(maxValue), return 0.0);
  SS_ASSERT_LOG(b.rest <= JoystickAxisRest::End);

  const double low    = qMin(minValue, maxValue);
  const double high   = qMax(minValue, maxValue);
  const double shaped = joystickShapedAxis(b, raw);

  if (b.rest == JoystickAxisRest::End) {
    const double travel = b.invert ? 1.0 - shaped : shaped;
    return qBound(low, low + travel * (high - low), high);
  }

  const double halfSpan = (high - low) * 0.5;
  return qBound(low, low + halfSpan + shaped * halfSpan, high);
}

/**
 * @brief Rate mode. A negative or non-finite time step moves nothing: the caller's clock is the
 *        only thing that can make the value jump, so it is the thing guarded.
 */
double DataModel::joystickRateValue(const JoystickBinding& b,
                                    const double raw,
                                    const double current,
                                    const double minValue,
                                    const double maxValue,
                                    const double dtSeconds)
{
  SS_ASSERT(std::isfinite(minValue) && std::isfinite(maxValue), return current);
  SS_ASSERT_LOG(b.speed >= 0.0);

  const double low  = qMin(minValue, maxValue);
  const double high = qMax(minValue, maxValue);
  const double from = qBound(low, finiteOr(current, low), high);
  if (!std::isfinite(dtSeconds) || dtSeconds <= 0.0)
    return from;

  double shaped = joystickShapedAxis(b, raw);
  if (b.rest == JoystickAxisRest::End && b.invert)
    shaped = -shaped;

  return qBound(low, from + shaped * b.speed * dtSeconds, high);
}

/**
 * @brief A hat reports one of eight angles; each direction owns the three around it.
 */
bool DataModel::joystickHatPressed(const JoystickHatDirection direction, const int angle)
{
  SS_ASSERT_LOG(direction <= JoystickHatDirection::Left);
  SS_ASSERT_LOG(angle >= -1 && angle < 360);

  if (angle < 0 || angle >= 360)
    return false;

  const int centre = static_cast<int>(direction) * 90;
  const int offset = (angle - centre + 360) % 360;
  return offset <= 45 || offset >= 315;
}

/**
 * @brief The press / flip / hold table. The emergency-stop row comes first because it overrides
 *        both Hold and the flip: a stop the joystick could release is not a stop.
 */
DataModel::JoystickButtonAction DataModel::joystickButtonAction(const JoystickBinding& b,
                                                                const OutputWidget& w,
                                                                const bool pressed,
                                                                const bool latched)
{
  SS_ASSERT_LOG(b.input <= JoystickInput::Hat);
  SS_ASSERT_LOG(w.type <= OutputWidgetType::Knob);

  if (b.input != JoystickInput::Button && b.input != JoystickInput::Hat)
    return JoystickButtonAction::None;

  const bool button = w.type == OutputWidgetType::Button;
  if (!button && w.type != OutputWidgetType::Toggle)
    return JoystickButtonAction::None;

  if (button && w.style == OutputWidgetStyle::EmergencyStop)
    return pressed && !latched ? JoystickButtonAction::SetOn : JoystickButtonAction::None;

  if (button && !w.checkable)
    return pressed ? JoystickButtonAction::Click : JoystickButtonAction::None;

  if (b.hold)
    return pressed ? JoystickButtonAction::SetOn : JoystickButtonAction::SetOff;

  if (!pressed)
    return JoystickButtonAction::None;

  return latched ? JoystickButtonAction::SetOff : JoystickButtonAction::SetOn;
}

/**
 * @brief Only a control whose value is the stick's position, or the button being held, has a
 *        value that stops being true when the joystick goes away.
 */
bool DataModel::joystickRestsOnLoss(const JoystickBinding& b)
{
  SS_ASSERT_LOG(b.input <= JoystickInput::Hat);
  SS_ASSERT_LOG(b.mode <= JoystickAxisMode::Rate);

  if (b.input == JoystickInput::Axis)
    return b.mode == JoystickAxisMode::Position;

  return joystickBound(b) && b.hold;
}
