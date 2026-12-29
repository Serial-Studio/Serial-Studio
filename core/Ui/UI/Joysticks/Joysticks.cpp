/*
 * Serial Studio - https://serial-studio.com/
 *
 * Copyright (C) 2020-2026 Alex Spataru <https://aspatru.com>
 *
 * SPDX-License-Identifier: LicenseRef-SerialStudio-Commercial
 */

#include "UI/Joysticks/Joysticks.h"

#include <QJoysticks.h>

#include <cmath>
#include <QCoreApplication>

#include "API/HandlerContext.h"
#include "Core/License.h"
#include "Core/Licensing/CommercialToken.h"
#include "Core/SSAssert.h"
#include "DataModel/NotificationCenter.h"
#include "DataModel/PipelineModules.h"
#include "DataModel/ProjectModel.h"
#include "IO/ConnectionManager.h"
#include "ProjectEditor/EditorForms/OutputJoystickRows.h"

//--------------------------------------------------------------------------------------------------
// Constants & helpers
//--------------------------------------------------------------------------------------------------

static constexpr int kPollIntervalMs      = 20;
static constexpr int kTickIntervalMs      = 20;
static constexpr int kReadIntervalMs      = 33;
static constexpr int kSlotChoices         = 4;
static constexpr double kMaxTickSeconds   = 0.1;
static constexpr double kLearnAxisTravel  = 0.5;
static constexpr double kTriggerRestBelow = -0.5;

static_assert(DataModel::kJoystickStandardAxes == kQJoysticksGamepadAxes,
              "the Standard layout and the joystick library disagree on the gamepad axes");
static_assert(DataModel::kJoystickStandardButtons == kQJoysticksGamepadButtons,
              "the Standard layout and the joystick library disagree on the gamepad buttons");

/**
 * @brief One key per axis of one attached joystick, for the readings Learn compares against.
 */
[[nodiscard]] static int axisKey(const int js, const int axis)
{
  return js * (DataModel::kMaxJoystickInputIndex + 1) + axis;
}

/**
 * @brief The hat direction a straight angle names, or -1 for centred and for a diagonal, which
 *        names two and so teaches nothing.
 */
[[nodiscard]] static int straightDirection(const int angle)
{
  if (angle < 0 || angle % 90 != 0)
    return -1;

  return (angle / 90) % 4;
}

/**
 * @brief What kind of device the Joysticks window says this is, from the joystick library's
 *        own word for it. A device that is not in the gamepad layout is just a joystick.
 */
[[nodiscard]] static QString kindText(const bool gamepad, const QString& type)
{
  if (!gamepad)
    return UI::Joysticks::tr("Joystick");

  if (type.startsWith(QLatin1StringView("xbox")))
    return UI::Joysticks::tr("Xbox controller");

  if (type.startsWith(QLatin1StringView("ps")))
    return UI::Joysticks::tr("PlayStation controller");

  if (type.startsWith(QLatin1StringView("switch")) || type.startsWith(QLatin1StringView("joycon"))
      || type == QLatin1StringView("gamecube"))
    return UI::Joysticks::tr("Nintendo controller");

  return UI::Joysticks::tr("Gamepad");
}

/**
 * @brief A USB id the way device lists print it, four hexadecimal digits; empty when unknown.
 */
[[nodiscard]] static QString usbId(const int id)
{
  if (id <= 0 || id > 0xFFFF)
    return QString();

  return QStringLiteral("%1").arg(id, 4, 16, QLatin1Char('0'));
}

/**
 * @brief The word for a hat direction, as the bindings list spells it.
 */
[[nodiscard]] static QString hatWord(const DataModel::JoystickHatDirection direction)
{
  switch (direction) {
    case DataModel::JoystickHatDirection::Up:
      return UI::Joysticks::tr("up");
    case DataModel::JoystickHatDirection::Right:
      return UI::Joysticks::tr("right");
    case DataModel::JoystickHatDirection::Down:
      return UI::Joysticks::tr("down");
    case DataModel::JoystickHatDirection::Left:
      return UI::Joysticks::tr("left");
  }

  return QString();
}

/**
 * @brief What a binding is bound to, in words: the joystick's number, then the input by name
 *        for a Standard binding and by number for a Device one (spec 0148 R10).
 */
[[nodiscard]] static QString inputText(const DataModel::JoystickBinding& b)
{
  if (!DataModel::joystickBound(b))
    return UI::Joysticks::tr("Not bound");

  QString what;
  if (b.layout == DataModel::JoystickLayout::Standard)
    what = DataModel::joystickStandardTitles(b.input).value(b.index);
  else if (b.input == DataModel::JoystickInput::Axis)
    what = UI::Joysticks::tr("axis %1").arg(b.index);
  else if (b.input == DataModel::JoystickInput::Button)
    what = UI::Joysticks::tr("button %1").arg(b.index);
  else
    what = UI::Joysticks::tr("hat %1 %2").arg(QString::number(b.index), hatWord(b.direction));

  if (b.input == DataModel::JoystickInput::Axis && b.mode == DataModel::JoystickAxisMode::Rate)
    what = UI::Joysticks::tr("%1 (rate)").arg(what);

  return UI::Joysticks::tr("Joystick %1, %2").arg(QString::number(b.slot + 1), what);
}

//--------------------------------------------------------------------------------------------------
// Constructor & singleton access
//--------------------------------------------------------------------------------------------------

/**
 * @brief Wires the registry, the timers, the disconnect and the quit, and starts nothing: no
 *        joystick library exists until start(). A disconnect and the application closing both
 *        disarm, which is what sends the rest values while the controls can still take them.
 */
UI::Joysticks::Joysticks()
  : m_dialogOpen(false)
  , m_learnGroup(-1)
  , m_learnWidget(-1)
  , m_selectedDevice(-1)
  , m_joysticks(nullptr)
  , m_router(m_controls)
{
  m_tickTimer.setInterval(kTickIntervalMs);
  m_readTimer.setInterval(kReadIntervalMs);
  connect(&m_tickTimer, &QTimer::timeout, this, &Joysticks::onTick);
  connect(&m_readTimer, &QTimer::timeout, this, &Joysticks::readingsChanged);

  connect(&m_controls,
          &Widgets::Output::ControlRegistry::aboutToRemove,
          this,
          [this](int groupId, int widgetId) { m_router.controlLeaving(groupId, widgetId); });
  connect(&m_controls, &Widgets::Output::ControlRegistry::changed, this, [this] {
    updateTimers();
    Q_EMIT bindingsChanged();
  });

  auto* connections = &API::handlerContext().connectionManager;
  connect(
    connections, &IO::ConnectionManager::connectedChanged, this, &Joysticks::onConnectedChanged);

  auto* project = &DataModel::pipelineModules().projectModel;
  connect(project, &DataModel::ProjectModel::groupsChanged, this, &Joysticks::bindingsChanged);
  connect(project, &DataModel::ProjectModel::groupDataChanged, this, &Joysticks::bindingsChanged);

  connect(qApp, &QCoreApplication::aboutToQuit, this, [this] { setArmed(false); });
}

/**
 * @brief Returns the process-wide Joysticks instance.
 */
UI::Joysticks& UI::Joysticks::instance()
{
  static Joysticks self;
  return self;
}

//--------------------------------------------------------------------------------------------------
// Property getters
//--------------------------------------------------------------------------------------------------

/**
 * @brief True while joystick input drives controls.
 */
bool UI::Joysticks::armed() const noexcept
{
  return m_router.armed();
}

/**
 * @brief True once the joystick library is started and can read devices.
 */
bool UI::Joysticks::available() const
{
  return m_joysticks && m_joysticks->available();
}

/**
 * @brief True while a device is connected, which is when arming is possible.
 */
bool UI::Joysticks::connected() const
{
  return API::handlerContext().connectionManager.isConnected();
}

/**
 * @brief True while the next joystick input will become a control's binding.
 */
bool UI::Joysticks::learning() const noexcept
{
  return m_learnGroup >= 0;
}

/**
 * @brief How many joystick slots the dialog offers.
 */
int UI::Joysticks::slotCount() const noexcept
{
  return kSlotChoices;
}

/**
 * @brief The device whose live readings the dialog shows, or -1.
 */
int UI::Joysticks::selectedDevice() const noexcept
{
  return m_selectedDevice;
}

/**
 * @brief The attached joysticks, in the order the library lists them.
 */
QVariantList UI::Joysticks::devices() const
{
  QVariantList list;
  for (size_t i = 0; i < m_devices.size(); ++i) {
    const auto& device = m_devices[i];
    QVariantMap map;
    map[QStringLiteral("index")]   = static_cast<int>(i);
    map[QStringLiteral("name")]    = device.name;
    map[QStringLiteral("slot")]    = device.slot;
    map[QStringLiteral("enabled")] = device.enabled;
    list.append(map);
  }

  return list;
}

/**
 * @brief What the selected device is and which inputs it has, for the device view (spec 0148
 *        R8). It changes only when the device does; the readings travel in axes(), buttons()
 *        and hats(), so the view keeps its tiles and only their values move.
 */
QVariantMap UI::Joysticks::device() const
{
  QVariantMap map;
  const int js = m_selectedDevice;
  if (!m_joysticks || js < 0 || static_cast<size_t>(js) >= m_devices.size())
    return map;

  const auto& device  = m_devices[static_cast<size_t>(js)];
  const bool standard = device.layout == DataModel::JoystickLayout::Standard;
  const int limit     = DataModel::kMaxJoystickInputIndex + 1;

  map[QStringLiteral("name")]     = device.name;
  map[QStringLiteral("slot")]     = device.slot;
  map[QStringLiteral("standard")] = standard;
  map[QStringLiteral("kind")]     = kindText(standard, m_joysticks->getType(js));
  map[QStringLiteral("vendor")]   = usbId(m_joysticks->getVendor(js));
  map[QStringLiteral("product")]  = usbId(m_joysticks->getProduct(js));
  map[QStringLiteral("buttons")]  = deviceButtons(js);
  map[QStringLiteral("axes")]     = qBound(0, m_joysticks->getNumAxes(js), limit);
  map[QStringLiteral("hats")]     = qBound(0, m_joysticks->getNumPOVs(js), limit);
  return map;
}

/**
 * @brief The buttons of device @p js as {index, label}. A Standard device lists only the
 *        buttons the pad has, each under what is printed on it where the library knows that
 *        (A, Cross) and under its position name otherwise; any other device lists numbers.
 */
QVariantList UI::Joysticks::deviceButtons(const int js) const
{
  SS_ASSERT(m_joysticks != nullptr, return {});
  SS_ASSERT(js >= 0 && static_cast<size_t>(js) < m_devices.size(), return {});

  QVariantList list;
  const bool standard = m_joysticks->isGamepad(js);
  const auto titles =
    standard ? DataModel::joystickStandardTitles(DataModel::JoystickInput::Button) : QStringList();
  const int count = qMin(m_joysticks->getNumButtons(js), DataModel::kMaxJoystickInputIndex + 1);
  for (int i = 0; i < count; ++i) {
    if (standard && !m_joysticks->hasButton(js, i))
      continue;

    const auto printed = standard ? m_joysticks->getButtonLabel(js, i) : QString();
    QVariantMap map;
    map[QStringLiteral("index")] = i;
    if (standard)
      map[QStringLiteral("label")] = printed.isEmpty() ? titles.value(i) : printed;
    else
      map[QStringLiteral("label")] = tr("Button %1").arg(i);

    list.append(map);
  }

  return list;
}

/**
 * @brief Axis readings of the selected device, each from -1 to 1.
 */
QVariantList UI::Joysticks::axes() const
{
  QVariantList list;
  if (!m_joysticks || !m_joysticks->joystickExists(m_selectedDevice))
    return list;

  const int count =
    qMin(m_joysticks->getNumAxes(m_selectedDevice), DataModel::kMaxJoystickInputIndex + 1);
  for (int i = 0; i < count; ++i)
    list.append(m_joysticks->getAxis(m_selectedDevice, i));

  return list;
}

/**
 * @brief Button states of the selected device.
 */
QVariantList UI::Joysticks::buttons() const
{
  QVariantList list;
  if (!m_joysticks || !m_joysticks->joystickExists(m_selectedDevice))
    return list;

  const int count =
    qMin(m_joysticks->getNumButtons(m_selectedDevice), DataModel::kMaxJoystickInputIndex + 1);
  for (int i = 0; i < count; ++i)
    list.append(m_joysticks->getButton(m_selectedDevice, i));

  return list;
}

/**
 * @brief Hat angles of the selected device in degrees, -1 when centred.
 */
QVariantList UI::Joysticks::hats() const
{
  QVariantList list;
  if (!m_joysticks || !m_joysticks->joystickExists(m_selectedDevice))
    return list;

  const int count =
    qMin(m_joysticks->getNumPOVs(m_selectedDevice), DataModel::kMaxJoystickInputIndex + 1);
  for (int i = 0; i < count; ++i)
    list.append(m_joysticks->getPOV(m_selectedDevice, i));

  return list;
}

/**
 * @brief Every control of the project a joystick could drive, bound or not, with what it is
 *        bound to and why it would not respond right now (spec 0140 R12).
 */
QVariantList UI::Joysticks::bindings() const
{
  QVariantList list;
  const auto& groups = DataModel::pipelineModules().projectModel.groups();
  for (const auto& group : groups) {
    for (const auto& widget : group.outputWidgets) {
      if (widget.type == DataModel::OutputWidgetType::TextField)
        continue;

      const auto& b = widget.joystick;
      QVariantMap map;
      map[QStringLiteral("groupId")]   = widget.groupId;
      map[QStringLiteral("widgetId")]  = widget.widgetId;
      map[QStringLiteral("group")]     = group.title;
      map[QStringLiteral("control")]   = widget.title;
      map[QStringLiteral("bound")]     = DataModel::joystickBound(b);
      map[QStringLiteral("slot")]      = b.slot;
      map[QStringLiteral("input")]     = static_cast<int>(b.input);
      map[QStringLiteral("index")]     = b.index;
      map[QStringLiteral("direction")] = static_cast<int>(b.direction);
      map[QStringLiteral("rate")]      = b.mode == DataModel::JoystickAxisMode::Rate;
      map[QStringLiteral("inputText")] = inputText(b);
      map[QStringLiteral("status")]    = bindingStatus(widget);
      list.append(map);
    }
  }

  return list;
}

/**
 * @brief The registry the dashboard's output panels add their controls to.
 */
Widgets::Output::ControlRegistry& UI::Joysticks::controls() noexcept
{
  return m_controls;
}

//--------------------------------------------------------------------------------------------------
// Arming
//--------------------------------------------------------------------------------------------------

/**
 * @brief Turns joystick control on or off. Turning it on is refused without a valid license,
 *        asked for once here so a moving stick does not ask again on every reading, and refused
 *        while no device is connected, since there would be nothing to drive.
 */
void UI::Joysticks::setArmed(const bool armed)
{
  if (armed == m_router.armed())
    return;

  if (armed && !Licensing::CommercialToken::current().isValid()) {
    Core::License::requestProFeature(QStringLiteral("joysticks.arm"));
    return;
  }

  if (armed && !connected()) {
    DataModel::pipelineModules().notifications.postWarning(
      tr("Joysticks"),
      tr("Joystick control stays off"),
      tr("Connect to a device first, then turn joystick control on."));
    return;
  }

  if (armed)
    start();

  cancelLearn();
  m_router.setArmed(armed);
  updateTimers();
  Q_EMIT armedChanged();
}

/**
 * @brief Flips the arming switch; what the toolbar and the shortcut call.
 */
void UI::Joysticks::toggleArmed()
{
  setArmed(!m_router.armed());
}

/**
 * @brief A disconnect always disarms (spec 0140 R7): reconnecting must not resume control that
 *        the operator did not switch back on.
 */
void UI::Joysticks::onConnectedChanged()
{
  if (!connected())
    setArmed(false);

  Q_EMIT connectedChanged();
}

//--------------------------------------------------------------------------------------------------
// Dialog
//--------------------------------------------------------------------------------------------------

/**
 * @brief The dialog opened or closed. Opening starts the joystick library; closing ends Learn
 *        and, unless armed, stops polling.
 */
void UI::Joysticks::setDialogOpen(const bool open)
{
  if (m_dialogOpen == open)
    return;

  m_dialogOpen = open;
  if (open)
    start();
  else
    cancelLearn();

  updateTimers();
  Q_EMIT bindingsChanged();
}

/**
 * @brief Picks the device whose readings the dialog shows.
 */
void UI::Joysticks::setSelectedDevice(const int index)
{
  if (m_selectedDevice == index)
    return;

  m_selectedDevice = index;
  Q_EMIT selectedDeviceChanged();
  Q_EMIT deviceChanged();
  Q_EMIT readingsChanged();
}

/**
 * @brief Gives a device a slot and remembers it for that physical device. A device already in
 *        the slot swaps with it, so two joysticks never share one. Changing slots disarms: the
 *        controls a stick drives must not change under a hand that is on it.
 */
void UI::Joysticks::setDeviceSlot(const int index, const int slot)
{
  if (index < 0 || static_cast<size_t>(index) >= m_devices.size())
    return;

  if (slot < 0 || slot > DataModel::kMaxJoystickSlot || m_devices[index].slot == slot)
    return;

  setArmed(false);
  const int previous = m_devices[index].slot;
  for (auto& other : m_devices) {
    if (other.slot != slot)
      continue;

    other.slot = previous;
    m_settings.setValue(QStringLiteral("Joysticks/Slots/") + other.key, previous);
  }

  m_devices[index].slot = slot;
  m_settings.setValue(QStringLiteral("Joysticks/Slots/") + m_devices[index].key, slot);
  syncLayouts();
  Q_EMIT devicesChanged();
  Q_EMIT deviceChanged();
  Q_EMIT bindingsChanged();
}

/**
 * @brief Turns a device off or back on, remembered for that physical device. Turning one off
 *        while armed counts as losing it: what it was holding goes to rest.
 */
void UI::Joysticks::setDeviceEnabled(const int index, const bool enabled)
{
  if (index < 0 || static_cast<size_t>(index) >= m_devices.size())
    return;

  auto& device = m_devices[index];
  if (device.enabled == enabled)
    return;

  device.enabled = enabled;
  m_settings.setValue(QStringLiteral("Joysticks/Disabled/") + device.key, !enabled);
  if (!enabled)
    (void)m_router.slotLost(device.slot);

  syncLayouts();
  Q_EMIT devicesChanged();
  Q_EMIT deviceChanged();
  Q_EMIT bindingsChanged();
}

//--------------------------------------------------------------------------------------------------
// Learn
//--------------------------------------------------------------------------------------------------

/**
 * @brief Starts Learn for one control: the next button pressed, hat pushed or axis moved on any
 *        enabled joystick becomes its binding. Learn turns joystick control off first: input
 *        is withheld from the router while teaching, and a router left armed would keep acting
 *        on the last reading it had (a stick released during Learn would still read as held).
 */
void UI::Joysticks::learn(const int groupId, const int widgetId)
{
  if (groupId < 0 || widgetId < 0 || !m_joysticks)
    return;

  setArmed(false);
  m_learnGroup  = groupId;
  m_learnWidget = widgetId;
  snapshotAxes();
  Q_EMIT learningChanged();
}

/**
 * @brief Ends Learn without binding anything.
 */
void UI::Joysticks::cancelLearn()
{
  if (m_learnGroup < 0)
    return;

  m_learnGroup  = -1;
  m_learnWidget = -1;
  m_learnBaseline.clear();
  Q_EMIT learningChanged();
}

/**
 * @brief Removes a control's binding, as one undoable project edit.
 */
void UI::Joysticks::unbind(const int groupId, const int widgetId)
{
  auto& project      = DataModel::pipelineModules().projectModel;
  const auto& groups = project.groups();
  if (groupId < 0 || static_cast<size_t>(groupId) >= groups.size())
    return;

  const auto& widgets = groups[groupId].outputWidgets;
  if (widgetId < 0 || static_cast<size_t>(widgetId) >= widgets.size())
    return;

  auto widget     = widgets[widgetId];
  widget.joystick = DataModel::JoystickBinding();
  project.setNextUndoHint(tr("Unbind Joystick"), QString());
  project.updateOutputWidget(groupId, widgetId, widget, false);
  Q_EMIT bindingsChanged();
}

/**
 * @brief Records where every axis stands when Learn starts: a trigger rests at -1, so "moved"
 *        can only mean moved from here, and where it rested tells a trigger from a stick.
 */
void UI::Joysticks::snapshotAxes()
{
  SS_ASSERT(m_joysticks != nullptr, return);

  m_learnBaseline.clear();
  const int devices = qMin(m_joysticks->count(), DataModel::kMaxJoystickSlot + 1);
  for (int js = 0; js < devices; ++js) {
    const int count = qMin(m_joysticks->getNumAxes(js), DataModel::kMaxJoystickInputIndex + 1);
    for (int axis = 0; axis < count; ++axis)
      m_learnBaseline.insert(axisKey(js, axis), m_joysticks->getAxis(js, axis));
  }
}

/**
 * @brief Writes the learned input onto the control being taught, keeping the options it already
 *        had, as one undoable project edit. An input the control cannot use (an axis for a
 *        button) is ignored and Learn keeps waiting.
 */
void UI::Joysticks::finishLearn(const DataModel::JoystickBinding& binding)
{
  SS_ASSERT(m_learnGroup >= 0 && m_learnWidget >= 0, return);

  auto& project      = DataModel::pipelineModules().projectModel;
  const auto& groups = project.groups();
  if (static_cast<size_t>(m_learnGroup) >= groups.size()
      || static_cast<size_t>(m_learnWidget) >= groups[m_learnGroup].outputWidgets.size()) {
    cancelLearn();
    return;
  }

  auto widget = groups[m_learnGroup].outputWidgets[m_learnWidget];
  if (!DataModel::joystickBindingFits(binding, widget.type))
    return;

  auto learned      = widget.joystick;
  learned.input     = binding.input;
  learned.layout    = binding.layout;
  learned.slot      = binding.slot;
  learned.index     = binding.index;
  learned.direction = binding.direction;
  if (binding.input == DataModel::JoystickInput::Axis)
    learned.rest = binding.rest;

  DataModel::normalize(learned);
  widget.joystick   = learned;
  const int groupId = m_learnGroup;
  const int id      = m_learnWidget;
  cancelLearn();
  project.setNextUndoHint(tr("Bind Joystick"), QString());
  project.updateOutputWidget(groupId, id, widget, false);
  Q_EMIT bindingsChanged();
}

//--------------------------------------------------------------------------------------------------
// Joystick events
//--------------------------------------------------------------------------------------------------

/**
 * @brief An axis moved. While learning, travel of half the range from where the axis stood
 *        teaches it; otherwise the reading goes to the router under the device's slot.
 */
void UI::Joysticks::onAxis(const int js, const int axis, const qreal value)
{
  const auto* device = enabledDevice(js);
  if (!device)
    return;

  if (!learning()) {
    m_router.axisMoved(device->slot, axis, value);
    return;
  }

  const auto baseline = m_learnBaseline.constFind(axisKey(js, axis));
  if (baseline == m_learnBaseline.constEnd() || std::abs(value - *baseline) < kLearnAxisTravel)
    return;

  DataModel::JoystickBinding binding;
  binding.input  = DataModel::JoystickInput::Axis;
  binding.layout = device->layout;
  binding.slot   = device->slot;
  binding.index  = axis;
  binding.rest   = *baseline < kTriggerRestBelow ? DataModel::JoystickAxisRest::End
                                                 : DataModel::JoystickAxisRest::Centre;
  finishLearn(binding);
}

/**
 * @brief A button went down or up. While learning, a press teaches it.
 */
void UI::Joysticks::onButton(const int js, const int button, const bool pressed)
{
  const auto* device = enabledDevice(js);
  if (!device)
    return;

  if (!learning()) {
    m_router.buttonChanged(device->slot, button, pressed);
    return;
  }

  if (!pressed)
    return;

  DataModel::JoystickBinding binding;
  binding.input  = DataModel::JoystickInput::Button;
  binding.layout = device->layout;
  binding.slot   = device->slot;
  binding.index  = button;
  finishLearn(binding);
}

/**
 * @brief A hat turned. While learning, a straight push (not a diagonal) teaches its direction.
 */
void UI::Joysticks::onPov(const int js, const int pov, const int angle)
{
  const auto* device = enabledDevice(js);
  if (!device)
    return;

  if (!learning()) {
    m_router.hatChanged(device->slot, pov, angle);
    return;
  }

  const int direction = straightDirection(angle);
  if (direction < 0)
    return;

  DataModel::JoystickBinding binding;
  binding.input     = DataModel::JoystickInput::Hat;
  binding.layout    = device->layout;
  binding.slot      = device->slot;
  binding.index     = pov;
  binding.direction = static_cast<DataModel::JoystickHatDirection>(direction);
  finishLearn(binding);
}

/**
 * @brief Advances rate-mode controls by the time that really passed, capped so a stalled event
 *        loop cannot turn into one large jump.
 */
void UI::Joysticks::onTick()
{
  const double elapsed = m_tickClock.isValid() ? m_tickClock.restart() * 0.001 : 0.0;
  if (!m_tickClock.isValid())
    m_tickClock.start();

  if (!learning())
    m_router.tick(qBound(0.0, elapsed, kMaxTickSeconds));
}

//--------------------------------------------------------------------------------------------------
// Devices
//--------------------------------------------------------------------------------------------------

/**
 * @brief Creates the joystick library on first need. Its own blacklist is left unused: which
 *        devices are off is kept here, by physical device, next to the slots.
 */
void UI::Joysticks::start()
{
  if (m_joysticks)
    return;

  m_joysticks = new QJoysticks(this);
  connect(m_joysticks, &QJoysticks::countChanged, this, &Joysticks::refreshDevices);
  connect(m_joysticks, &QJoysticks::axisChanged, this, &Joysticks::onAxis);
  connect(m_joysticks, &QJoysticks::buttonChanged, this, &Joysticks::onButton);
  connect(m_joysticks, &QJoysticks::povChanged, this, &Joysticks::onPov);
  refreshDevices();
}

/**
 * @brief Rebuilds the device list after a joystick was plugged in or pulled. A joystick that
 *        stays attached keeps its key and slot whatever happens around it: pulling one of two
 *        identical gamepads must not hand its slot, and its controls, to the other. A device
 *        that is gone is reported to the router and the operator is told what went to rest.
 */
void UI::Joysticks::refreshDevices()
{
  SS_ASSERT(m_joysticks != nullptr, return);

  const auto before = m_devices;
  const int count   = qMin(m_joysticks->count(), DataModel::kMaxJoystickSlot + 1);
  std::vector<Device> next(
    static_cast<size_t>(count),
    Device{QString(), QString(), -1, -1, true, DataModel::JoystickLayout::Device});
  for (int js = 0; js < count; ++js) {
    const int id   = m_joysticks->getInstanceId(js);
    const auto old = std::find_if(
      before.begin(), before.end(), [id](const Device& d) { return d.instanceId == id; });
    if (old != before.end())
      next[static_cast<size_t>(js)] = *old;
  }

  for (int js = 0; js < count; ++js)
    if (next[static_cast<size_t>(js)].key.isEmpty())
      adoptDevice(next, js);

  m_devices = next;
  for (const auto& old : before) {
    const bool still = std::any_of(m_devices.begin(), m_devices.end(), [&](const Device& d) {
      return d.instanceId == old.instanceId;
    });
    if (still || !old.enabled)
      continue;

    const auto rested = m_router.slotLost(old.slot);
    if (m_router.armed())
      DataModel::pipelineModules().notifications.postWarning(
        tr("Joysticks"),
        tr("Joystick %1 disconnected").arg(old.slot + 1),
        rested.isEmpty() ? tr("%1 is no longer connected.").arg(old.name)
                         : tr("%1 is no longer connected. Sent to rest: %2.")
                             .arg(old.name, rested.join(QStringLiteral(", "))));
  }

  if (m_selectedDevice >= static_cast<int>(m_devices.size()))
    m_selectedDevice = m_devices.empty() ? -1 : 0;
  else if (m_selectedDevice < 0 && !m_devices.empty())
    m_selectedDevice = 0;

  syncLayouts();
  cancelLearn();
  Q_EMIT devicesChanged();
  Q_EMIT selectedDeviceChanged();
  Q_EMIT deviceChanged();
  Q_EMIT readingsChanged();
  Q_EMIT bindingsChanged();
}

/**
 * @brief Fills in a newly attached joystick at library index @p js: a key no attached device
 *        holds (GUID plus the lowest free ordinal), then the slot and on/off state remembered
 *        for that key, or the lowest free slot.
 */
void UI::Joysticks::adoptDevice(std::vector<Device>& devices, const int js)
{
  SS_ASSERT(m_joysticks != nullptr, return);
  SS_ASSERT(js >= 0 && static_cast<size_t>(js) < devices.size(), return);

  const auto guid = m_joysticks->getGuid(js);
  const auto name = m_joysticks->getName(js);
  const auto base = (guid.isEmpty() ? name : guid) + QLatin1Char('#');

  const auto layout = m_joysticks->isGamepad(js) ? DataModel::JoystickLayout::Standard
                                                 : DataModel::JoystickLayout::Device;
  Device device{QString(), name, m_joysticks->getInstanceId(js), -1, true, layout};
  for (int nth = 0; nth <= DataModel::kMaxJoystickSlot && device.key.isEmpty(); ++nth) {
    const auto key = base + QString::number(nth);
    const bool used =
      std::any_of(devices.begin(), devices.end(), [&](const Device& d) { return d.key == key; });
    if (!used)
      device.key = key;
  }

  device.enabled =
    !m_settings.value(QStringLiteral("Joysticks/Disabled/") + device.key, false).toBool();
  device.slot      = m_settings.value(QStringLiteral("Joysticks/Slots/") + device.key, -1).toInt();
  const bool taken = std::any_of(
    devices.begin(), devices.end(), [&](const Device& d) { return d.slot == device.slot; });
  if (device.slot < 0 || device.slot > DataModel::kMaxJoystickSlot || taken) {
    device.slot = freeSlot(devices);
    m_settings.setValue(QStringLiteral("Joysticks/Slots/") + device.key, device.slot);
  }

  devices[static_cast<size_t>(js)] = device;
}

/**
 * @brief Tells the router which layout each enabled joystick's slot reports in, after anything
 *        that changes who holds a slot. The router acts on a binding only when the two agree
 *        (spec 0148 R5), so a slot it was never told about must not be left on a stale layout.
 */
void UI::Joysticks::syncLayouts()
{
  SS_ASSERT_LOG(m_devices.size() <= static_cast<size_t>(DataModel::kMaxJoystickSlot) + 1);

  for (const auto& device : m_devices) {
    SS_ASSERT_LOG(device.slot <= DataModel::kMaxJoystickSlot);
    if (device.enabled && device.slot >= 0 && device.slot <= DataModel::kMaxJoystickSlot)
      m_router.setSlotLayout(device.slot, device.layout);
  }
}

/**
 * @brief Runs the library's polling, the rate tick and the dialog's readings only while each is
 *        needed, so joystick support costs nothing when it is neither armed nor being looked at.
 */
void UI::Joysticks::updateTimers()
{
  const bool active = m_router.armed() || m_dialogOpen;
  if (m_joysticks)
    m_joysticks->setPollInterval(active ? kPollIntervalMs : 0);

  if (m_dialogOpen && !m_readTimer.isActive())
    m_readTimer.start();
  else if (!m_dialogOpen)
    m_readTimer.stop();

  if (m_router.wantsTick() && !m_tickTimer.isActive()) {
    m_tickClock.invalidate();
    m_tickTimer.start();
  } else if (!m_router.wantsTick())
    m_tickTimer.stop();
}

/**
 * @brief The lowest slot none of @p taken holds.
 */
int UI::Joysticks::freeSlot(const std::vector<Device>& taken) const
{
  for (int slot = 0; slot <= DataModel::kMaxJoystickSlot; ++slot) {
    const bool used =
      std::any_of(taken.begin(), taken.end(), [slot](const Device& d) { return d.slot == slot; });
    if (!used)
      return slot;
  }

  return DataModel::kMaxJoystickSlot;
}

/**
 * @brief The device behind library index @p js, or nullptr when it is unknown or turned off.
 */
const UI::Joysticks::Device* UI::Joysticks::enabledDevice(const int js) const
{
  if (js < 0 || static_cast<size_t>(js) >= m_devices.size())
    return nullptr;

  return m_devices[js].enabled ? &m_devices[js] : nullptr;
}

/**
 * @brief Index of the enabled device in @p slot, or -1.
 */
int UI::Joysticks::deviceInSlot(const int slot) const
{
  for (size_t i = 0; i < m_devices.size(); ++i)
    if (m_devices[i].slot == slot && m_devices[i].enabled)
      return static_cast<int>(i);

  return -1;
}

/**
 * @brief Why a bound control would not respond right now, or that it would. Empty for an
 *        unbound control.
 */
QString UI::Joysticks::bindingStatus(const DataModel::OutputWidget& widget) const
{
  if (!DataModel::joystickBound(widget.joystick))
    return QString();

  const int holder = deviceInSlot(widget.joystick.slot);
  if (holder < 0)
    return tr("No joystick in slot %1").arg(widget.joystick.slot + 1);

  if (m_devices[static_cast<size_t>(holder)].layout != widget.joystick.layout)
    return widget.joystick.layout == DataModel::JoystickLayout::Standard
           ? tr("Needs a standard gamepad")
           : tr("Made for another joystick");

  if (!m_controls.find(widget.groupId, widget.widgetId))
    return tr("Not on the dashboard");

  return m_router.armed() ? tr("Active") : tr("Ready");
}
