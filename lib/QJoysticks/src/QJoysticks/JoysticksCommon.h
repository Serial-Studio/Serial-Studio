/*
 * Copyright (c) 2015-2026 Alex Spataru <alex_spataru@outlook.com>
 *
 * SPDX-License-Identifier: MIT
 */

#pragma once

#include <QList>
#include <QString>
#include <QStringList>

/*
 * QJOYSTICKS_LIBRARY is defined while building the QJoysticks shared library.
 * QJOYSTICKS_STATIC is defined when QJoysticks is built as a static library.
 * Applications that link against a prebuilt DLL need no defines (dllimport).
 */
#if defined(_WIN32) && !defined(QJOYSTICKS_STATIC)
#  if defined(QJOYSTICKS_LIBRARY)
#    define QJOYSTICKS_EXPORT __declspec(dllexport)
#  else
#    define QJOYSTICKS_EXPORT __declspec(dllimport)
#  endif
#else
#  define QJOYSTICKS_EXPORT
#endif

/**
 * @brief How many axes and buttons a device in the gamepad layout reports, whether or not the
 *        physical pad has every one of them. They match SDL3's gamepad axis and button counts.
 */
inline constexpr int kQJoysticksGamepadAxes    = 6;
inline constexpr int kQJoysticksGamepadButtons = 26;

/**
 * @brief A joystick and its current state.
 *
 * `id` is the position of the device in the QJoysticks list and changes when a device is
 * attached or removed. `instanceID` stays the same for as long as the device is attached, and
 * `guid` (32 hex characters, empty when unknown) identifies the device model across sessions
 * and USB ports. `vendor` and `product` are the USB ids, 0 when unknown.
 *
 * `axes` run from -1 to 1, and `povs` are angles in degrees with -1 for a centered POV. A
 * `blacklisted` device is disabled: it stays in the list and reports no input.
 *
 * A device with `gamepad` set reports in the gamepad layout: its axes and buttons are numbered
 * by what they are (left stick X, D-pad up), the same on every operating system, and it has no
 * POVs because the D-pad is four buttons. `type` is its kind ("xboxone", "ps5", "standard"),
 * `buttonsPresent` says which buttons of the layout the pad really has, and `buttonLabels`
 * holds what is printed on each one, empty where unknown. Any other device reports the axes,
 * buttons and POVs of its driver, unaltered, with those three fields empty, and its numbers
 * mean something for that device and system only.
 */
struct QJoystickDevice {
  int id         = -1;
  int instanceID = -1;
  QString name;
  QString guid;
  QList<int> povs;
  QList<double> axes;
  QList<bool> buttons;
  bool blacklisted = false;
  bool gamepad     = false;
  int vendor       = 0;
  int product      = 0;
  QString type;
  QList<bool> buttonsPresent;
  QStringList buttonLabels;
};

/**
 * @brief A rumble request for one joystick: `strength` from 0 to 1, for `length` milliseconds.
 */
struct QJoystickRumble {
  uint length               = 0;
  qreal strength            = 0;
  QJoystickDevice* joystick = nullptr;
};

/**
 * @brief A POV (hat) change: `angle` in degrees, clockwise from up, or -1 when centered.
 *        `joystick` is the device that caused it, in this and in the other events.
 */
struct QJoystickPOVEvent {
  int pov                   = 0;
  int angle                 = -1;
  QJoystickDevice* joystick = nullptr;
};

/**
 * @brief An axis change: `value` from -1 to 1.
 */
struct QJoystickAxisEvent {
  int axis                  = 0;
  qreal value               = 0;
  QJoystickDevice* joystick = nullptr;
};

/**
 * @brief A button press or release.
 */
struct QJoystickButtonEvent {
  int button                = 0;
  bool pressed              = false;
  QJoystickDevice* joystick = nullptr;
};
