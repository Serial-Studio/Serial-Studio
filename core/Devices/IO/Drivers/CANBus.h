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

#include <QByteArray>
#include <QCanBusDevice>
#include <QCanBusFrame>
#include <QElapsedTimer>
#include <QList>
#include <QObject>
#include <QSet>
#include <QSettings>
#include <QString>
#include <QTimer>
#include <QVariantMap>

#include "Core/IO/HAL_Driver.h"
#include "IO/Drivers/CANBus/CansubDiscovery.h"
#include "Protocols/CAN/CanReassembly.h"

namespace IO {
namespace Drivers {
/**
 * @brief HAL driver for CAN and CAN FD interfaces via Qt QCanBus.
 */
class CANBus : public HAL_Driver {
  // clang-format off
  Q_OBJECT
  Q_PROPERTY(quint8 pluginIndex
             READ pluginIndex
             WRITE setPluginIndex
             NOTIFY pluginIndexChanged)
  Q_PROPERTY(quint8 interfaceIndex
             READ interfaceIndex
             WRITE setInterfaceIndex
             NOTIFY interfaceIndexChanged)
  Q_PROPERTY(quint32 bitrate
             READ bitrate
             WRITE setBitrate
             NOTIFY bitrateChanged)
  Q_PROPERTY(quint32 dataBitrate
             READ dataBitrate
             WRITE setDataBitrate
             NOTIFY dataBitrateChanged)
  Q_PROPERTY(bool canFD
             READ canFD
             WRITE setCanFD
             NOTIFY canFDChanged)
  Q_PROPERTY(bool interfaceSupportsFD
             READ interfaceSupportsFD
             NOTIFY interfaceSupportsFDChanged)
  Q_PROPERTY(bool loopback
             READ loopback
             WRITE setLoopback
             NOTIFY loopbackChanged)
  Q_PROPERTY(bool listenOnly
             READ listenOnly
             WRITE setListenOnly
             NOTIFY listenOnlyChanged)
  Q_PROPERTY(bool tpReassembly
             READ tpReassembly
             WRITE setTpReassembly
             NOTIFY tpReassemblyChanged)
  Q_PROPERTY(QStringList pluginList
             READ pluginList
             NOTIFY availablePluginsChanged)
  Q_PROPERTY(QStringList interfaceList
             READ interfaceList
             NOTIFY availableInterfacesChanged)
  Q_PROPERTY(QStringList bitrateList
             READ bitrateList
             CONSTANT)
  Q_PROPERTY(QStringList dataBitrateList
             READ dataBitrateList
             CONSTANT)
  Q_PROPERTY(QString interfaceError
             READ interfaceError
             NOTIFY interfaceErrorChanged)
  // clang-format on

signals:
  void canFDChanged();
  void bitrateChanged();
  void dataBitrateChanged();
  void interfaceSupportsFDChanged();
  void loopbackChanged();
  void listenOnlyChanged();
  void tpReassemblyChanged();
  void pluginIndexChanged();
  void interfaceIndexChanged();
  void availablePluginsChanged();
  void availableInterfacesChanged();
  void interfaceErrorChanged();
  void connectionError(const QString& error);

public:
  explicit CANBus();
  ~CANBus();

  CANBus(CANBus&&)                 = delete;
  CANBus(const CANBus&)            = delete;
  CANBus& operator=(CANBus&&)      = delete;
  CANBus& operator=(const CANBus&) = delete;

  void close() override;

  [[nodiscard]] bool isOpen() const noexcept override;
  [[nodiscard]] bool isConnecting() const noexcept override;
  [[nodiscard]] bool isReadable() const noexcept override;
  [[nodiscard]] bool isWritable() const noexcept override;
  [[nodiscard]] bool configurationOk() const noexcept override;
  [[nodiscard]] qint64 write(const QByteArray& data) override;
  [[nodiscard]] bool open(const QIODevice::OpenMode mode) override;
  bool selectByIdentifier(const QJsonObject& id) override;
  void applyConnectionSettings(const QJsonObject& settings) override;
  [[nodiscard]] QString exclusiveResource() const override;
  [[nodiscard]] QJsonObject deviceIdentifier() const override;
  [[nodiscard]] QList<IO::DriverProperty> driverProperties() const override;

  [[nodiscard]] bool canFD() const;
  [[nodiscard]] bool loopback() const;
  [[nodiscard]] bool listenOnly() const;
  [[nodiscard]] bool tpReassembly() const;
  [[nodiscard]] bool interfaceSupportsFD() const;
  [[nodiscard]] quint8 pluginIndex() const;
  [[nodiscard]] quint8 interfaceIndex() const;
  [[nodiscard]] quint32 bitrate() const;
  [[nodiscard]] quint32 dataBitrate() const;

  [[nodiscard]] QStringList pluginList() const;
  [[nodiscard]] QStringList interfaceList() const;
  [[nodiscard]] QStringList bitrateList() const;
  [[nodiscard]] QStringList dataBitrateList() const;
  [[nodiscard]] QString interfaceError() const;

  [[nodiscard]] Q_INVOKABLE QVariantMap reassemblyCounters() const;
  [[nodiscard]] Q_INVOKABLE QString pluginDisplayName(const QString& plugin) const;

public slots:
  void setDriverProperty(const QString& key, const QVariant& value) override;
  void setupExternalConnections();
  void setCanFD(const bool enabled);
  void setLoopback(const bool enabled);
  void setListenOnly(const bool enabled);
  void setTpReassembly(const bool enabled);
  void setBitrate(const quint32 bitrate);
  void setDataBitrate(const quint32 bitrate);
  void setPluginIndex(const quint8 index);
  void setInterfaceIndex(const quint8 index);

private slots:
  void refreshPlugins();
  void onCansubScanFinished();
  void onFramesReceived();
  void onStateChanged(QCanBusDevice::CanBusDeviceState state);
  void onErrorOccurred(QCanBusDevice::CanBusError error);

private:
  void doClose();
  void refreshInterfaces();
  void listCansubInterfaces();
  void publishInterfaces(const QString& plugin, const QString& previous_error, bool clamp_index);
  [[nodiscard]] bool canSupportAvailable() const;
  [[nodiscard]] QString noInterfacesHint(const QString& plugin) const;
  [[nodiscard]] QString connectionErrorHint(const QString& plugin,
                                            const QString& interface_name) const;

  void showCanSupportError();
  [[nodiscard]] bool validateOpenPreconditions();
  void wireCanBusSignals();
  [[nodiscard]] CapturedData::SteadyTimePoint rebaseFrameTimestamp(
    qint64 stampUsec, CapturedData::SteadyTimePoint now) noexcept;

  void flushFrameBatch();
  void reportDropToManager();
  void publishReassembled(quint32 can_id,
                          const QByteArray& payload,
                          CapturedData::SteadyTimePoint stamp);
  [[nodiscard]] bool routeReassembly(quint32 can_id,
                                     bool extended,
                                     const QByteArray& payload,
                                     CapturedData::SteadyTimePoint stamp);

private:
  QCanBusDevice* m_device;
  QElapsedTimer m_errorBoxTimer;
  QTimer m_hotplugDebounce;
  CansubDiscovery m_cansub;

  bool m_canFD;
  bool m_loopback;
  bool m_listenOnly;
  bool m_tpReassembly;
  quint8 m_pluginIndex;
  quint8 m_interfaceIndex;
  quint32 m_bitrate;
  quint32 m_dataBitrate;

  bool m_hwStampAnchored;
  CapturedData::SteadyClock::duration m_hwStampOffset;

  qsizetype m_batchedFrames;
  quint64 m_nonDataFrames;
  QByteArray m_frameBatch;
  CapturedData::SteadyTimePoint m_batchFirstStamp;
  CapturedData::SteadyTimePoint m_batchLastStamp;
  CapturedData::SteadyTimePoint m_batchEndStamp;

  IsoTpReassembler m_isoTp;
  J1939TransportReassembler m_j1939;

  QSettings m_settings;
  QString m_interfaceError;
  QString m_wantedInterface;
  QStringList m_pluginList;
  QStringList m_interfaceList;
  QList<bool> m_interfaceFdCapable;
  QSet<QString> m_loggedPluginErrors;
};
}  // namespace Drivers
}  // namespace IO
