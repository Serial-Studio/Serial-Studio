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

#ifdef BUILD_COMMERCIAL

#  include <atomic>
#  include <memory>
#  include <QObject>
#  include <QSqlDatabase>
#  include <QString>
#  include <QStringList>
#  include <QVariantList>
#  include <QVariantMap>
#  include <vector>

#  include "Sessions/ReportData.h"

class QFile;
class QSqlQuery;
class QTextStream;

namespace Sessions {
struct SessionMark;

/**
 * @brief Bundle of SQL-fetched data the manager needs to render a session report.
 */
struct ReportPayload {
  int sessionId;
  bool ok;
  QString error;
  ReportData data;
  std::vector<DatasetSeries> series;
};

/**
 * @brief Shared pointer alias for ReportPayload, exchanged across threads.
 */
using ReportPayloadPtr = std::shared_ptr<ReportPayload>;

/**
 * @brief Worker that owns the session-database SQL connection on a dedicated thread.
 */
class DatabaseWorker : public QObject {
  Q_OBJECT

signals:
  void opened(const QString& filePath,
              const QVariantList& sessionList,
              const QVariantList& tagList,
              bool locked,
              const QString& passwordHash);
  void openFailed(const QString& filePath, const QString& error);
  void closed();
  void sessionListRefreshed(const QVariantList& sessionList);
  void tagListRefreshed(const QVariantList& tagList);
  void lockStateChanged(bool locked, const QString& passwordHash);
  void notesUpdated(int sessionId, const QString& notes);
  void mutationFinished(quint64 token, bool ok, const QString& error);
  void globalProjectJsonReady(const QString& json);
  void csvExportProgress(double percent);
  void csvExportFinished(const QString& outputPath, bool ok, const QString& error);
  void reportDataReady(const Sessions::ReportPayloadPtr& payload);
  void datasetListReady(int sessionId, const QVariantList& datasets);
  void streamStatsReady(int sessionId, const QVariantList& stats);
  void marksGenerated(int sessionId, int count, const QString& error);

public:
  explicit DatabaseWorker(QObject* parent = nullptr);
  ~DatabaseWorker() override;

  DatabaseWorker(DatabaseWorker&&)                 = delete;
  DatabaseWorker(const DatabaseWorker&)            = delete;
  DatabaseWorker& operator=(DatabaseWorker&&)      = delete;
  DatabaseWorker& operator=(const DatabaseWorker&) = delete;

  void requestCancel();

public slots:
  void openDatabase(const QString& filePath);
  void closeDatabase();
  void refreshAll();

  void deleteSession(int sessionId, quint64 token);
  void setSessionNotes(int sessionId, const QString& notes, quint64 token);

  void addTag(const QString& label, quint64 token);
  void addTagAndAssign(int sessionId, const QString& label, quint64 token);
  void deleteTag(int tagId, quint64 token);
  void renameTag(int tagId, const QString& newLabel, quint64 token);
  void assignTag(int sessionId, int tagId, quint64 token);
  void unassignTag(int sessionId, int tagId, quint64 token);

  void updateMark(int markId, const QString& label, const QString& note, quint64 token);
  void deleteMark(int markId, quint64 token);
  void markValueChanges(
    int sessionId, int uniqueId, int mode, double number, const QString& text, quint64 token);

  void persistLock(const QString& passwordHash, quint64 token);

  void storeProjectMetadata(const QString& projectJson, const QString& projectTitle, quint64 token);
  void fetchGlobalProjectJson();

  void runCsvExport(int sessionId, const QString& outputPath);
  void runReportDataLoad(int sessionId,
                         bool includeCharts,
                         int chartMaxSamples,
                         const QVariantList& selectedUniqueIds);
  void runDatasetListLoad(int sessionId);
  void runStreamStatsLoad(int sessionId);

private:
  void refreshSessionListInternal();
  void refreshTagListInternal();
  void refreshLockStateInternal();

  void refreshMarksOf(int sessionId);
  [[nodiscard]] int sessionOfMark(int markId);
  [[nodiscard]] bool storeDataMarks(int sessionId,
                                    const QString& title,
                                    const std::vector<std::pair<qint64, QString>>& edges);
  [[nodiscard]] static QVariantMap markRow(const SessionMark& mark);

  [[nodiscard]] QVariantList tagsForSession(int sessionId);
  [[nodiscard]] static QString formatDateForDisplay(const QString& isoDate);

  [[nodiscard]] bool loadCsvColumns(int sessionId,
                                    std::vector<int>& uniqueIds,
                                    QStringList& headerCells,
                                    QString& errorOut);
  [[nodiscard]] bool streamCsvRows(QSqlQuery& readQ,
                                   QFile& file,
                                   QTextStream& out,
                                   const std::vector<int>& uniqueIds,
                                   qint64 totalRows,
                                   const QString& outputPath);
  [[nodiscard]] bool streamCsvRowsFromBlocks(int sessionId,
                                             QFile& file,
                                             QTextStream& out,
                                             const std::vector<int>& uniqueIds,
                                             qint64 totalRows,
                                             const QString& outputPath);

private:
  QSqlDatabase m_db;
  QString m_filePath;
  QString m_connectionName;
  QString m_passwordHash;
  bool m_locked;

  QVariantList m_sessionList;
  QVariantList m_tagList;

  std::atomic<bool> m_cancelRequested;
};

}  // namespace Sessions

Q_DECLARE_METATYPE(Sessions::ReportPayloadPtr)

#endif  // BUILD_COMMERCIAL
