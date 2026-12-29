/*
 * Copyright (c) 2015-2026 Alex Spataru <alex_spataru@outlook.com>
 *
 * SPDX-License-Identifier: MIT
 */

#ifndef _QJOYSTICKS_SCRIPTED_JOYSTICKS_H
#define _QJOYSTICKS_SCRIPTED_JOYSTICKS_H

#include <QJoysticks/JoystickBackend.h>

/**
 * @brief A backend whose devices and events come from code instead of hardware.
 *
 * Hand one to the QJoysticks constructor to test joystick handling with nothing attached:
 * attach() and detach() stand in for plugging and unplugging, and setAxis(), setButton() and
 * setPOV() produce the events a real device would. Nothing here touches SDL.
 */
class QJOYSTICKS_EXPORT ScriptedJoysticks : public QJoystickBackend {
  Q_OBJECT

public:
  explicit ScriptedJoysticks(QObject* parent = nullptr);
  ~ScriptedJoysticks() override;

  [[nodiscard]] bool available() const override;
  [[nodiscard]] int pollInterval() const override;
  [[nodiscard]] QMap<int, QJoystickDevice*> joysticks() override;
  [[nodiscard]] int rumbleCount() const;

  [[nodiscard]] int attach(
    const QString& name, const QString& guid, const int axes, const int buttons, const int povs);
  [[nodiscard]] int attachGamepad(const QString& name, const QString& guid, const QString& type);
  [[nodiscard]] bool detach(const int instanceID);
  [[nodiscard]] bool setAxis(const int instanceID, const int axis, const qreal value);
  [[nodiscard]] bool setButton(const int instanceID, const int button, const bool pressed);
  [[nodiscard]] bool setPOV(const int instanceID, const int pov, const int angle);

public slots:
  void setPollInterval(const int milliseconds) override;
  void rumble(const QJoystickRumble& request) override;

private:
  int m_nextInstance;
  int m_pollInterval;
  int m_rumbleCount;
  QMap<int, QJoystickDevice*> m_joysticks;
};

#endif
