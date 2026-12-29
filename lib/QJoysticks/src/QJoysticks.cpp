/*
 * Copyright (c) 2015-2026 Alex Spataru <alex_spataru@outlook.com>
 *
 * SPDX-License-Identifier: MIT
 */

#include <QJoysticks.h>

#include <QJoysticks/JoystickBackend.h>
#include <QSettings>
#include <utility>

#ifdef QJOYSTICKS_SDL
#  include <QJoysticks/SDL_Joysticks.h>
#endif

#ifdef QJOYSTICKS_VIRTUAL_JOYSTICK
#  include <QJoysticks/VirtualJoystick.h>
#endif

//--------------------------------------------------------------------------------------------------
// Constructors & destructor
//--------------------------------------------------------------------------------------------------

/**
 * @brief Constructs the system on the SDL backend. In a build without SDL there is no backend
 *        and available() is false; only the virtual joystick, when built, can report input.
 */
QJoysticks::QJoysticks(QObject* parent)
  : QObject(parent)
  , m_sortJoysticks(false)
  , m_settings(nullptr)
  , m_backend(nullptr)
  , m_sdlJoysticks(nullptr)
  , m_virtualJoystick(nullptr)
{
#ifdef QJOYSTICKS_SDL
  m_sdlJoysticks = new SDL_Joysticks(this);
  m_backend      = m_sdlJoysticks;
#endif

  wireBackend();
}

/**
 * @brief Constructs the system on a backend the caller provides and takes ownership of it.
 */
QJoysticks::QJoysticks(QJoystickBackend* backend, QObject* parent)
  : QObject(parent)
  , m_sortJoysticks(false)
  , m_settings(nullptr)
  , m_backend(backend)
  , m_sdlJoysticks(nullptr)
  , m_virtualJoystick(nullptr)
{
  if (m_backend)
    m_backend->setParent(this);

  wireBackend();
}

/**
 * @brief The backend, the virtual joystick and the settings are children and go with the
 *        object; the device list is cleared first so nothing reads a device mid-teardown.
 */
QJoysticks::~QJoysticks()
{
  m_devices.clear();
}

/**
 * @brief Returns the shared instance, created on first use with the 1.x defaults: the SDL
 *        backend and a blacklist remembered in QSettings. New code can construct its own
 *        object instead and decide its lifetime.
 */
QJoysticks* QJoysticks::getInstance()
{
  static QJoysticks joysticks;
  joysticks.setBlacklistPersistent(true);
  return &joysticks;
}

/**
 * @brief Connects the backend and the virtual joystick to this object, then registers the
 *        devices the backend already has. enabledChanged() is relayed after the device list
 *        was rebuilt, so a listener already finds the virtual joystick in it, or gone from it.
 */
void QJoysticks::wireBackend()
{
  if (m_backend) {
    connect(m_backend, &QJoystickBackend::POVEvent, this, &QJoysticks::POVEvent);
    connect(m_backend, &QJoystickBackend::axisEvent, this, &QJoysticks::axisEvent);
    connect(m_backend, &QJoystickBackend::buttonEvent, this, &QJoysticks::buttonEvent);
    connect(m_backend, &QJoystickBackend::countChanged, this, &QJoysticks::updateInterfaces);
    connect(m_backend, &QJoystickBackend::joystickAdded, this, &QJoysticks::joystickAdded);
    connect(m_backend, &QJoystickBackend::joystickRemoved, this, &QJoysticks::joystickRemoved);
  }

#ifdef QJOYSTICKS_VIRTUAL_JOYSTICK
  m_virtualJoystick = new VirtualJoystick(this);
  connect(m_virtualJoystick, &VirtualJoystick::povEvent, this, &QJoysticks::POVEvent);
  connect(m_virtualJoystick, &VirtualJoystick::axisEvent, this, &QJoysticks::axisEvent);
  connect(m_virtualJoystick, &VirtualJoystick::buttonEvent, this, &QJoysticks::buttonEvent);
  connect(m_virtualJoystick, &VirtualJoystick::enabledChanged, this, &QJoysticks::updateInterfaces);
  connect(m_virtualJoystick, &VirtualJoystick::enabledChanged, this, [this] {
    Q_EMIT enabledChanged(m_virtualJoystick->joystickEnabled());
  });
#endif

  connect(this, &QJoysticks::POVEvent, this, &QJoysticks::onPOVEvent);
  connect(this, &QJoysticks::axisEvent, this, &QJoysticks::onAxisEvent);
  connect(this, &QJoysticks::buttonEvent, this, &QJoysticks::onButtonEvent);

  updateInterfaces();
}

//--------------------------------------------------------------------------------------------------
// System state
//--------------------------------------------------------------------------------------------------

/**
 * @brief Returns the number of registered joysticks, blacklisted ones and the virtual
 *        joystick (when enabled) included.
 */
int QJoysticks::count() const
{
  return static_cast<int>(m_devices.count());
}

/**
 * @brief Returns true when the backend started and real joysticks can be read.
 */
bool QJoysticks::available() const
{
  return m_backend && m_backend->available();
}

/**
 * @brief Returns the time between two backend polls in milliseconds, or 0 without a backend.
 */
int QJoysticks::pollInterval() const
{
  return m_backend ? m_backend->pollInterval() : 0;
}

/**
 * @brief Returns the number of joysticks that are not blacklisted.
 */
int QJoysticks::nonBlacklistedCount() const
{
  int enabled = 0;
  for (const auto* device : m_devices)
    if (!device->blacklisted)
      ++enabled;

  return enabled;
}

/**
 * @brief Returns true when the blacklist is remembered in QSettings.
 */
bool QJoysticks::blacklistPersistent() const
{
  return m_settings != nullptr;
}

/**
 * @brief Returns the names of all registered joysticks, in ID order.
 */
QStringList QJoysticks::deviceNames() const
{
  QStringList names;
  for (const auto* device : m_devices)
    names.append(device->name);

  return names;
}

//--------------------------------------------------------------------------------------------------
// Joystick state
//--------------------------------------------------------------------------------------------------

/**
 * @brief Returns the angle of a POV in degrees, or -1 when it is centered or does not exist.
 */
int QJoysticks::getPOV(const int index, const int pov) const
{
  const auto* device = getInputDevice(index);
  if (!device || pov < 0 || pov >= device->povs.count())
    return -1;

  return device->povs.at(pov);
}

/**
 * @brief Returns the value of an axis, or 0 when it does not exist.
 */
double QJoysticks::getAxis(const int index, const int axis) const
{
  const auto* device = getInputDevice(index);
  if (!device || axis < 0 || axis >= device->axes.count())
    return 0;

  return device->axes.at(axis);
}

/**
 * @brief Returns the state of a button, or false when it does not exist.
 */
bool QJoysticks::getButton(const int index, const int button) const
{
  const auto* device = getInputDevice(index);
  if (!device || button < 0 || button >= device->buttons.count())
    return false;

  return device->buttons.at(button);
}

/**
 * @brief Returns the number of axes of a joystick, or -1 when it does not exist.
 */
int QJoysticks::getNumAxes(const int index) const
{
  const auto* device = getInputDevice(index);
  return device ? static_cast<int>(device->axes.count()) : -1;
}

/**
 * @brief Returns the number of POVs of a joystick, or -1 when it does not exist.
 */
int QJoysticks::getNumPOVs(const int index) const
{
  const auto* device = getInputDevice(index);
  return device ? static_cast<int>(device->povs.count()) : -1;
}

/**
 * @brief Returns the number of buttons of a joystick, or -1 when it does not exist.
 */
int QJoysticks::getNumButtons(const int index) const
{
  const auto* device = getInputDevice(index);
  return device ? static_cast<int>(device->buttons.count()) : -1;
}

/**
 * @brief Returns true when the joystick is blacklisted or does not exist.
 */
bool QJoysticks::isBlacklisted(const int index) const
{
  const auto* device = getInputDevice(index);
  return device ? device->blacklisted : true;
}

/**
 * @brief Returns true when a joystick is registered under the given ID.
 */
bool QJoysticks::joystickExists(const int index) const
{
  return index >= 0 && index < count();
}

/**
 * @brief Returns the name of a joystick, or "Invalid Joystick" when it does not exist.
 */
QString QJoysticks::getName(const int index) const
{
  const auto* device = getInputDevice(index);
  return device ? device->name : QStringLiteral("Invalid Joystick");
}

/**
 * @brief Returns the GUID of a joystick, empty when it has none or does not exist.
 */
QString QJoysticks::getGuid(const int index) const
{
  const auto* device = getInputDevice(index);
  return device ? device->guid : QString();
}

/**
 * @brief Returns the instance ID of a joystick, or -1 when it does not exist.
 */
int QJoysticks::getInstanceId(const int index) const
{
  const auto* device = getInputDevice(index);
  return device ? device->instanceID : -1;
}

/**
 * @brief Returns the ID of the joystick with the given instance ID, or -1.
 */
int QJoysticks::indexOfInstance(const int instanceID) const
{
  for (int i = 0; i < count(); ++i)
    if (m_devices.at(i)->instanceID == instanceID)
      return i;

  return -1;
}

/**
 * @brief Returns the ID of the first joystick with the given GUID, or -1. Two devices of the
 *        same model share a GUID; tell them apart by instance ID.
 */
int QJoysticks::indexOfGuid(const QString& guid) const
{
  if (guid.isEmpty())
    return -1;

  for (int i = 0; i < count(); ++i)
    if (m_devices.at(i)->guid == guid)
      return i;

  return -1;
}

//--------------------------------------------------------------------------------------------------
// Gamepad layout
//--------------------------------------------------------------------------------------------------

/**
 * @brief Returns true when the joystick reports in the gamepad layout, false when it reports
 *        the raw inputs of its driver or does not exist.
 */
bool QJoysticks::isGamepad(const int index) const
{
  const auto* device = getInputDevice(index);
  return device && device->gamepad;
}

/**
 * @brief Returns the USB vendor id of a joystick, or 0 when it is unknown or does not exist.
 */
int QJoysticks::getVendor(const int index) const
{
  const auto* device = getInputDevice(index);
  return device ? device->vendor : 0;
}

/**
 * @brief Returns the USB product id of a joystick, or 0 when it is unknown or does not exist.
 */
int QJoysticks::getProduct(const int index) const
{
  const auto* device = getInputDevice(index);
  return device ? device->product : 0;
}

/**
 * @brief Returns the kind of a gamepad as SDL names it ("xboxone", "ps5", "switchpro",
 *        "standard"), or an empty string for a device that is not in the gamepad layout.
 */
QString QJoysticks::getType(const int index) const
{
  const auto* device = getInputDevice(index);
  return device ? device->type : QString();
}

/**
 * @brief Returns true when the joystick has the button. A gamepad always reports the full
 *        gamepad button list, so this is how to tell which of them the pad really has.
 */
bool QJoysticks::hasButton(const int index, const int button) const
{
  const auto* device = getInputDevice(index);
  if (!device || button < 0 || button >= device->buttons.count())
    return false;

  if (!device->gamepad || button >= device->buttonsPresent.count())
    return !device->gamepad;

  return device->buttonsPresent.at(button);
}

/**
 * @brief Returns what is printed on a gamepad button ("A", "Cross"), or an empty string when
 *        that is unknown, which it is for every button but the four face buttons.
 */
QString QJoysticks::getButtonLabel(const int index, const int button) const
{
  const auto* device = getInputDevice(index);
  if (!device || button < 0 || button >= device->buttonLabels.count())
    return QString();

  return device->buttonLabels.at(button);
}

/**
 * @brief Returns the name of an axis of the gamepad layout ("leftx", "righttrigger"), or an
 *        empty string for another number or in a build without SDL.
 */
QString QJoysticks::gamepadAxisName(const int axis)
{
#ifdef QJOYSTICKS_SDL
  return SDL_Joysticks::gamepadAxisName(axis);
#else
  Q_UNUSED(axis);
  return QString();
#endif
}

/**
 * @brief Returns the name of a button of the gamepad layout ("a", "dpup", "leftshoulder"), or
 *        an empty string for another number or in a build without SDL.
 */
QString QJoysticks::gamepadButtonName(const int button)
{
#ifdef QJOYSTICKS_SDL
  return SDL_Joysticks::gamepadButtonName(button);
#else
  Q_UNUSED(button);
  return QString();
#endif
}

//--------------------------------------------------------------------------------------------------
// Component access
//--------------------------------------------------------------------------------------------------

/**
 * @brief Returns the backend in use, or nullptr.
 */
QJoystickBackend* QJoysticks::backend() const
{
  return m_backend;
}

/**
 * @brief Returns the SDL backend, or nullptr when another backend (or none) is in use.
 */
SDL_Joysticks* QJoysticks::sdlJoysticks() const
{
  return m_sdlJoysticks;
}

/**
 * @brief Returns the virtual joystick, or nullptr when the library was built without it.
 */
VirtualJoystick* QJoysticks::virtualJoystick() const
{
  return m_virtualJoystick;
}

/**
 * @brief Returns the device registered under the given ID, or nullptr.
 */
QJoystickDevice* QJoysticks::getInputDevice(const int index) const
{
  return joystickExists(index) ? m_devices.at(index) : nullptr;
}

/**
 * @brief Returns every registered device, in ID order. The pointers are valid until the next
 *        countChanged().
 */
QList<QJoystickDevice*> QJoysticks::inputDevices() const
{
  return m_devices;
}

//--------------------------------------------------------------------------------------------------
// Configuration
//--------------------------------------------------------------------------------------------------

/**
 * @brief Rebuilds the device list from the backend and the virtual joystick, applies the
 *        blacklist and reassigns the IDs. Runs whenever a joystick is attached or removed.
 */
void QJoysticks::updateInterfaces()
{
  QList<QJoystickDevice*> found;
  if (m_backend) {
    const auto attached = m_backend->joysticks();
    for (auto* device : attached)
      found.append(device);
  }

#ifdef QJOYSTICKS_VIRTUAL_JOYSTICK
  if (m_virtualJoystick && m_virtualJoystick->joystickEnabled())
    found.append(m_virtualJoystick->joystick());
#endif

  for (auto* device : std::as_const(found))
    device->blacklisted = storedBlacklist(device->name);

  m_devices.clear();
  for (auto* device : std::as_const(found))
    if (!m_sortJoysticks || !device->blacklisted)
      m_devices.append(device);

  for (auto* device : std::as_const(found))
    if (m_sortJoysticks && device->blacklisted)
      m_devices.append(device);

  for (int i = 0; i < count(); ++i)
    m_devices.at(i)->id = i;

  Q_EMIT countChanged();
}

/**
 * @brief Changes the time between two backend polls. Zero or less stops polling, which idles
 *        the backend while joystick input is not wanted.
 */
void QJoysticks::setPollInterval(const int milliseconds)
{
  if (m_backend)
    m_backend->setPollInterval(milliseconds);
}

/**
 * @brief Chooses where the blacklist lives: in QSettings, under the application's
 *        organization and name, or in memory only. Entries are carried over in both
 *        directions, so a device does not change state because the storage did.
 */
void QJoysticks::setBlacklistPersistent(const bool persistent)
{
  if (persistent == blacklistPersistent())
    return;

  if (!persistent) {
    const auto names = m_settings->childKeys();
    for (const auto& name : names)
      m_blacklist.insert(name, m_settings->value(name).toBool());

    delete m_settings;
    m_settings = nullptr;
    return;
  }

  m_settings = new QSettings(this);
  m_settings->beginGroup(QStringLiteral("Blacklisted Joysticks"));
  for (auto it = m_blacklist.constBegin(); it != m_blacklist.constEnd(); ++it)
    m_settings->setValue(it.key(), it.value());

  updateInterfaces();
}

/**
 * @brief Changes the axis range of the virtual joystick (at most 1, for -1 to 1).
 */
void QJoysticks::setVirtualJoystickRange(const qreal range)
{
#ifdef QJOYSTICKS_VIRTUAL_JOYSTICK
  m_virtualJoystick->setAxisRange(range);
#else
  Q_UNUSED(range);
#endif
}

/**
 * @brief Enables or disables the virtual joystick and reports a change with enabledChanged().
 *        Does nothing in a build without it.
 */
void QJoysticks::setVirtualJoystickEnabled(const bool enabled)
{
#ifdef QJOYSTICKS_VIRTUAL_JOYSTICK
  m_virtualJoystick->setJoystickEnabled(enabled);
#else
  Q_UNUSED(enabled);
#endif
}

/**
 * @brief Changes how fast a held key moves a virtual joystick axis, from 0 to 1.
 */
void QJoysticks::setVirtualJoystickAxisSensibility(const qreal sensibility)
{
#ifdef QJOYSTICKS_VIRTUAL_JOYSTICK
  m_virtualJoystick->setAxisSensibility(qBound<qreal>(0.0, sensibility, 1.0));
#else
  Q_UNUSED(sensibility);
#endif
}

/**
 * @brief When @p sort is true, blacklisted joysticks are listed after the enabled ones.
 */
void QJoysticks::setSortJoysticksByBlacklistState(const bool sort)
{
  if (m_sortJoysticks == sort)
    return;

  m_sortJoysticks = sort;
  updateInterfaces();
}

/**
 * @brief Blacklists or whitelists a joystick. Blacklisting first puts every axis at 0, every
 *        button released and every POV centered, in the stored state and in a report, so
 *        neither a getter nor anything downstream is left holding the last live value of a
 *        device that just went silent.
 */
void QJoysticks::setBlacklisted(const int index, const bool blacklisted)
{
  auto* device = getInputDevice(index);
  if (!device)
    return;

  if (blacklisted) {
    device->axes.fill(0.0);
    device->buttons.fill(false);
    device->povs.fill(-1);

    for (int i = 0; i < device->axes.count(); ++i)
      Q_EMIT axisChanged(index, i, 0);

    for (int i = 0; i < device->buttons.count(); ++i)
      Q_EMIT buttonChanged(index, i, false);

    for (int i = 0; i < device->povs.count(); ++i)
      Q_EMIT povChanged(index, i, -1);
  }

  const bool changed = device->blacklisted != blacklisted;

  m_blacklist.insert(device->name, blacklisted);
  if (m_settings)
    m_settings->setValue(device->name, blacklisted);

  device->blacklisted = blacklisted;
  if (changed)
    updateInterfaces();
}

/**
 * @brief Rumbles a joystick at a strength from 0 to 1 for the given time. Does nothing for a
 *        blacklisted joystick or one that cannot rumble.
 */
void QJoysticks::rumble(const int index, const qreal strength, const int milliseconds)
{
  auto* device = getInputDevice(index);
  if (!m_backend || !device || device->blacklisted || milliseconds <= 0)
    return;

  QJoystickRumble request;
  request.joystick = device;
  request.strength = strength;
  request.length   = static_cast<uint>(milliseconds);
  m_backend->rumble(request);
}

//--------------------------------------------------------------------------------------------------
// Event handling
//--------------------------------------------------------------------------------------------------

/**
 * @brief Stores a POV change and reports it by ID, unless the device is unknown, blacklisted
 *        or has no such POV.
 */
void QJoysticks::onPOVEvent(const QJoystickPOVEvent& e)
{
  auto* device = registered(e.joystick);
  if (!device || device->blacklisted || e.pov < 0 || e.pov >= device->povs.count())
    return;

  device->povs[e.pov] = e.angle;
  Q_EMIT povChanged(device->id, e.pov, e.angle);
}

/**
 * @brief Stores an axis change and reports it by ID, unless the device is unknown,
 *        blacklisted or has no such axis.
 */
void QJoysticks::onAxisEvent(const QJoystickAxisEvent& e)
{
  auto* device = registered(e.joystick);
  if (!device || device->blacklisted || e.axis < 0 || e.axis >= device->axes.count())
    return;

  device->axes[e.axis] = e.value;
  Q_EMIT axisChanged(device->id, e.axis, e.value);
}

/**
 * @brief Stores a button change and reports it by ID, unless the device is unknown,
 *        blacklisted or has no such button.
 */
void QJoysticks::onButtonEvent(const QJoystickButtonEvent& e)
{
  auto* device = registered(e.joystick);
  if (!device || device->blacklisted || e.button < 0 || e.button >= device->buttons.count())
    return;

  device->buttons[e.button] = e.pressed;
  Q_EMIT buttonChanged(device->id, e.button, e.pressed);
}

//--------------------------------------------------------------------------------------------------
// Helpers
//--------------------------------------------------------------------------------------------------

/**
 * @brief Returns the blacklist entry for a device name: from QSettings when the blacklist is
 *        persistent, from memory otherwise. A name never seen is not blacklisted.
 */
bool QJoysticks::storedBlacklist(const QString& name) const
{
  if (m_settings)
    return m_settings->value(name, m_blacklist.value(name, false)).toBool();

  return m_blacklist.value(name, false);
}

/**
 * @brief Returns the device an event points at when it is in the device list, or nullptr.
 *        The pointer is compared, never dereferenced, so an event that outlived its device
 *        is dropped safely.
 */
QJoystickDevice* QJoysticks::registered(const QJoystickDevice* device) const
{
  for (auto* candidate : m_devices)
    if (candidate == device)
      return candidate;

  return nullptr;
}
