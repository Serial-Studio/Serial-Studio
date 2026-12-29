/*
 * Copyright (c) 2015-2026 Alex Spataru <alex_spataru@outlook.com>
 *
 * SPDX-License-Identifier: MIT
 */

#include <QDebug>
#include <QJoysticks/SDL_Joysticks.h>
#include <SDL3/SDL.h>

//--------------------------------------------------------------------------------------------------
// Constants
//--------------------------------------------------------------------------------------------------

static constexpr int kDefaultPollIntervalMs = 10;
static constexpr int kMaxEventsPerPoll      = 512;
static constexpr int kGuidBufferSize        = 33;

static_assert(kQJoysticksGamepadAxes == SDL_GAMEPAD_AXIS_COUNT);
static_assert(kQJoysticksGamepadButtons == SDL_GAMEPAD_BUTTON_COUNT);

/**
 * @brief The text printed on a face button, or an empty string for a button SDL has no label
 *        for, which is every button that is not one of the four face buttons.
 */
[[nodiscard]] static QString faceLabel(const SDL_GamepadButtonLabel label)
{
  switch (label) {
    case SDL_GAMEPAD_BUTTON_LABEL_A:
      return QStringLiteral("A");
    case SDL_GAMEPAD_BUTTON_LABEL_B:
      return QStringLiteral("B");
    case SDL_GAMEPAD_BUTTON_LABEL_X:
      return QStringLiteral("X");
    case SDL_GAMEPAD_BUTTON_LABEL_Y:
      return QStringLiteral("Y");
    case SDL_GAMEPAD_BUTTON_LABEL_CROSS:
      return QStringLiteral("Cross");
    case SDL_GAMEPAD_BUTTON_LABEL_CIRCLE:
      return QStringLiteral("Circle");
    case SDL_GAMEPAD_BUTTON_LABEL_SQUARE:
      return QStringLiteral("Square");
    case SDL_GAMEPAD_BUTTON_LABEL_TRIANGLE:
      return QStringLiteral("Triangle");
    default:
      return QString();
  }
}

//--------------------------------------------------------------------------------------------------
// Constructor & destructor
//--------------------------------------------------------------------------------------------------

/**
 * @brief Starts SDL's gamepad subsystem (which brings up joysticks and events) and the poll
 *        timer. A failure leaves the backend unavailable and silent instead of ending the
 *        application, so a host with no usable input stack still runs.
 */
SDL_Joysticks::SDL_Joysticks(QObject* parent) : QJoystickBackend(parent), m_available(false)
{
  (void)SDL_SetHint(SDL_HINT_JOYSTICK_ALLOW_BACKGROUND_EVENTS, "1");

  m_available = SDL_InitSubSystem(SDL_INIT_GAMEPAD);
  if (!m_available) {
    qWarning() << "QJoysticks: cannot initialize SDL:" << SDL_GetError();
    return;
  }

  m_timer.setTimerType(Qt::PreciseTimer);
  m_timer.setInterval(kDefaultPollIntervalMs);
  connect(&m_timer, &QTimer::timeout, this, &SDL_Joysticks::update);
  m_timer.start();
}

/**
 * @brief Closes every device and gives back the subsystem reference taken in the constructor.
 *        SDL counts those references, so another SDL user in the process is left running.
 */
SDL_Joysticks::~SDL_Joysticks()
{
  m_timer.stop();

  const auto ids = m_joysticks.keys();
  for (const int instanceID : ids)
    closeDevice(instanceID);

  qDeleteAll(m_joysticks);
  m_joysticks.clear();

  if (m_available)
    SDL_QuitSubSystem(SDL_INIT_GAMEPAD);
}

//--------------------------------------------------------------------------------------------------
// Backend interface
//--------------------------------------------------------------------------------------------------

/**
 * @brief Returns true when SDL started and joysticks can be read.
 */
bool SDL_Joysticks::available() const
{
  return m_available;
}

/**
 * @brief Returns the time between two polls, in milliseconds.
 */
int SDL_Joysticks::pollInterval() const
{
  return m_timer.interval();
}

/**
 * @brief Returns the attached joysticks keyed by their position, in the order they were
 *        attached. The position is written to each device's `id`.
 */
QMap<int, QJoystickDevice*> SDL_Joysticks::joysticks()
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
 * @brief Returns SDL's name for a gamepad axis ("leftx", "righttrigger"), the one its mapping
 *        strings use, or an empty string for a number that is not a gamepad axis.
 */
QString SDL_Joysticks::gamepadAxisName(const int axis)
{
  if (axis < 0 || axis >= kQJoysticksGamepadAxes)
    return QString();

  return QString::fromLatin1(SDL_GetGamepadStringForAxis(static_cast<SDL_GamepadAxis>(axis)));
}

/**
 * @brief Returns SDL's name for a gamepad button ("a", "dpup", "leftshoulder"), or an empty
 *        string for a number that is not a gamepad button. "a" is the bottom face button
 *        whatever is printed on it.
 */
QString SDL_Joysticks::gamepadButtonName(const int button)
{
  if (button < 0 || button >= kQJoysticksGamepadButtons)
    return QString();

  return QString::fromLatin1(SDL_GetGamepadStringForButton(static_cast<SDL_GamepadButton>(button)));
}

/**
 * @brief Changes the time between two polls. Zero or less stops polling, which a host uses to
 *        idle the backend while joystick input is not wanted.
 */
void SDL_Joysticks::setPollInterval(const int milliseconds)
{
  if (!m_available)
    return;

  if (milliseconds <= 0) {
    m_timer.stop();
    return;
  }

  m_timer.setInterval(milliseconds);
  if (!m_timer.isActive())
    m_timer.start();
}

/**
 * @brief Rumbles the requested joystick, on both motors, for the requested time.
 */
void SDL_Joysticks::rumble(const QJoystickRumble& request)
{
  if (!m_available || !request.joystick)
    return;

  const auto id  = static_cast<SDL_JoystickID>(request.joystick->instanceID);
  auto* joystick = SDL_GetJoystickFromID(id);
  if (!joystick)
    return;

  const auto strength = static_cast<Uint16>(qBound<qreal>(0.0, request.strength, 1.0) * 0xFFFF);
  (void)SDL_RumbleJoystick(joystick, strength, strength, static_cast<Uint32>(request.length));
}

//--------------------------------------------------------------------------------------------------
// Event loop
//--------------------------------------------------------------------------------------------------

/**
 * @brief Drains the SDL event queue. The count is bounded so a device that floods the queue
 *        cannot hold the calling thread: what is left is read on the next poll.
 */
void SDL_Joysticks::update()
{
  SDL_Event event;
  int handled = 0;
  while (handled < kMaxEventsPerPoll && SDL_PollEvent(&event)) {
    handleEvent(event);
    ++handled;
  }
}

/**
 * @brief Translates one SDL event. A device open as a gamepad is reported from the gamepad
 *        events alone and any other device from the raw joystick events alone, so no input
 *        ever arrives twice or under two numbers.
 */
void SDL_Joysticks::handleEvent(const SDL_Event& event)
{
  switch (event.type) {
    case SDL_EVENT_JOYSTICK_ADDED:
      addJoystick(static_cast<int>(event.jdevice.which));
      break;
    case SDL_EVENT_JOYSTICK_REMOVED:
      removeJoystick(static_cast<int>(event.jdevice.which));
      break;
    case SDL_EVENT_JOYSTICK_AXIS_MOTION:
      if (reportsRaw(static_cast<int>(event.jaxis.which)))
        Q_EMIT axisEvent(getAxisEvent(event, false));

      break;
    case SDL_EVENT_GAMEPAD_AXIS_MOTION:
      Q_EMIT axisEvent(getAxisEvent(event, true));
      break;
    case SDL_EVENT_JOYSTICK_BUTTON_DOWN:
    case SDL_EVENT_JOYSTICK_BUTTON_UP:
      if (reportsRaw(static_cast<int>(event.jbutton.which)))
        Q_EMIT buttonEvent(getButtonEvent(event, false));

      break;
    case SDL_EVENT_GAMEPAD_BUTTON_DOWN:
    case SDL_EVENT_GAMEPAD_BUTTON_UP:
      Q_EMIT buttonEvent(getButtonEvent(event, true));
      break;
    case SDL_EVENT_JOYSTICK_HAT_MOTION:
      if (reportsRaw(static_cast<int>(event.jhat.which)))
        Q_EMIT POVEvent(getPOVEvent(event));

      break;
    default:
      break;
  }
}

//--------------------------------------------------------------------------------------------------
// Device management
//--------------------------------------------------------------------------------------------------

/**
 * @brief Opens a newly attached joystick and registers it. A device SDL knows as a gamepad is
 *        opened as one and takes the gamepad shape; any other keeps the shape its driver
 *        reports, with no mapping made up for it.
 */
void SDL_Joysticks::addJoystick(const int instanceID)
{
  if (m_joysticks.contains(instanceID))
    return;

  const auto id  = static_cast<SDL_JoystickID>(instanceID);
  auto* joystick = SDL_OpenJoystick(id);
  if (!joystick) {
    qWarning() << "QJoysticks: cannot open joystick" << instanceID << SDL_GetError();
    return;
  }

  char guid[kGuidBufferSize] = {0};
  SDL_GUIDToString(SDL_GetJoystickGUID(joystick), guid, sizeof(guid));

  auto* device       = new QJoystickDevice;
  device->instanceID = instanceID;
  device->guid       = QString::fromLatin1(guid);
  device->name       = QString::fromUtf8(SDL_GetJoystickName(joystick));
  device->vendor     = SDL_GetJoystickVendor(joystick);
  device->product    = SDL_GetJoystickProduct(joystick);

  int axes      = qMax(0, SDL_GetNumJoystickAxes(joystick));
  int povs      = qMax(0, SDL_GetNumJoystickHats(joystick));
  int buttons   = qMax(0, SDL_GetNumJoystickButtons(joystick));
  auto* gamepad = SDL_IsGamepad(id) ? SDL_OpenGamepad(id) : nullptr;
  if (gamepad) {
    describeGamepad(device, gamepad);
    axes    = kQJoysticksGamepadAxes;
    buttons = kQJoysticksGamepadButtons;
    povs    = 0;
  }

  device->povs    = QList<int>(static_cast<qsizetype>(povs), -1);
  device->axes    = QList<double>(static_cast<qsizetype>(axes), 0.0);
  device->buttons = QList<bool>(static_cast<qsizetype>(buttons), false);

  m_joysticks.insert(instanceID, device);

  Q_EMIT countChanged();
  Q_EMIT joystickAdded(device->guid, device->name, instanceID);
}

/**
 * @brief Fills in what only a gamepad has: its kind, which buttons the pad really has, and what
 *        is printed on its face buttons. It takes the handle the open returned, so the flag and
 *        the gamepad shape the caller gives the device come from one answer.
 */
void SDL_Joysticks::describeGamepad(QJoystickDevice* device, SDL_Gamepad* gamepad) const
{
  device->gamepad = true;
  device->type    = QString::fromLatin1(SDL_GetGamepadStringForType(SDL_GetGamepadType(gamepad)));
  for (int i = 0; i < kQJoysticksGamepadButtons; ++i) {
    const auto button = static_cast<SDL_GamepadButton>(i);
    device->buttonsPresent.append(SDL_GamepadHasButton(gamepad, button));
    device->buttonLabels.append(faceLabel(SDL_GetGamepadButtonLabel(gamepad, button)));
  }
}

/**
 * @brief Forgets a detached joystick. The device object is deleted only after countChanged()
 *        has let every listener drop its pointer to it.
 */
void SDL_Joysticks::removeJoystick(const int instanceID)
{
  auto* removed = m_joysticks.take(instanceID);
  if (!removed)
    return;

  closeDevice(instanceID);

  const auto guid = removed->guid;
  const auto name = removed->name;

  Q_EMIT countChanged();
  Q_EMIT joystickRemoved(guid, name, instanceID);

  delete removed;
}

/**
 * @brief Closes the SDL handles held for a device: the gamepad, when it was opened as one,
 *        and the joystick.
 */
void SDL_Joysticks::closeDevice(const int instanceID)
{
  const auto id = static_cast<SDL_JoystickID>(instanceID);

  auto* gamepad = SDL_GetGamepadFromID(id);
  if (gamepad)
    SDL_CloseGamepad(gamepad);

  auto* joystick = SDL_GetJoystickFromID(id);
  if (joystick)
    SDL_CloseJoystick(joystick);
}

/**
 * @brief Returns true when the device is not open as a gamepad, so its raw joystick events
 *        are the ones to report.
 */
bool SDL_Joysticks::reportsRaw(const int instanceID) const
{
  return SDL_GetGamepadFromID(static_cast<SDL_JoystickID>(instanceID)) == nullptr;
}

/**
 * @brief Returns the device registered for an instance id, or nullptr.
 */
QJoystickDevice* SDL_Joysticks::device(const int instanceID) const
{
  return m_joysticks.value(instanceID, nullptr);
}

//--------------------------------------------------------------------------------------------------
// Event translation
//--------------------------------------------------------------------------------------------------

/**
 * @brief Builds a POV event from an SDL hat event. The joystick pointer stays null when the
 *        device is unknown, which QJoysticks treats as "ignore".
 */
QJoystickPOVEvent SDL_Joysticks::getPOVEvent(const SDL_Event& event) const
{
  QJoystickPOVEvent result;
  result.joystick = device(static_cast<int>(event.jhat.which));
  result.pov      = event.jhat.hat;
  result.angle    = hatAngle(event.jhat.value);
  return result;
}

/**
 * @brief Builds an axis event from a gamepad axis event when @p gamepad is true and from a
 *        raw joystick axis event otherwise.
 */
QJoystickAxisEvent SDL_Joysticks::getAxisEvent(const SDL_Event& event, const bool gamepad) const
{
  QJoystickAxisEvent result;
  if (gamepad) {
    result.joystick = device(static_cast<int>(event.gaxis.which));
    result.axis     = event.gaxis.axis;
    result.value    = axisValue(event.gaxis.value);
    return result;
  }

  result.joystick = device(static_cast<int>(event.jaxis.which));
  result.axis     = event.jaxis.axis;
  result.value    = axisValue(event.jaxis.value);
  return result;
}

/**
 * @brief Builds a button event from a gamepad button event when @p gamepad is true, where the
 *        number is SDL's gamepad button, and from a raw joystick button event otherwise.
 */
QJoystickButtonEvent SDL_Joysticks::getButtonEvent(const SDL_Event& event, const bool gamepad) const
{
  QJoystickButtonEvent result;
  if (gamepad) {
    result.joystick = device(static_cast<int>(event.gbutton.which));
    result.button   = event.gbutton.button;
    result.pressed  = event.gbutton.down;
    return result;
  }

  result.joystick = device(static_cast<int>(event.jbutton.which));
  result.button   = event.jbutton.button;
  result.pressed  = event.jbutton.down;
  return result;
}
