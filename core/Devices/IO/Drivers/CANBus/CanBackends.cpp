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

#include "IO/Drivers/CANBus/CanBackends.h"

#include <QCanBus>

#include "IO/Drivers/CANBus/CansubDiscovery.h"
#include "IO/Drivers/CANBus/GsUsbCanBackend.h"
#include "IO/Drivers/CANBus/SeeedCanBackend.h"
#include "IO/Drivers/CANBus/SlcanBackend.h"

/**
 * @brief Returns every synthetic CAN backend; add a row here to register a new one.
 */
const QList<IO::Drivers::CanBackends::Entry>& IO::Drivers::CanBackends::all()
{
  static const QList<Entry> entries = {
    GsUsbCanBackend::registration(),
    SlcanBackend::registration(),
    SeeedCanBackend::registration(),
  };
  return entries;
}

/**
 * @brief Returns the backend registered under @p key, or nullptr when none matches.
 */
const IO::Drivers::CanBackends::Entry* IO::Drivers::CanBackends::find(const QString& key)
{
  for (const Entry& entry : all())
    if (entry.key == key)
      return &entry;

  return nullptr;
}

/**
 * @brief Returns the Qt CAN plugins plus every supported synthetic backend.
 */
QStringList IO::Drivers::CanBackends::pluginKeys()
{
  QStringList list = QCanBus::instance()->plugins();
  for (const Entry& backend : all())
    if (backend.supported)
      list.append(backend.key);

  return list;
}

/**
 * @brief Resolves the saved plugin by key. An index saved before the CANsub plugin was bundled
 *        counts against the list without it: that plugin sorts first and shifted every index.
 */
quint8 IO::Drivers::CanBackends::savedPluginIndex(const QSettings& settings,
                                                  const QStringList& plugins)
{
  const int named = plugins.indexOf(settings.value("CanBusDriver/plugin").toString());
  if (named >= 0)
    return static_cast<quint8>(named);

  QStringList legacy = plugins;
  legacy.removeAll(QLatin1String(CansubDiscovery::kPluginKey));
  const int index = settings.value("CanBusDriver/pluginIndex", 0).toInt();
  if (index < 0 || index >= legacy.count())
    return 0;

  return static_cast<quint8>(plugins.indexOf(legacy.at(index)));
}
