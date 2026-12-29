/*
 * Serial Studio
 * https://serial-studio.com/
 *
 * Copyright (C) 2020-2026 Alex Spataru
 *
 * This file is dual-licensed:
 *
 * - Under the GNU GPLv3 (or later) for builds that exclude Pro modules.
 * - Under the Serial Studio Commercial License for builds that include
 *   any Pro functionality.
 *
 * You must comply with the terms of one of these licenses, depending
 * on your use case.
 *
 * For GPL terms, see <https://www.gnu.org/licenses/gpl-3.0.html>
 * For commercial terms, see LICENSES/LicenseRef-SerialStudio-Commercial.txt.
 *
 * SPDX-License-Identifier: GPL-3.0-or-later OR LicenseRef-SerialStudio-Commercial
 */

#include "Misc/FramePacing.h"

#include <chrono>
#include <QQuickWindow>

#include "Core/Bus/MessageBus.h"
#include "Core/Bus/Messages.h"
#include "Core/TimerEvents.h"
#include "IO/ConnectionManager.h"

//--------------------------------------------------------------------------------------------------
// Clock
//--------------------------------------------------------------------------------------------------

/**
 * @brief Monotonic nanoseconds. Read on the interface thread and on the render thread.
 */
static qint64 monotonicNs() noexcept
{
  const auto now = std::chrono::steady_clock::now().time_since_epoch();
  return std::chrono::duration_cast<std::chrono::nanoseconds>(now).count();
}

/**
 * @brief The display timer's period for a refresh rate: whole milliseconds, as the timer runs.
 */
static qint64 tickPeriodNs(int fps) noexcept
{
  constexpr qint64 kNsPerMs = 1'000'000;
  return static_cast<qint64>(qMax(1, 1000 / qMax(1, fps))) * kNsPerMs;
}

//--------------------------------------------------------------------------------------------------
// Construction
//--------------------------------------------------------------------------------------------------

/**
 * @brief Builds the meter; nothing is measured until attach() is given a window.
 */
Misc::FramePacing::FramePacing(QObject* parent)
  : QObject(parent), m_meter(std::make_shared<FramePacingMeter>())
{}

/**
 * @brief Releases every connection; a frame handler still running keeps the meter alive.
 */
Misc::FramePacing::~FramePacing()
{
  detach();
}

//--------------------------------------------------------------------------------------------------
// Reading
//--------------------------------------------------------------------------------------------------

/**
 * @brief True while a window is attached and alive.
 */
bool Misc::FramePacing::measured() const noexcept
{
  return !m_window.isNull();
}

/**
 * @brief Copies the figures. Interface thread.
 */
Misc::PacingSnapshot Misc::FramePacing::snapshot() const noexcept
{
  constexpr qint64 kNsPerMs = 1'000'000;

  PacingSnapshot result;
  result.measured = measured();
  result.periodMs = static_cast<int>(m_meter->periodNs() / kNsPerMs);
  result.total    = m_meter->total();
  result.recent   = m_meter->recent();
  return result;
}

//--------------------------------------------------------------------------------------------------
// Wiring
//--------------------------------------------------------------------------------------------------

/**
 * @brief Starts measuring @p window; a null window (a headless run) measures nothing. The frame
 *        signal is connected DIRECT so the handler runs on the render thread: a queued hop
 *        would time the interface thread's backlog, not the frame. Its functor holds the meter
 *        by shared pointer, so a frame in flight while detach() runs touches live memory.
 */
void Misc::FramePacing::attach(QQuickWindow* window,
                               TimerEvents& timers,
                               Core::Bus::MessageBus& bus,
                               IO::ConnectionManager& links)
{
  detach();
  if (window == nullptr)
    return;

  m_window = window;
  m_timers = &timers;
  m_links  = &links;
  m_meter->reset();
  m_meter->setPeriodNs(tickPeriodNs(timers.fps()));

  m_connections[0] = connect(&timers, &TimerEvents::uiTimeout, this, &FramePacing::onTick);
  m_connections[1] = connect(&timers, &TimerEvents::timeout1Hz, this, &FramePacing::onSecond);
  m_connections[2] = connect(&timers, &TimerEvents::fpsChanged, this, &FramePacing::onRateChanged);
  m_connections[3] =
    connect(&links, &IO::ConnectionManager::connectedChanged, this, &FramePacing::onLinkChanged);
  m_connections[4] = connect(
    window,
    &QQuickWindow::frameSwapped,
    window,
    [meter = m_meter] { meter->noteFrame(monotonicNs()); },
    Qt::DirectConnection);
  m_updatedLink = bus.subscribe<Core::Bus::DashboardUpdated>(
    this, [this](const std::shared_ptr<const Core::Bus::DashboardUpdated>&) { onUpdated(); });
}

/**
 * @brief Stops measuring and forgets the window.
 */
void Misc::FramePacing::detach()
{
  for (auto& connection : m_connections) {
    disconnect(connection);
    connection = QMetaObject::Connection();
  }

  m_updatedLink = Core::Bus::Subscription();
  m_window      = nullptr;
  m_timers      = nullptr;
  m_links       = nullptr;
}

//--------------------------------------------------------------------------------------------------
// Inputs (interface thread)
//--------------------------------------------------------------------------------------------------

/**
 * @brief One display tick. A window that is hidden or minimized presents nothing, so a change
 *        it is holding is dropped instead of being timed until the window comes back.
 */
void Misc::FramePacing::onTick()
{
  m_meter->noteTick(monotonicNs());
  if (m_window.isNull() || !m_window->isExposed())
    m_meter->dropPending();
}

/**
 * @brief The dashboard changed what it shows on this tick; timed only while the window draws.
 */
void Misc::FramePacing::onUpdated()
{
  if (!m_window.isNull() && m_window->isExposed())
    m_meter->noteUpdate(monotonicNs());
}

/**
 * @brief Opens the next one-second bucket of the recent window.
 */
void Misc::FramePacing::onSecond()
{
  m_meter->rotate();
}

/**
 * @brief Judges against the new display rate from the next tick on.
 */
void Misc::FramePacing::onRateChanged()
{
  if (m_timers)
    m_meter->setPeriodNs(tickPeriodNs(m_timers->fps()));
}

/**
 * @brief Starts the totals again when a link opens, so a reading covers one connection.
 */
void Misc::FramePacing::onLinkChanged()
{
  if (m_links && m_links->isConnected())
    m_meter->reset();
}
