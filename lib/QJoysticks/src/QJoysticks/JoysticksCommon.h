/*
 * Copyright (c) 2015-2026 Alex Spataru <alex_spataru@outlook.com>
 *
 * SPDX-License-Identifier: MIT
 */

#ifndef _QJOYSTICKS_COMMON_H
#define _QJOYSTICKS_COMMON_H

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
 * `guid` identifies the device model across sessions and USB ports.
 *
 * A device with `gamepad` set reports in the gamepad layout: its axes and buttons are numbered
 * by what they are (left stick X, D-pad up), the same on every operating system, and it has no
 * POVs because the D-pad is four buttons. Any other device reports the axes, buttons and POVs
 * of its driver, unaltered, and those numbers mean something for that device and system only.
 */
struct QJoystickDevice {
  int id         = -1;         ///< Position in the QJoysticks device list
  int instanceID = -1;         ///< Backend instance id, stable while attached
  QString name;                ///< Display name
  QString guid;                ///< Device GUID as 32 hex characters, empty when unknown
  QList<int> povs;             ///< POV angles in degrees, -1 when centered
  QList<double> axes;          ///< Axis values from -1 to 1
  QList<bool> buttons;         ///< Button states
  bool blacklisted = false;    ///< True when the joystick is disabled
  bool gamepad     = false;    ///< True when the device reports in the gamepad layout
  int vendor       = 0;        ///< USB vendor id, 0 when unknown
  int product      = 0;        ///< USB product id, 0 when unknown
  QString type;                ///< Gamepad kind ("xboxone", "ps5", "standard"), empty otherwise
  QList<bool> buttonsPresent;  ///< Gamepad: whether the pad has each button; empty otherwise
  QStringList buttonLabels;    ///< Gamepad: what is printed on each button, empty where unknown
};

/**
 * @brief A rumble request for one joystick.
 */
struct QJoystickRumble {
  uint length               = 0;        ///< Duration of the effect in milliseconds
  qreal strength            = 0;        ///< Strength of the effect, from 0 to 1
  QJoystickDevice* joystick = nullptr;  ///< Target joystick
};

/**
 * @brief A POV (hat) change.
 */
struct QJoystickPOVEvent {
  int pov                   = 0;        ///< POV number
  int angle                 = -1;       ///< Angle in degrees, -1 when centered
  QJoystickDevice* joystick = nullptr;  ///< Device that caused the event
};

/**
 * @brief An axis change.
 */
struct QJoystickAxisEvent {
  int axis                  = 0;        ///< Axis number
  qreal value               = 0;        ///< Axis value from -1 to 1
  QJoystickDevice* joystick = nullptr;  ///< Device that caused the event
};

/**
 * @brief A button press or release.
 */
struct QJoystickButtonEvent {
  int button                = 0;        ///< Button number
  bool pressed              = false;    ///< True when the button is pressed
  QJoystickDevice* joystick = nullptr;  ///< Device that caused the event
};

#endif
