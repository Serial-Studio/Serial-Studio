/*
 * Serial Studio - https://serial-studio.com/
 *
 * Copyright (C) 2020-2026 Alex Spataru <https://aspatru.com>
 *
 * SPDX-License-Identifier: LicenseRef-SerialStudio-Commercial
 */

#pragma once

#include <QElapsedTimer>
#include <QHash>
#include <QObject>
#include <QSettings>
#include <QTimer>
#include <QVariantList>
#include <vector>

#include "Core/Bus/Subscription.h"
#include "UI/Joysticks/JoystickOnConnect.h"
#include "UI/Joysticks/JoystickRouter.h"
#include "UI/Joysticks/JoystickRumble.h"
#include "UI/Widgets/Output/ControlRegistry.h"

class QJoysticks;

namespace UI {

/**
 * @brief Joystick control of output controls (spec 0140): the attached joysticks, which slot
 *        each one fills, the arming switch, and Learn. Input reaches a control only through
 *        the router and the control registry it owns. Nothing is started until the dialog
 *        opens or control is armed. GUI thread only.
 */
class Joysticks : public QObject {
  // clang-format off
  Q_OBJECT
  Q_PROPERTY(bool available
             READ available
             NOTIFY devicesChanged)
  Q_PROPERTY(bool armed
             READ armed
             WRITE setArmed
             NOTIFY armedChanged)
  Q_PROPERTY(bool connected
             READ connected
             NOTIFY connectedChanged)
  Q_PROPERTY(bool learning
             READ learning
             NOTIFY learningChanged)
  Q_PROPERTY(int slotCount
             READ slotCount
             CONSTANT)
  Q_PROPERTY(int selectedDevice
             READ selectedDevice
             WRITE setSelectedDevice
             NOTIFY selectedDeviceChanged)
  Q_PROPERTY(QVariantList devices
             READ devices
             NOTIFY devicesChanged)
  Q_PROPERTY(QVariantMap device
             READ device
             NOTIFY deviceChanged)
  Q_PROPERTY(QVariantList axes
             READ axes
             NOTIFY readingsChanged)
  Q_PROPERTY(QVariantList buttons
             READ buttons
             NOTIFY readingsChanged)
  Q_PROPERTY(QVariantList hats
             READ hats
             NOTIFY readingsChanged)
  Q_PROPERTY(QVariantList bindings
             READ bindings
             NOTIFY bindingsChanged)
  Q_PROPERTY(QString onConnectNote
             READ onConnectNote
             NOTIFY onConnectNoteChanged)
  // clang-format on

signals:
  void armedChanged();
  void deviceChanged();
  void devicesChanged();
  void readingsChanged();
  void bindingsChanged();
  void learningChanged();
  void connectedChanged();
  void selectedDeviceChanged();
  void onConnectNoteChanged();
  void dialogRequested();

private:
  explicit Joysticks();
  Joysticks(Joysticks&&)                 = delete;
  Joysticks(const Joysticks&)            = delete;
  Joysticks& operator=(Joysticks&&)      = delete;
  Joysticks& operator=(const Joysticks&) = delete;

public:
  [[nodiscard]] static Joysticks& instance();

  [[nodiscard]] bool armed() const noexcept;
  [[nodiscard]] bool available() const;
  [[nodiscard]] bool connected() const;
  [[nodiscard]] bool learning() const noexcept;
  [[nodiscard]] int slotCount() const noexcept;
  [[nodiscard]] int selectedDevice() const noexcept;
  [[nodiscard]] QVariantMap device() const;
  [[nodiscard]] QVariantList devices() const;
  [[nodiscard]] QVariantList axes() const;
  [[nodiscard]] QVariantList buttons() const;
  [[nodiscard]] QVariantList hats() const;
  [[nodiscard]] QVariantList bindings() const;
  [[nodiscard]] QString onConnectNote() const;
  [[nodiscard]] JoystickRumbleVerdict rumble(int slot, double strength, int milliseconds);
  [[nodiscard]] Widgets::Output::ControlRegistry& controls() noexcept;

public slots:
  void setArmed(bool armed);
  void toggleArmed();
  void setDialogOpen(bool open);
  void setSelectedDevice(int index);
  void setDeviceSlot(int index, int slot);
  void setDeviceEnabled(int index, bool enabled);
  void learn(int groupId, int widgetId);
  void cancelLearn();
  void unbind(int groupId, int widgetId);
  void testRumble();

private slots:
  void refreshDevices();
  void onTick();
  void onConnectedChanged();
  void onConnectRequested();
  void decideOnConnect();
  void onPov(int js, int pov, int angle);
  void onAxis(int js, int axis, qreal value);
  void onButton(int js, int button, bool pressed);

private:
  struct Device {
    QString key;
    QString name;
    int instanceId;
    int slot;
    bool enabled;
    DataModel::JoystickLayout layout;
  };

  void start();
  void engage(bool armed);
  void stopRumbles();
  void checkArrivals(const std::vector<Device>& before);
  void warn(const JoystickOnConnectDecision& decision);
  [[nodiscard]] JoystickSeat seat(const Device& device) const;
  [[nodiscard]] JoystickOnConnectState onConnectState() const;
  void syncLayouts();
  void updateTimers();
  void snapshotAxes();
  void finishLearn(const DataModel::JoystickBinding& binding);
  void adoptDevice(std::vector<Device>& devices, int js);
  [[nodiscard]] int freeSlot(const std::vector<Device>& taken) const;
  [[nodiscard]] const Device* enabledDevice(int js) const;
  [[nodiscard]] int deviceInSlot(int slot) const;
  [[nodiscard]] QVariantList deviceButtons(int js) const;
  [[nodiscard]] QString bindingStatus(const DataModel::OutputWidget& widget) const;

private:
  bool m_linkUp;
  bool m_dialogOpen;
  int m_learnGroup;
  int m_learnWidget;
  int m_selectedDevice;
  QJoysticks* m_joysticks;
  QTimer m_tickTimer;
  QTimer m_readTimer;
  QTimer m_decideTimer;
  QSettings m_settings;
  QElapsedTimer m_tickClock;
  QElapsedTimer m_rumbleClock;
  std::vector<Device> m_devices;
  QHash<int, double> m_learnBaseline;
  Widgets::Output::ControlRegistry m_controls;
  JoystickRouter m_router;
  JoystickOnConnect m_onConnect;
  JoystickRumbleLimiter m_rumbles;
  Core::Bus::Subscription m_connectHook;
};

}  // namespace UI
