/*
 * Copyright (c) 2015-2026 Alex Spataru <alex_spataru@outlook.com>
 *
 * SPDX-License-Identifier: MIT
 */

#ifndef _QJOYSTICKS_MAIN_H
#define _QJOYSTICKS_MAIN_H

#include <QHash>
#include <QJoysticks/JoysticksCommon.h>
#include <QObject>
#include <QStringList>

class QSettings;
class SDL_Joysticks;
class VirtualJoystick;
class QJoystickBackend;

/**
 * @brief Reads joysticks and gamepads and reports them to the application.
 *
 * Construct one and connect to its signals, or register it with a QML engine. Real devices
 * come from a backend: SDL3 by default, or any QJoystickBackend handed to the constructor
 * (ScriptedJoysticks, for tests). When the library is built with the virtual joystick, the
 * keyboard can stand in for a device.
 *
 * Each joystick has a numerical ID, its position in the device list, starting at 0. IDs are
 * reassigned when a joystick is attached or removed; use the instance ID or the GUID to follow
 * one device across those changes. The virtual joystick is always registered last.
 *
 * A device SDL knows as a gamepad reports in the gamepad layout (isGamepad()): six axes in a
 * fixed order and the buttons numbered by what they are, the same on every operating system,
 * with the D-pad as four buttons and no POV. gamepadAxisName() and gamepadButtonName() give
 * each number a name fit for a settings file. Any other device reports what its driver
 * reports, and its numbers mean something for that device on that system only.
 *
 * getInstance() keeps the 1.x behaviour: one shared object that remembers the blacklist in
 * QSettings. An object you construct yourself keeps the blacklist in memory unless
 * setBlacklistPersistent(true) is called.
 */
class QJOYSTICKS_EXPORT QJoysticks : public QObject {
  // clang-format off
  Q_OBJECT
  Q_PROPERTY(int count
             READ count
             NOTIFY countChanged)
  Q_PROPERTY(int nonBlacklistedCount
             READ nonBlacklistedCount
             NOTIFY countChanged)
  Q_PROPERTY(QStringList deviceNames
             READ deviceNames
             NOTIFY countChanged)
  Q_PROPERTY(bool available
             READ available
             CONSTANT)
  // clang-format on

signals:
  void countChanged();
  void enabledChanged(const bool enabled);
  void POVEvent(const QJoystickPOVEvent& event);
  void axisEvent(const QJoystickAxisEvent& event);
  void buttonEvent(const QJoystickButtonEvent& event);
  void povChanged(const int js, const int pov, const int angle);
  void axisChanged(const int js, const int axis, const qreal value);
  void buttonChanged(const int js, const int button, const bool pressed);
  void joystickAdded(const QString& guid, const QString& name, const int instanceID);
  void joystickRemoved(const QString& guid, const QString& name, const int instanceID);

public:
  explicit QJoysticks(QObject* parent = nullptr);
  explicit QJoysticks(QJoystickBackend* backend, QObject* parent = nullptr);
  ~QJoysticks() override;

  QJoysticks(QJoysticks&&)                 = delete;
  QJoysticks(const QJoysticks&)            = delete;
  QJoysticks& operator=(QJoysticks&&)      = delete;
  QJoysticks& operator=(const QJoysticks&) = delete;

  [[nodiscard]] static QJoysticks* getInstance();

  [[nodiscard]] int count() const;
  [[nodiscard]] bool available() const;
  [[nodiscard]] int pollInterval() const;
  [[nodiscard]] int nonBlacklistedCount() const;
  [[nodiscard]] bool blacklistPersistent() const;
  [[nodiscard]] QStringList deviceNames() const;

  [[nodiscard]] Q_INVOKABLE int getPOV(const int index, const int pov) const;
  [[nodiscard]] Q_INVOKABLE double getAxis(const int index, const int axis) const;
  [[nodiscard]] Q_INVOKABLE bool getButton(const int index, const int button) const;

  [[nodiscard]] Q_INVOKABLE int getNumAxes(const int index) const;
  [[nodiscard]] Q_INVOKABLE int getNumPOVs(const int index) const;
  [[nodiscard]] Q_INVOKABLE int getNumButtons(const int index) const;
  [[nodiscard]] Q_INVOKABLE bool isBlacklisted(const int index) const;
  [[nodiscard]] Q_INVOKABLE bool joystickExists(const int index) const;
  [[nodiscard]] Q_INVOKABLE QString getName(const int index) const;
  [[nodiscard]] Q_INVOKABLE QString getGuid(const int index) const;
  [[nodiscard]] Q_INVOKABLE int getInstanceId(const int index) const;
  [[nodiscard]] Q_INVOKABLE int indexOfInstance(const int instanceID) const;
  [[nodiscard]] Q_INVOKABLE int indexOfGuid(const QString& guid) const;

  [[nodiscard]] Q_INVOKABLE bool isGamepad(const int index) const;
  [[nodiscard]] Q_INVOKABLE int getVendor(const int index) const;
  [[nodiscard]] Q_INVOKABLE int getProduct(const int index) const;
  [[nodiscard]] Q_INVOKABLE QString getType(const int index) const;
  [[nodiscard]] Q_INVOKABLE bool hasButton(const int index, const int button) const;
  [[nodiscard]] Q_INVOKABLE QString getButtonLabel(const int index, const int button) const;

  [[nodiscard]] static QString gamepadAxisName(const int axis);
  [[nodiscard]] static QString gamepadButtonName(const int button);

  [[nodiscard]] QJoystickBackend* backend() const;
  [[nodiscard]] SDL_Joysticks* sdlJoysticks() const;
  [[nodiscard]] VirtualJoystick* virtualJoystick() const;
  [[nodiscard]] QJoystickDevice* getInputDevice(const int index) const;
  [[nodiscard]] QList<QJoystickDevice*> inputDevices() const;

public slots:
  void updateInterfaces();
  void setPollInterval(const int milliseconds);
  void setBlacklistPersistent(const bool persistent);
  void setVirtualJoystickRange(const qreal range);
  void setVirtualJoystickEnabled(const bool enabled);
  void setVirtualJoystickAxisSensibility(const qreal sensibility);
  void setSortJoysticksByBlacklistState(const bool sort);
  void setBlacklisted(const int index, const bool blacklisted);
  void rumble(const int index, const qreal strength, const int milliseconds);

private slots:
  void onPOVEvent(const QJoystickPOVEvent& e);
  void onAxisEvent(const QJoystickAxisEvent& e);
  void onButtonEvent(const QJoystickButtonEvent& e);

private:
  void wireBackend();
  [[nodiscard]] bool storedBlacklist(const QString& name) const;
  [[nodiscard]] QJoystickDevice* registered(const QJoystickDevice* device) const;

private:
  bool m_sortJoysticks;

  QSettings* m_settings;
  QJoystickBackend* m_backend;
  SDL_Joysticks* m_sdlJoysticks;
  VirtualJoystick* m_virtualJoystick;

  QHash<QString, bool> m_blacklist;
  QList<QJoystickDevice*> m_devices;
};

#endif
