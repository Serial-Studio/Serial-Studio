/*
 * Serial Studio - https://serial-studio.com/
 *
 * Copyright (C) 2020-2026 Alex Spataru <https://aspatru.com>
 *
 * SPDX-License-Identifier: LicenseRef-SerialStudio-Commercial
 */

#include "UI/Widgets/Output/ControlRegistry.h"

#include <algorithm>
#include <QThread>

#include "Core/SSAssert.h"
#include "UI/Widgets/Output/Base.h"
#include "UI/Widgets/Output/Button.h"
#include "UI/Widgets/Output/Slider.h"
#include "UI/Widgets/Output/Toggle.h"

//--------------------------------------------------------------------------------------------------
// Constructor
//--------------------------------------------------------------------------------------------------

/**
 * @brief Constructs an empty registry.
 */
Widgets::Output::ControlRegistry::ControlRegistry(QObject* parent) : QObject(parent) {}

//--------------------------------------------------------------------------------------------------
// Lookup
//--------------------------------------------------------------------------------------------------

/**
 * @brief Every control on the dashboard, in the order the panels added them.
 */
const std::vector<Widgets::Output::ControlRegistry::Entry>& Widgets::Output::ControlRegistry::
  entries() const noexcept
{
  return m_entries;
}

/**
 * @brief The live model of one control, or nullptr when it is not on the dashboard. A control's
 *        id is its position in its group, so the pair names it for one project revision only.
 */
Widgets::Output::Base* Widgets::Output::ControlRegistry::find(const int groupId,
                                                              const int widgetId) const
{
  SS_ASSERT_LOG(groupId >= 0);
  SS_ASSERT_LOG(widgetId >= 0);

  const auto it = std::find_if(m_entries.begin(), m_entries.end(), [&](const Entry& entry) {
    return entry.config.groupId == groupId && entry.config.widgetId == widgetId;
  });

  return it == m_entries.end() ? nullptr : it->model;
}

//--------------------------------------------------------------------------------------------------
// Membership
//--------------------------------------------------------------------------------------------------

/**
 * @brief Adds one control. The caller keeps ownership and must remove it before deleting it.
 */
void Widgets::Output::ControlRegistry::add(const DataModel::OutputWidget& config, Base* model)
{
  SS_ASSERT(model != nullptr, return);
  SS_ASSERT_LOG(QThread::currentThread() == thread());

  m_entries.push_back({config, model});
  Q_EMIT changed();
}

/**
 * @brief Removes one control. aboutToRemove fires first, while the model is still registered
 *        and alive: that is the last moment a rest value can be sent through it.
 */
void Widgets::Output::ControlRegistry::remove(Base* model)
{
  SS_ASSERT(model != nullptr, return);
  SS_ASSERT_LOG(QThread::currentThread() == thread());

  const auto it = std::find_if(
    m_entries.begin(), m_entries.end(), [&](const Entry& entry) { return entry.model == model; });
  if (it == m_entries.end())
    return;

  Q_EMIT aboutToRemove(it->config.groupId, it->config.widgetId);
  const auto again = std::find_if(
    m_entries.begin(), m_entries.end(), [&](const Entry& entry) { return entry.model == model; });
  if (again != m_entries.end())
    m_entries.erase(again);

  Q_EMIT changed();
}

//--------------------------------------------------------------------------------------------------
// Control port
//--------------------------------------------------------------------------------------------------

/**
 * @brief Number of controls on the dashboard.
 */
int Widgets::Output::ControlRegistry::controlCount() const
{
  return static_cast<int>(m_entries.size());
}

/**
 * @brief The project configuration control @p i was built from, its joystick binding included.
 */
const DataModel::OutputWidget& Widgets::Output::ControlRegistry::controlConfig(const int i) const
{
  static const DataModel::OutputWidget empty;
  SS_ASSERT(i >= 0 && i < controlCount(), return empty);
  SS_ASSERT_LOG(m_entries[static_cast<size_t>(i)].model != nullptr);

  return m_entries[static_cast<size_t>(i)].config;
}

/**
 * @brief Where a slider or knob stands now; zero for a control that holds no value.
 */
double Widgets::Output::ControlRegistry::controlValue(const int i) const
{
  SS_ASSERT(i >= 0 && i < controlCount(), return 0);
  SS_ASSERT_LOG(m_entries[static_cast<size_t>(i)].model != nullptr);

  const auto* slider = qobject_cast<Slider*>(m_entries[static_cast<size_t>(i)].model);
  return slider ? slider->currentValue() : 0;
}

/**
 * @brief Whether a toggle or a latching button is on; false for a control with no latch.
 */
bool Widgets::Output::ControlRegistry::controlLatched(const int i) const
{
  SS_ASSERT(i >= 0 && i < controlCount(), return false);
  SS_ASSERT_LOG(m_entries[static_cast<size_t>(i)].model != nullptr);

  auto* model = m_entries[static_cast<size_t>(i)].model;
  if (const auto* toggle = qobject_cast<Toggle*>(model))
    return toggle->isChecked();

  const auto* button = qobject_cast<Button*>(model);
  return button && button->isChecked();
}

/**
 * @brief Moves a slider or knob through the setter QML calls, so the value is admitted, paced
 *        and sent exactly as a drag is. Any other control ignores it.
 */
void Widgets::Output::ControlRegistry::setControlValue(const int i, const double value)
{
  SS_ASSERT(i >= 0 && i < controlCount(), return);
  SS_ASSERT_LOG(m_entries[static_cast<size_t>(i)].model != nullptr);

  if (auto* slider = qobject_cast<Slider*>(m_entries[static_cast<size_t>(i)].model))
    slider->setCurrentValue(value);
}

/**
 * @brief Switches a toggle or a latching button through the setter QML calls. An emergency
 *        stop being pressed skips the pacing window there, as it does under a finger.
 */
void Widgets::Output::ControlRegistry::setControlLatched(const int i, const bool on)
{
  SS_ASSERT(i >= 0 && i < controlCount(), return);
  SS_ASSERT_LOG(m_entries[static_cast<size_t>(i)].model != nullptr);

  auto* model = m_entries[static_cast<size_t>(i)].model;
  if (auto* toggle = qobject_cast<Toggle*>(model))
    toggle->setChecked(on);
  else if (auto* button = qobject_cast<Button*>(model))
    button->setChecked(on);
}

/**
 * @brief Clicks a momentary button. Any other control ignores it.
 */
void Widgets::Output::ControlRegistry::clickControl(const int i)
{
  SS_ASSERT(i >= 0 && i < controlCount(), return);
  SS_ASSERT_LOG(m_entries[static_cast<size_t>(i)].model != nullptr);

  if (auto* button = qobject_cast<Button*>(m_entries[static_cast<size_t>(i)].model))
    button->click();
}

/**
 * @brief Sends now whatever the control's pacing window is holding back.
 */
void Widgets::Output::ControlRegistry::flushControl(const int i)
{
  SS_ASSERT(i >= 0 && i < controlCount(), return);
  SS_ASSERT_LOG(m_entries[static_cast<size_t>(i)].model != nullptr);

  m_entries[static_cast<size_t>(i)].model->flushPendingValue();
}
