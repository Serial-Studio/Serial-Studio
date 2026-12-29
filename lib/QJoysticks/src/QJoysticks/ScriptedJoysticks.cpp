/*
 * Copyright (c) 2015-2026 Alex Spataru <alex_spataru@outlook.com>
 *
 * SPDX-License-Identifier: MIT
 */

#include <QJoysticks/ScriptedJoysticks.h>

//--------------------------------------------------------------------------------------------------
// Constructor & destructor
//--------------------------------------------------------------------------------------------------

/**
 * @brief Constructs a backend with no devices. Instance ids start at 1, as SDL's do.
 */
ScriptedJoysticks::ScriptedJoysticks(QObject* parent)
  : QJoystickBackend(parent), m_nextInstance(1), m_pollInterval(0), m_rumbleCount(0)
{}

/**
 * @brief Deletes the devices still attached.
 */
ScriptedJoysticks::~ScriptedJoysticks()
{
  qDeleteAll(m_joysticks);
  m_joysticks.clear();
}

//--------------------------------------------------------------------------------------------------
// Backend interface
//--------------------------------------------------------------------------------------------------

/**
 * @brief Always available: there is no input stack to fail.
 */
bool ScriptedJoysticks::available() const
{
  return true;
}

/**
 * @brief Returns the last interval a host asked for. Nothing is polled here; the value is
 *        kept so a test can check that the host asked.
 */
int ScriptedJoysticks::pollInterval() const
{
  return m_pollInterval;
}

/**
 * @brief Returns the attached joysticks keyed by their position, in the order they were
 *        attached. The position is written to each device's `id`.
 */
QMap<int, QJoystickDevice*> ScriptedJoysticks::joysticks()
{
  int index = 0;
  QMap<int, QJoystickDevice*> list;
  for (auto it = m_joysticks.begin(); it != m_joysticks.end(); ++it) {
    it.value()->id = index;
    list.insert(index, it.value());
    ++index;
  }

  return list;
}

/**
 * @brief Returns how many rumble requests named an attached device.
 */
int ScriptedJoysticks::rumbleCount() const
{
  return m_rumbleCount;
}

/**
 * @brief Records the requested poll interval.
 */
void ScriptedJoysticks::setPollInterval(const int milliseconds)
{
  m_pollInterval = milliseconds;
}

/**
 * @brief Counts the request when it names an attached device.
 */
void ScriptedJoysticks::rumble(const QJoystickRumble& request)
{
  if (request.joystick && m_joysticks.contains(request.joystick->instanceID))
    ++m_rumbleCount;
}

//--------------------------------------------------------------------------------------------------
// Scripting
//--------------------------------------------------------------------------------------------------

/**
 * @brief Attaches a joystick with the given shape and returns its instance id. Negative
 *        counts are treated as zero.
 */
int ScriptedJoysticks::attach(
  const QString& name, const QString& guid, const int axes, const int buttons, const int povs)
{
  const int instanceID = m_nextInstance++;

  auto* device       = new QJoystickDevice;
  device->instanceID = instanceID;
  device->name       = name;
  device->guid       = guid;
  device->povs       = QList<int>(static_cast<qsizetype>(qMax(0, povs)), -1);
  device->axes       = QList<double>(static_cast<qsizetype>(qMax(0, axes)), 0.0);
  device->buttons    = QList<bool>(static_cast<qsizetype>(qMax(0, buttons)), false);

  m_joysticks.insert(instanceID, device);

  Q_EMIT countChanged();
  Q_EMIT joystickAdded(guid, name, instanceID);
  return instanceID;
}

/**
 * @brief Attaches a device in the gamepad layout and returns its instance id: the six gamepad
 *        axes, every gamepad button present, no POV, and A, B, X and Y on the face buttons.
 */
int ScriptedJoysticks::attachGamepad(const QString& name, const QString& guid, const QString& type)
{
  const int instanceID = m_nextInstance++;

  auto* device           = new QJoystickDevice;
  device->instanceID     = instanceID;
  device->name           = name;
  device->guid           = guid;
  device->type           = type;
  device->gamepad        = true;
  device->axes           = QList<double>(kQJoysticksGamepadAxes, 0.0);
  device->buttons        = QList<bool>(kQJoysticksGamepadButtons, false);
  device->buttonsPresent = QList<bool>(kQJoysticksGamepadButtons, true);
  device->buttonLabels   = QStringList(kQJoysticksGamepadButtons, QString());
  device->buttonLabels.replace(0, QStringLiteral("A"));
  device->buttonLabels.replace(1, QStringLiteral("B"));
  device->buttonLabels.replace(2, QStringLiteral("X"));
  device->buttonLabels.replace(3, QStringLiteral("Y"));

  m_joysticks.insert(instanceID, device);

  Q_EMIT countChanged();
  Q_EMIT joystickAdded(guid, name, instanceID);
  return instanceID;
}

/**
 * @brief Detaches a joystick. Returns false when the instance id is not attached. The device
 *        object is deleted only after countChanged() has let listeners drop their pointer.
 */
bool ScriptedJoysticks::detach(const int instanceID)
{
  auto* removed = m_joysticks.take(instanceID);
  if (!removed)
    return false;

  const auto guid = removed->guid;
  const auto name = removed->name;

  Q_EMIT countChanged();
  Q_EMIT joystickRemoved(guid, name, instanceID);

  delete removed;
  return true;
}

/**
 * @brief Moves an axis, as a device would. Returns false when the device is not attached; an
 *        axis number the device does not have is sent anyway, because a real device can do
 *        that and the receiver has to cope.
 */
bool ScriptedJoysticks::setAxis(const int instanceID, const int axis, const qreal value)
{
  auto* device = m_joysticks.value(instanceID, nullptr);
  if (!device)
    return false;

  QJoystickAxisEvent event;
  event.joystick = device;
  event.axis     = axis;
  event.value    = qBound<qreal>(-1.0, value, 1.0);

  Q_EMIT axisEvent(event);
  return true;
}

/**
 * @brief Presses or releases a button. Returns false when the device is not attached.
 */
bool ScriptedJoysticks::setButton(const int instanceID, const int button, const bool pressed)
{
  auto* device = m_joysticks.value(instanceID, nullptr);
  if (!device)
    return false;

  QJoystickButtonEvent event;
  event.joystick = device;
  event.button   = button;
  event.pressed  = pressed;

  Q_EMIT buttonEvent(event);
  return true;
}

/**
 * @brief Turns a POV to an angle in degrees, or -1 for centered. Returns false when the
 *        device is not attached.
 */
bool ScriptedJoysticks::setPOV(const int instanceID, const int pov, const int angle)
{
  auto* device = m_joysticks.value(instanceID, nullptr);
  if (!device)
    return false;

  QJoystickPOVEvent event;
  event.joystick = device;
  event.pov      = pov;
  event.angle    = angle;

  Q_EMIT POVEvent(event);
  return true;
}
