/*
 * Copyright (c) 2015-2026 Alex Spataru <alex_spataru@outlook.com>
 *
 * SPDX-License-Identifier: MIT
 */

#include <QJoysticks/JoystickBackend.h>
#include <QtGlobal>

//--------------------------------------------------------------------------------------------------
// Constructor & destructor
//--------------------------------------------------------------------------------------------------

/**
 * @brief Constructs a backend with no devices.
 */
QJoystickBackend::QJoystickBackend(QObject* parent) : QObject(parent) {}

/**
 * @brief Out-of-line so the class has one home for its virtual table.
 */
QJoystickBackend::~QJoystickBackend() = default;

//--------------------------------------------------------------------------------------------------
// Conversions shared by every backend
//--------------------------------------------------------------------------------------------------

/**
 * @brief Converts a hat bit mask (up 1, right 2, down 4, left 8, the layout SDL uses) to an
 *        angle in degrees, clockwise from up. Returns -1 when the hat is centered or when the
 *        mask names opposite directions at once.
 */
int QJoystickBackend::hatAngle(const int hatMask)
{
  switch (hatMask & 0x0F) {
    case 0x01:
      return 0;
    case 0x03:
      return 45;
    case 0x02:
      return 90;
    case 0x06:
      return 135;
    case 0x04:
      return 180;
    case 0x0C:
      return 225;
    case 0x08:
      return 270;
    case 0x09:
      return 315;
    default:
      return -1;
  }
}

/**
 * @brief Converts a signed 16-bit axis reading to the -1 to 1 range. The clamp matters because
 *        the raw range is asymmetric: -32768 would otherwise come out below -1.
 */
qreal QJoystickBackend::axisValue(const int rawValue)
{
  return qBound<qreal>(-1.0, static_cast<qreal>(rawValue) / 32767.0, 1.0);
}
