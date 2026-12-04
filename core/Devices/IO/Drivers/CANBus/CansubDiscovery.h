/*
 * Serial Studio - https://serial-studio.com/
 *
 * Copyright (C) 2020–2025 Alex Spataru <https://aspatru.com>
 *
 * This file is part of the proprietary features of Serial Studio and is
 * licensed under the Serial Studio Commercial License.
 *
 * Redistribution, modification, or use of this file in any form is permitted
 * only under the terms of a valid Serial Studio Commercial License obtained
 * from the author.
 *
 * This file must not be used or included in builds distributed under the
 * GNU General Public License (GPL) unless explicitly permitted by a
 * commercial agreement.
 *
 * For details, see:
 * https://github.com/Serial-Studio/Serial-Studio/blob/master/LICENSE.md
 *
 * SPDX-License-Identifier: LicenseRef-SerialStudio-Commercial
 */

#pragma once

#include <QList>
#include <QObject>
#include <QString>
#include <QStringList>

namespace IO {
namespace Drivers {
/**
 * @brief Background enumeration of CANsub devices: the qt-cansub plugin lists them with a
 *        two-second mDNS browse in a nested event loop, so it runs on a pool thread. The last
 *        finished scan is shared by every instance, so a live driver lists the same interfaces,
 *        at the same indexes, as the Setup-pane driver it is configured from. GUI thread only.
 */
class CansubDiscovery : public QObject {
  Q_OBJECT

signals:
  void finished();

public:
  explicit CansubDiscovery(QObject* parent = nullptr);

  CansubDiscovery(CansubDiscovery&&)                 = delete;
  CansubDiscovery(const CansubDiscovery&)            = delete;
  CansubDiscovery& operator=(CansubDiscovery&&)      = delete;
  CansubDiscovery& operator=(const CansubDiscovery&) = delete;

  static constexpr auto kPluginKey = "CANsub";

  [[nodiscard]] static bool known();
  [[nodiscard]] static QList<bool> fdCapable();
  [[nodiscard]] static QStringList interfaces();

  [[nodiscard]] bool pending() const noexcept;

public slots:
  void start();

private:
  struct Scan {
    bool known;
    QStringList interfaces;
    QList<bool> fdCapable;
  };

  [[nodiscard]] static Scan& lastScan();
  void finish(const QStringList& names, const QList<bool>& fd, const QString& error);

private:
  bool m_queued;
  bool m_pending;
  QString m_loggedError;
};
}  // namespace Drivers
}  // namespace IO
