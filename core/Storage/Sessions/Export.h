/*
 * Serial Studio
 * https://serial-studio.com/
 *
 * Copyright (C) 2020–2025 Alex Spataru
 *
 * This file is licensed under the Serial Studio Commercial License.
 *
 * For commercial terms, see LICENSES/LicenseRef-SerialStudio-Commercial.txt.
 *
 * SPDX-License-Identifier: LicenseRef-SerialStudio-Commercial
 */

#pragma once

#include <atomic>
#include <cstddef>
#include <new>
#include <optional>
#include <QCryptographicHash>
#include <QMap>
#include <QMutex>
#include <QObject>
#include <QSettings>
#include <QSqlDatabase>
#include <QSqlQuery>
#include <QTimer>

#include "Core/Bus/Subscription.h"
#include "Core/DataModel/DataBlock.h"
#include "Core/DataModel/ExportSchema.h"
#include "Core/DataModel/Frame.h"
#include "Core/DataModel/FrameConsumer.h"
#include "Core/IO/IRawByteTap.h"
#include "Core/SSAssert.h"
#include "DataModel/DataTable.h"
#include "DataModel/ExportStructure.h"
#include "IO/PipelineHost.h"
#include "Sessions/BlockCompactor.h"
#include "Sessions/BlockFingerprint.h"
#include "Sessions/LossLedger.h"
#include "Sessions/SessionMarks.h"

class AppState;

namespace Core::Bus {
class MessageBus;
}  // namespace Core::Bus

namespace DataModel {
class ControlScript;
class FrameBuilder;
class ProjectModel;
}  // namespace DataModel

#ifdef BUILD_COMMERCIAL

namespace Sessions {
class Export;

/**
 * @brief Raw driver bytes paired with device id and capture timestamp.
 */
struct TimestampedRawBytes {
  int deviceId;
  IO::CapturedDataPtr data;
};

/**
 * @brief One changed data-table register captured for the table_snapshots table.
 */
struct TableSnapshotEntry {
  DataModel::TimestampedFrame::SteadyTimePoint timestamp;
  QString tableName;
  QString registerName;
  DataModel::RegisterValue value;
};

/**
 * @brief Background worker that persists frames and raw bytes to SQLite.
 */
class ExportWorker : public DataModel::FrameConsumerWorker<DataModel::DataBlockPtr> {
  Q_OBJECT

signals:
  void sessionIdAssigned(int sessionId);
  void writeFailed();
  void markStored(const QString& label, qint64 timestampNs, bool ok);

public:
  ExportWorker(moodycamel::ReaderWriterQueue<DataModel::DataBlockPtr>* blockQueue,
               std::atomic<bool>* enabled,
               std::atomic<size_t>* queueSize,
               moodycamel::ReaderWriterQueue<TimestampedRawBytes>* rawQueue,
               moodycamel::ReaderWriterQueue<TableSnapshotEntry>* snapshotQueue,
               QMutex* projectSnapshotMutex,
               const QByteArray* projectSnapshot,
               const QByteArray* viewStateSnapshot,
               const std::atomic<bool>* controlScriptSeen,
               const std::atomic<quint64>* linkDroppedFrames,
               const std::atomic<quint64>* linkOverflowBytes,
               const std::atomic<bool>* pinBaselineToInjectionEpoch,
               std::atomic<bool>* writeFailure,
               std::atomic<quint64>* droppedBlocks);
  ~ExportWorker() override;

  void closeResources() override;
  [[nodiscard]] bool isResourceOpen() const override;
  void processData() override;
  void bindLossQueue(moodycamel::ReaderWriterQueue<LossEntry>* queue);
  void bindMarkQueue(moodycamel::ReaderWriterQueue<MarkEntry>* queue);

public slots:
  void setTemplateFrame(const DataModel::Frame& frame);
  void applyPublishedStructure(const DataModel::Frame& frame);
  void storeViewState();

protected:
  void processItems(const std::vector<DataModel::DataBlockPtr>& items) override;

private:
  void createDatabase(const DataModel::Frame& frame);
  void insertSession(const DataModel::Frame& frame, const QDateTime& dt);
  void writeColumnDefs(const DataModel::Frame& frame);
  void storeProjectMetadata(const DataModel::Frame& frame);
  void prepareHotpathQueries();
  void writeRawBytes();
  void writeTableSnapshots();
  void writeLosses();
  void writeMarks();
  void discardMarks();
  void writeBlocks(const DataModel::DataBlockPtr& block);
  void insertBlockRow(const DataModel::DataBlock& block,
                      const DataModel::BlockColumn& column,
                      qint64 t0Ns,
                      qint64 dtNs,
                      const QByteArray& timesBlob);
  void finalizeSession();
  SS_COLD void noteWriteFailure(qint64 droppedBlocks, const QString& what);

  [[nodiscard]] QJsonObject buildReplayProjectJson(const DataModel::Frame& frame) const;
  [[nodiscard]] QString buildReproClassJson() const;

private:
  bool m_dbOpen;
  int m_sessionId;
  DataModel::ExportStructure m_structure;
  std::optional<QSqlDatabase> m_db;
  DataModel::ExportSchema m_schema;
  DataModel::TimestampedFrame::SteadyTimePoint m_steadyBaseline;
  qint64 m_lastRawBytesNs;
  QCryptographicHash m_rawHash;
  QCryptographicHash m_blocksHash;
  StorageOptions m_storage;
  BlockCompactor m_compactor;

  std::optional<QSqlQuery> m_blockQuery;
  std::optional<QSqlQuery> m_rawBytesQuery;
  std::optional<QSqlQuery> m_tableSnapshotQuery;

  moodycamel::ReaderWriterQueue<TimestampedRawBytes>* m_rawQueue;
  moodycamel::ReaderWriterQueue<TableSnapshotEntry>* m_snapshotQueue;
  QMutex* m_projectSnapshotMutex;
  const QByteArray* m_projectSnapshot;
  const QByteArray* m_viewStateSnapshot;
  const std::atomic<bool>* m_controlScriptSeen;
  const std::atomic<quint64>* m_linkDroppedFrames;
  const std::atomic<quint64>* m_linkOverflowBytes;
  const std::atomic<bool>* m_pinBaselineToInjectionEpoch;
  std::atomic<bool>* m_writeFailure;
  std::atomic<quint64>* m_droppedBlocks;
  moodycamel::ReaderWriterQueue<LossEntry>* m_lossQueue;
  moodycamel::ReaderWriterQueue<MarkEntry>* m_markQueue;
};

/**
 * @brief Session-database export controller (Pro) driving the SQLite worker.
 */
class Export
  : public DataModel::FrameConsumer<DataModel::DataBlockPtr>
  , public IO::IRawByteTap {
  // clang-format off
  Q_OBJECT
  Q_PROPERTY(bool isOpen
             READ isOpen
             NOTIFY openChanged)
  Q_PROPERTY(bool exportEnabled
             READ exportEnabled
             WRITE setExportEnabled
             NOTIFY enabledChanged)
  Q_PROPERTY(int currentSessionId
             READ currentSessionId
             NOTIFY currentSessionIdChanged)
  Q_PROPERTY(bool writeFailed
             READ writeFailed
             NOTIFY writeErrorChanged)
  // clang-format on

signals:
  void openChanged();
  void enabledChanged();
  void writeErrorChanged();
  void currentSessionIdChanged();

private:
  explicit Export();
  Export(Export&&)                 = delete;
  Export(const Export&)            = delete;
  Export& operator=(Export&&)      = delete;
  Export& operator=(const Export&) = delete;

  ~Export();

public:
  [[nodiscard]] static Export& instance();
  void attachMessageBus(Core::Bus::MessageBus& bus);

  [[nodiscard]] bool isOpen() const;
  [[nodiscard]] bool writeFailed() const;
  [[nodiscard]] bool exportEnabled() const;
  [[nodiscard]] bool sinkActive() const noexcept override;
  [[nodiscard]] int currentSessionId() const;
  [[nodiscard]] quint64 rawOverruns() const;
  [[nodiscard]] quint64 droppedBlocks() const;
  [[nodiscard]] quint64 snapshotOverruns() const;
  [[nodiscard]] MarkRequest addMark(const QString& label, const QString& note, MarkOrigin origin);

  [[nodiscard]] static int currentSessionIdOrNone();

public slots:
  void closeFile();
  void setupExternalConnections();
  void setExportEnabled(const bool enabled);
  void setSettingsPersistent(const bool persistent);
  void setRegressionBaselinePinned(const bool pinned);
  void ingestBlock(const DataModel::DataBlockPtr& block) override;
  void hotpathTxRawBytes(int deviceId, const IO::CapturedDataPtr& data);
  void onDeviceBytes(int deviceId, const IO::CapturedDataPtr& data) override;
  void placeMark();

protected:
  DataModel::FrameConsumerWorkerBase* createWorker() override;

private slots:
  void onWorkerOpenChanged();
  void onWorkerWriteFailed();
  void onSessionBoundary(bool connected, bool paused);
  void captureTableSnapshots();
  void onWorkerSessionIdAssigned(int sessionId);
  void refreshViewStateSnapshot(const QString& json);
  void pushViewStateToWorker();
  void onWorkerMarkStored(const QString& label, qint64 timestampNs, bool ok);

private:
  void wireViewState();
  void wireProjectSnapshot();
  void refreshProjectSnapshot();
  void refreshTemplateFrame();
  void resetSessionHealthBaseline();
  void sampleSessionHealth();
  void flushLossLedger();
  void offerLosses();
  [[nodiscard]] std::vector<LossReading> lossReadings() const;

private:
  static constexpr std::size_t kCacheLine = 64;

  QSettings m_settings;
  alignas(kCacheLine) std::atomic<bool> m_isOpen;
  alignas(kCacheLine) std::atomic<bool> m_exportEnabled;
  alignas(kCacheLine) std::atomic<int> m_currentSessionId;
  bool m_persistSettings;
  bool m_exportRequested;
  bool m_licenseReplay;

  moodycamel::ReaderWriterQueue<TimestampedRawBytes> m_rawBytesQueue;
  moodycamel::ReaderWriterQueue<TableSnapshotEntry> m_tableSnapshotQueue;
  moodycamel::ReaderWriterQueue<LossEntry> m_lossQueue;
  moodycamel::ReaderWriterQueue<MarkEntry> m_markQueue;
  int m_markSessionId;
  int m_marksPlaced;

  QMap<QString, QMap<QString, DataModel::RegisterValue>> m_lastTableSnapshot;

  QMutex m_projectSnapshotMutex;
  QByteArray m_projectSnapshot;
  QByteArray m_viewStateSnapshot;
  QTimer m_viewStateDebounce;

  alignas(kCacheLine) std::atomic<bool> m_controlScriptSeen;
  alignas(kCacheLine) std::atomic<bool> m_writeFailure;
  alignas(kCacheLine) std::atomic<quint64> m_rawOverruns;
  alignas(kCacheLine) std::atomic<quint64> m_droppedBlocks;
  alignas(kCacheLine) std::atomic<bool> m_pinBaselineToInjectionEpoch;
  alignas(kCacheLine) std::atomic<quint64> m_linkDroppedFrames;
  alignas(kCacheLine) std::atomic<quint64> m_linkOverflowBytes;
  quint64 m_lastLinkDroppedSample;
  quint64 m_lastLinkOverflowSample;
  alignas(kCacheLine) std::atomic<quint64> m_snapshotOverruns;
  LossLedger m_lossLedger;

  AppState* m_appState;
  DataModel::ProjectModel* m_projectModel;
  DataModel::FrameBuilder* m_frameBuilder;
  DataModel::Frame m_sessionStructure;
  DataModel::ControlScript* m_controlScript;
  IO::PipelineHost* m_pipelineHost;
  Core::Bus::MessageBus* m_bus;
  Core::Bus::Subscription m_licenseWatch;
  Core::Bus::Subscription m_viewStateWatch;
  Core::Bus::Subscription m_closeOnModeChange;
  Core::Bus::Subscription m_snapshotOnModeChange;
};

}  // namespace Sessions

#endif  // BUILD_COMMERCIAL
