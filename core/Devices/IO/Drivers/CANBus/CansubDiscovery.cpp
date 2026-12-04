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

#include "IO/Drivers/CANBus/CansubDiscovery.h"

#include <QCanBus>
#include <QCanBusDeviceInfo>
#include <QCoreApplication>
#include <QDebug>
#include <QPointer>
#include <QThreadPool>

#include "Core/SSAssert.h"

//--------------------------------------------------------------------------------------------------
// Shared scan result
//--------------------------------------------------------------------------------------------------

/**
 * @brief Returns the last finished scan, shared by every instance and touched on the GUI thread
 *        only.
 */
IO::Drivers::CansubDiscovery::Scan& IO::Drivers::CansubDiscovery::lastScan()
{
  static Scan scan{false, {}, {}};
  return scan;
}

//--------------------------------------------------------------------------------------------------
// Constructor & state
//--------------------------------------------------------------------------------------------------

/**
 * @brief Constructs an idle discovery.
 */
IO::Drivers::CansubDiscovery::CansubDiscovery(QObject* parent)
  : QObject(parent), m_queued(false), m_pending(false)
{}

/**
 * @brief Returns true once any instance has finished a scan, so an empty list means "none
 *        found" and not "not looked yet".
 */
bool IO::Drivers::CansubDiscovery::known()
{
  return lastScan().known;
}

/**
 * @brief Returns the CAN FD capability of each interface of the last finished scan.
 */
QList<bool> IO::Drivers::CansubDiscovery::fdCapable()
{
  return lastScan().fdCapable;
}

/**
 * @brief Returns the interface names of the last finished scan.
 */
QStringList IO::Drivers::CansubDiscovery::interfaces()
{
  return lastScan().interfaces;
}

/**
 * @brief Returns true while a scan this instance started is still running.
 */
bool IO::Drivers::CansubDiscovery::pending() const noexcept
{
  return m_pending;
}

//--------------------------------------------------------------------------------------------------
// Scanning
//--------------------------------------------------------------------------------------------------

/**
 * @brief Starts a scan on a pool thread; a request made while one runs is served by one more scan
 *        afterwards, since a device plugged in mid-scan may have missed the query. The worker
 *        touches nothing of this object: the result comes back through the application object,
 *        which outlives the pool, and is dropped when this instance is gone.
 */
void IO::Drivers::CansubDiscovery::start()
{
  SS_ASSERT(qApp != nullptr, return);
  SS_ASSERT_LOG(thread() == qApp->thread());

  if (m_pending) {
    m_queued = true;
    return;
  }

  m_pending    = true;
  QCanBus* bus = QCanBus::instance();
  QThreadPool::globalInstance()->start([guard = QPointer<CansubDiscovery>(this), bus] {
    QString error;
    QStringList names;
    QList<bool> fd;
    const auto found = bus->availableDevices(QString::fromLatin1(kPluginKey), &error);
    for (const QCanBusDeviceInfo& info : found) {
      names.append(info.name());
      fd.append(info.hasFlexibleDataRate());
    }

    auto* app = qApp;
    if (!app)
      return;

    QMetaObject::invokeMethod(
      app,
      [guard, names, fd, error] {
        if (guard)
          guard->finish(names, fd, error);
      },
      Qt::QueuedConnection);
  });
}

/**
 * @brief Stores a finished scan, logs each distinct plugin error once, and announces the result
 *        before starting the scan that was asked for meanwhile.
 */
void IO::Drivers::CansubDiscovery::finish(const QStringList& names,
                                          const QList<bool>& fd,
                                          const QString& error)
{
  SS_ASSERT_LOG(m_pending);
  SS_ASSERT_LOG(names.size() == fd.size());

  if (!error.isEmpty() && error != m_loggedError)
    qWarning() << "CAN plugin error:" << kPluginKey << error;

  m_pending     = false;
  m_loggedError = error;
  lastScan()    = Scan{true, names, fd};
  Q_EMIT finished();

  if (!m_queued)
    return;

  m_queued = false;
  start();
}
