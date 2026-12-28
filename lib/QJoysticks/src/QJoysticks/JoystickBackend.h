/*
 * Copyright (c) 2015-2026 Alex Spataru <alex_spataru@outlook.com>
 *
 * SPDX-License-Identifier: MIT
 */

#ifndef _QJOYSTICKS_BACKEND_H
#define _QJOYSTICKS_BACKEND_H

#include <QJoysticks/JoysticksCommon.h>
#include <QMap>
#include <QObject>

/**
 * @brief A source of joystick devices and events.
 *
 * QJoysticks reads every real device through one backend. SDL_Joysticks is the backend used
 * by default; ScriptedJoysticks produces the same events from code, so an application can
 * test its joystick handling with no hardware attached.
 *
 * A backend owns its QJoystickDevice objects. A device pointer stays valid until the backend
 * emits countChanged() for the removal of that device.
 */
class QJOYSTICKS_EXPORT QJoystickBackend : public QObject {
  Q_OBJECT

signals:
  void countChanged();
  void POVEvent(const QJoystickPOVEvent& event);
  void axisEvent(const QJoystickAxisEvent& event);
  void buttonEvent(const QJoystickButtonEvent& event);
  void joystickAdded(const QString& guid, const QString& name, const int instanceID);
  void joystickRemoved(const QString& guid, const QString& name, const int instanceID);

public:
  explicit QJoystickBackend(QObject* parent = nullptr);
  ~QJoystickBackend() override;

  [[nodiscard]] virtual bool available() const                  = 0;
  [[nodiscard]] virtual int pollInterval() const                = 0;
  [[nodiscard]] virtual QMap<int, QJoystickDevice*> joysticks() = 0;

  [[nodiscard]] static int hatAngle(const int hatMask);
  [[nodiscard]] static qreal axisValue(const int rawValue);

public slots:
  virtual void setPollInterval(const int milliseconds) = 0;
  virtual void rumble(const QJoystickRumble& request)  = 0;
};

#endif
