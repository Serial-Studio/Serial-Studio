/*
 * Copyright (c) 2015-2026 Alex Spataru <alex_spataru@outlook.com>
 *
 * SPDX-License-Identifier: MIT
 */

#ifndef _QJOYSTICKS_SDL_JOYSTICK_H
#define _QJOYSTICKS_SDL_JOYSTICK_H

#include <QJoysticks/JoystickBackend.h>
#include <QTimer>

union SDL_Event;
struct SDL_Gamepad;

/**
 * @brief Reads real joysticks and gamepads through SDL3.
 *
 * Only SDL's gamepad and joystick subsystems are started, so the class works against an SDL
 * built without video or audio. Events are polled from a timer on the thread that owns this
 * object, every 10 milliseconds unless setPollInterval() says otherwise. The poll drains the
 * whole SDL event queue: an application that reads SDL events itself must not also use this
 * class.
 *
 * A device SDL knows as a gamepad reports in the gamepad layout: axes in the standard order
 * (left X, left Y, right X, right Y, left trigger, right trigger), buttons numbered as SDL's
 * gamepad buttons with the D-pad among them, and no POVs. Any other joystick reports the raw
 * axes, buttons and POVs of its driver; no mapping is made up for it.
 */
class SDL_Joysticks : public QJoystickBackend {
  Q_OBJECT

public:
  explicit SDL_Joysticks(QObject* parent = nullptr);
  ~SDL_Joysticks() override;

  [[nodiscard]] bool available() const override;
  [[nodiscard]] int pollInterval() const override;
  [[nodiscard]] QMap<int, QJoystickDevice*> joysticks() override;

  [[nodiscard]] static QString gamepadAxisName(const int axis);
  [[nodiscard]] static QString gamepadButtonName(const int button);

public slots:
  void setPollInterval(const int milliseconds) override;
  void rumble(const QJoystickRumble& request) override;

private slots:
  void update();

private:
  void addJoystick(const int instanceID);
  void removeJoystick(const int instanceID);
  void handleEvent(const SDL_Event& event);
  void closeDevice(const int instanceID);
  void describeGamepad(QJoystickDevice* device, SDL_Gamepad* gamepad) const;
  [[nodiscard]] bool reportsRaw(const int instanceID) const;
  [[nodiscard]] QJoystickDevice* device(const int instanceID) const;
  [[nodiscard]] QJoystickPOVEvent getPOVEvent(const SDL_Event& event) const;
  [[nodiscard]] QJoystickAxisEvent getAxisEvent(const SDL_Event& event, const bool gamepad) const;
  [[nodiscard]] QJoystickButtonEvent getButtonEvent(const SDL_Event& event,
                                                    const bool gamepad) const;

private:
  bool m_available;
  QTimer m_timer;
  QMap<int, QJoystickDevice*> m_joysticks;
};

#endif
