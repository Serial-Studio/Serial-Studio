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

#pragma once

#include <QJsonObject>
#include <QLatin1StringView>
#include <QStringView>
#include <QtGlobal>

namespace DataModel {

struct OutputWidget;
enum class OutputWidgetType : quint8;

//--------------------------------------------------------------------------------------------------
// Binding
//--------------------------------------------------------------------------------------------------

/**
 * @brief Which joystick input drives an output control (spec 0140). None is the default, so a
 *        project written before bindings existed reads back unbound.
 */
enum class JoystickInput : quint8 {
  None   = 0,
  Axis   = 1,
  Button = 2,
  Hat    = 3,
};

/**
 * @brief What a binding's input number means (spec 0148). Device is the number the device's
 *        driver gives, good for that device on that operating system and the default, so an
 *        older binding keeps its meaning. Standard is a gamepad input by what it is (left
 *        stick X, D-pad up), the same everywhere. A number is never read under the other.
 */
enum class JoystickLayout : quint8 {
  Device   = 0,
  Standard = 1,
};

/**
 * @brief How an axis moves a slider or knob: Position maps the stick onto Min to Max; Rate moves
 *        the value at up to `speed` units per second and holds it when the stick is released.
 */
enum class JoystickAxisMode : quint8 {
  Position = 0,
  Rate     = 1,
};

/**
 * @brief Where an axis sits untouched: Centre for a stick (-1 to 1 around 0), End for a trigger
 *        (0 at rest, 1 fully pressed).
 */
enum class JoystickAxisRest : quint8 {
  Centre = 0,
  End    = 1,
};

/**
 * @brief The hat direction that counts as the button of a Hat binding.
 */
enum class JoystickHatDirection : quint8 {
  Up    = 0,
  Right = 1,
  Down  = 2,
  Left  = 3,
};

/**
 * @brief What a button or hat edge does to the control it is bound to.
 */
enum class JoystickButtonAction : quint8 {
  None   = 0,
  Click  = 1,
  SetOn  = 2,
  SetOff = 3,
};

/**
 * @brief Largest dead zone a binding can carry; more than half the travel leaves no control.
 */
inline constexpr double kMaxJoystickDeadzone = 0.5;

/**
 * @brief Highest slot, input index and rate a binding can carry: ceilings no real rig reaches,
 *        there so a hand-edited project cannot hand the router an absurd number.
 */
inline constexpr int kMaxJoystickSlot       = 15;
inline constexpr int kMaxJoystickInputIndex = 255;
inline constexpr double kMaxJoystickSpeed   = 1.0e9;

/**
 * @brief How many axes and buttons the Standard layout has, and the first of its two trigger
 *        axes (4 and 5).
 */
inline constexpr int kJoystickStandardAxes         = 6;
inline constexpr int kJoystickStandardButtons      = 26;
inline constexpr int kJoystickStandardFirstTrigger = 4;

/**
 * @brief One joystick input bound to one output control (spec 0140 R3). It lives on the control,
 *        so it follows the control through save, undo, duplicate and delete.
 */
struct JoystickBinding {
  JoystickInput input            = JoystickInput::None;         ///< None means unbound
  JoystickLayout layout          = JoystickLayout::Device;      ///< What `index` counts
  JoystickAxisMode mode          = JoystickAxisMode::Position;  ///< Axis: position or rate
  JoystickAxisRest rest          = JoystickAxisRest::Centre;    ///< Axis: where it sits untouched
  JoystickHatDirection direction = JoystickHatDirection::Up;    ///< Hat: the direction that presses
  bool invert                    = false;                       ///< Axis: reverse the direction
  bool hold                      = false;  ///< Button/hat: on while held instead of flipping
  int slot                       = 0;      ///< Joystick slot, 0 is Joystick 1
  int index                      = 0;      ///< Axis, button or hat number on the device
  double deadzone                = 0.1;    ///< Axis: fraction of travel ignored around rest
  double speed                   = 10;     ///< Axis rate mode: units per second at full stick
};

/**
 * @brief True when the binding names an input.
 */
[[nodiscard]] bool joystickBound(const JoystickBinding& b);

/**
 * @brief Serializes a binding; an unbound one serializes to an empty object.
 */
[[nodiscard]] QJsonObject serialize(const JoystickBinding& b);

/**
 * @brief Reads a binding. Returns true when @p obj names an input; anything else, an empty
 *        object included, leaves @p b unbound.
 */
[[nodiscard]] bool read(JoystickBinding& b, const QJsonObject& obj);

/**
 * @brief Forces a binding's fields into the ranges the router assumes. Both doors into the
 *        model call it: read() for a project file and the API patch handler.
 */
void normalize(JoystickBinding& b);

/**
 * @brief The project-file name of input @p index of the Standard layout ("leftx", "dpup"), or
 *        an empty view when the layout has no such axis or button. A hat has no name: the
 *        D-pad of a Standard device is four buttons.
 */
[[nodiscard]] QLatin1StringView joystickStandardName(JoystickInput input, int index);

/**
 * @brief The Standard-layout number @p name stands for, or -1 for a name this version does
 *        not know, which a caller treats as unbound.
 */
[[nodiscard]] int joystickStandardIndex(JoystickInput input, QStringView name);

/**
 * @brief True when the binding is a trigger of the Standard layout, which always rests at one
 *        end.
 */
[[nodiscard]] bool joystickStandardTrigger(const JoystickBinding& b);

/**
 * @brief True when the binding can drive a control of @p type: an axis drives a slider or knob,
 *        a button or hat drives a button or toggle, and nothing drives a text field.
 */
[[nodiscard]] bool joystickBindingFits(const JoystickBinding& b, OutputWidgetType type);

//--------------------------------------------------------------------------------------------------
// Shaping rules
//--------------------------------------------------------------------------------------------------

/**
 * @brief The axis reading after rest and dead zone: -1 to 1 for a Centre axis, with invert
 *        applied, and 0 to 1 for an End axis, where invert is left to the position and rate
 *        rules. Exactly 0 inside the dead zone, and the travel outside it is rescaled so full
 *        stick still reads 1.
 */
[[nodiscard]] double joystickShapedAxis(const JoystickBinding& b, double raw);

/**
 * @brief Position mode (spec 0140 R4): a Centre axis maps -1..1 onto Min..Max with the stick's
 *        centre on the midpoint; an End axis maps rest onto Min and full press onto Max. Invert
 *        mirrors the result. Always inside Min to Max.
 */
[[nodiscard]] double joystickPositionValue(const JoystickBinding& b,
                                           double raw,
                                           double minValue,
                                           double maxValue);

/**
 * @brief Rate mode (spec 0140 R5): @p current moved by the shaped axis times `speed` over
 *        @p dtSeconds, clamped to Min to Max. Inside the dead zone it returns @p current
 *        unchanged, which is what keeps a drifting stick from creeping.
 */
[[nodiscard]] double joystickRateValue(const JoystickBinding& b,
                                       double raw,
                                       double current,
                                       double minValue,
                                       double maxValue,
                                       double dtSeconds);

/**
 * @brief True when a hat at @p angle (degrees clockwise from up, -1 centered) presses
 *        @p direction; a diagonal presses both of its neighbours.
 */
[[nodiscard]] bool joystickHatPressed(JoystickHatDirection direction, int angle);

/**
 * @brief What a press or release does to @p w (spec 0140 R6), given whether it is latched now.
 *        A momentary button clicks on press; a latching button or toggle flips on press, or
 *        follows the button with Hold. An emergency stop is only ever engaged: no edge of a
 *        joystick button releases it.
 */
[[nodiscard]] JoystickButtonAction joystickButtonAction(const JoystickBinding& b,
                                                        const OutputWidget& w,
                                                        bool pressed,
                                                        bool latched);

/**
 * @brief True when losing the joystick must send the control back to rest (spec 0140 R8): a
 *        position-mode axis and a Hold button do; a rate-mode axis and a flipped latch keep the
 *        value the operator left.
 */
[[nodiscard]] bool joystickRestsOnLoss(const JoystickBinding& b);

}  // namespace DataModel
