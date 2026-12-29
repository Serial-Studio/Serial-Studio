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

#pragma once

#include <array>
#include <memory>
#include <QObject>
#include <QPointer>

#include "Core/Bus/Subscription.h"
#include "Misc/FramePacingMeter.h"

class QQuickWindow;

namespace Core::Bus {
class MessageBus;
}  // namespace Core::Bus

namespace IO {
class ConnectionManager;
}  // namespace IO

namespace Misc {
class TimerEvents;

/**
 * @brief The pacing figures as the API returns them, with the period they were judged against.
 */
struct PacingSnapshot {
  bool measured;
  int periodMs;
  PacingFigures total;
  PacingFigures recent;
};

/**
 * @brief Feeds a FramePacingMeter from the main window (spec 0145): the display tick, the bus's
 *        dashboard-updated tick, and the window's presented-frame signal, which is delivered
 *        directly on the render thread to a functor that owns the meter and touches nothing
 *        else. Created and attached by the composition root; pulled, never signalled.
 */
class FramePacing : public QObject {
  Q_OBJECT

public:
  explicit FramePacing(QObject* parent = nullptr);
  ~FramePacing() override;
  FramePacing(FramePacing&&)                 = delete;
  FramePacing(const FramePacing&)            = delete;
  FramePacing& operator=(FramePacing&&)      = delete;
  FramePacing& operator=(const FramePacing&) = delete;

  [[nodiscard]] bool measured() const noexcept;
  [[nodiscard]] PacingSnapshot snapshot() const noexcept;

  void attach(QQuickWindow* window,
              TimerEvents& timers,
              Core::Bus::MessageBus& bus,
              IO::ConnectionManager& links);
  void detach();

private slots:
  void onTick();
  void onUpdated();
  void onSecond();
  void onRateChanged();
  void onLinkChanged();

private:
  static constexpr size_t kConnections = 5;

  std::array<QMetaObject::Connection, kConnections> m_connections;
  std::shared_ptr<FramePacingMeter> m_meter;
  Core::Bus::Subscription m_updatedLink;
  QPointer<IO::ConnectionManager> m_links;
  QPointer<TimerEvents> m_timers;
  QPointer<QQuickWindow> m_window;
};

}  // namespace Misc
