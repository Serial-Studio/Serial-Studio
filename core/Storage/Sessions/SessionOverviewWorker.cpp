/*
 * Serial Studio
 * https://serial-studio.com/
 *
 * Copyright (C) 2020-2026 Alex Spataru
 *
 * This file is licensed under the Serial Studio Commercial License.
 *
 * For commercial terms, see LICENSES/LicenseRef-SerialStudio-Commercial.txt.
 *
 * SPDX-License-Identifier: LicenseRef-SerialStudio-Commercial
 */

#ifdef BUILD_COMMERCIAL

#  include "Sessions/SessionOverviewWorker.h"

#  include <atomic>
#  include <QThread>

#  include "Core/SSAssert.h"

//--------------------------------------------------------------------------------------------------
// Constants
//--------------------------------------------------------------------------------------------------

// Makes every connection name unique in the process; QSqlDatabase names are global
static std::atomic<quint64> s_overviewConnections{0};

//--------------------------------------------------------------------------------------------------
// Connection helpers
//--------------------------------------------------------------------------------------------------

/**
 * @brief Opens @p filePath read-only under a fresh connection name, returned through
 *        @p connection. The caller closes it with closeOverviewDb() on the same thread.
 */
[[nodiscard]] static QSqlDatabase openOverviewDb(const QString& filePath, QString& connection)
{
  const quint64 serial = s_overviewConnections.fetch_add(1, std::memory_order_relaxed);
  connection           = QStringLiteral("ss_overview_%1").arg(serial);

  auto db = QSqlDatabase::addDatabase(QStringLiteral("QSQLITE"), connection);
  db.setConnectOptions(QStringLiteral("QSQLITE_OPEN_READONLY"));
  db.setDatabaseName(filePath);
  if (!db.open())
    qWarning() << "[Sessions] overview could not open" << filePath << db.lastError().text();

  return db;
}

/**
 * @brief Closes and forgets a connection opened by openOverviewDb(). The handle is cleared first:
 *        removing a connection that a live handle still names is reported by Qt as a leak.
 */
static void closeOverviewDb(QSqlDatabase& db, QString& connection)
{
  if (db.isValid())
    db.close();

  db = QSqlDatabase();
  if (!connection.isEmpty())
    QSqlDatabase::removeDatabase(connection);

  connection.clear();
}

/**
 * @brief A sample source over @p db for one dataset, valid while @p db stays open.
 */
[[nodiscard]] static Sessions::SampleSource overviewSource(
  const QSqlDatabase& db, const QString& columns, int sessionId, int uniqueId, qint64 maxSpanNs)
{
  return [db, columns, sessionId, uniqueId, maxSpanNs](
           qint64 fromNs, qint64 toNs, Sessions::SampleWindow& out) {
    return Sessions::decodeSampleWindow(
      db, columns, sessionId, uniqueId, fromNs, toNs, maxSpanNs, out);
  };
}

//--------------------------------------------------------------------------------------------------
// One-shot read for the API
//--------------------------------------------------------------------------------------------------

/**
 * @brief Fills @p reply from an open connection. Kept apart from readOverview() so every copy of
 *        the connection handle is gone before the connection is removed.
 */
static void fillOverviewReply(
  const QSqlDatabase& db, int sessionId, int uniqueId, int columns, Sessions::OverviewReply& reply)
{
  using namespace Sessions;

  const auto summary = loadDatasetSummary(db, sessionId, uniqueId);
  reply.status       = summary.status;
  reply.samples      = summary.samples;
  if (summary.status != OverviewStatus::Ok)
    return;

  reply.fromNs = reply.fromNs < 0 ? summary.firstNs() : reply.fromNs;
  reply.toNs   = reply.toNs < 0 ? summary.lastNs() + 1 : reply.toNs;
  if (reply.toNs <= reply.fromNs) {
    reply.status = OverviewStatus::BadRequest;
    return;
  }

  const auto source = overviewSource(db, blockColumns(db), sessionId, uniqueId, summary.maxSpanNs);
  if (!reduceToColumns(summary, reply.fromNs, reply.toNs, columns, source, reply.columns))
    reply.status = OverviewStatus::Damaged;
}

/**
 * @brief Reads one dataset's columns from a session file on the calling thread.
 */
Sessions::OverviewReply Sessions::readOverview(
  const QString& filePath, int sessionId, int uniqueId, qint64 fromNs, qint64 toNs, int columns)
{
  OverviewReply reply{OverviewStatus::BadRequest, fromNs, toNs, 0, {}};
  if (filePath.isEmpty() || columns < 1 || columns > kMaxOverviewColumns)
    return reply;

  QString connection;
  auto db      = openOverviewDb(filePath, connection);
  reply.status = OverviewStatus::NotOpen;
  if (db.isOpen())
    fillOverviewReply(db, sessionId, uniqueId, columns, reply);

  closeOverviewDb(db, connection);
  return reply;
}

//--------------------------------------------------------------------------------------------------
// Constructor & destructor
//--------------------------------------------------------------------------------------------------

/**
 * @brief Builds a worker with no file open.
 */
Sessions::OverviewWorker::OverviewWorker(QObject* parent) : QObject(parent) {}

/**
 * @brief Closes the connection if the owner did not. The owner closes it on the worker's thread
 *        before that thread stops; this is the fallback for a worker that never ran.
 */
Sessions::OverviewWorker::~OverviewWorker()
{
  close();
}

//--------------------------------------------------------------------------------------------------
// File
//--------------------------------------------------------------------------------------------------

/**
 * @brief Opens @p filePath read-only, replacing any file already open.
 */
bool Sessions::OverviewWorker::open(const QString& filePath)
{
  SS_ASSERT_LOG(QThread::currentThread() == thread());

  close();
  if (filePath.isEmpty())
    return false;

  m_db = openOverviewDb(filePath, m_connection);
  if (!m_db.isOpen()) {
    close();
    return false;
  }

  m_columns = blockColumns(m_db);
  return true;
}

/**
 * @brief Closes the file. Safe to call twice.
 */
void Sessions::OverviewWorker::close()
{
  closeOverviewDb(m_db, m_connection);
  m_columns.clear();
}

//--------------------------------------------------------------------------------------------------
// Reads
//--------------------------------------------------------------------------------------------------

/**
 * @brief The outline of @p sessionId: span, numeric datasets, marks and loss records.
 */
std::shared_ptr<const Sessions::SessionOutline> Sessions::OverviewWorker::outline(int sessionId)
{
  SS_ASSERT_LOG(QThread::currentThread() == thread());

  auto out       = std::make_shared<SessionOutline>();
  out->sessionId = sessionId;
  if (m_db.isOpen())
    *out = loadSessionOutline(m_db, sessionId);

  return out;
}

/**
 * @brief The block summaries of one dataset.
 */
Sessions::DatasetSummaryPtr Sessions::OverviewWorker::summary(int sessionId, int uniqueId)
{
  SS_ASSERT_LOG(QThread::currentThread() == thread());

  auto out = std::make_shared<DatasetSummary>();
  if (m_db.isOpen())
    *out = loadDatasetSummary(m_db, sessionId, uniqueId);

  return out;
}

/**
 * @brief The decoded samples of a window, or null when it cannot be read or holds too many.
 */
Sessions::SampleWindowPtr Sessions::OverviewWorker::window(
  int sessionId, int uniqueId, qint64 fromNs, qint64 toNs, qint64 maxSpanNs)
{
  SS_ASSERT_LOG(QThread::currentThread() == thread());

  auto out = std::make_shared<SampleWindow>();
  if (!m_db.isOpen() || !source(sessionId, uniqueId, maxSpanNs)(fromNs, toNs, *out))
    return nullptr;

  return out;
}

/**
 * @brief What a cursor pair reads from one dataset; @p aNs must not be after @p bNs.
 */
Sessions::CursorReadout Sessions::OverviewWorker::readout(
  int sessionId, int uniqueId, const DatasetSummaryPtr& summary, qint64 aNs, qint64 bNs)
{
  SS_ASSERT_LOG(QThread::currentThread() == thread());

  const double nan = std::numeric_limits<double>::quiet_NaN();
  CursorReadout out{
    nan, nan, {-1, 0.0, 0.0, 0.0}
  };
  if (!m_db.isOpen() || !summary || summary->status != OverviewStatus::Ok)
    return out;

  const auto reader = source(sessionId, uniqueId, summary->maxSpanNs);
  out.valueA        = valueAtTime(*summary, aNs, reader);
  out.valueB        = valueAtTime(*summary, bNs, reader);
  out.between       = rangeStatistics(*summary, std::min(aNs, bNs), std::max(aNs, bNs), reader);
  return out;
}

/**
 * @brief The sample source of one dataset over the worker's connection.
 */
Sessions::SampleSource Sessions::OverviewWorker::source(int sessionId,
                                                        int uniqueId,
                                                        qint64 maxSpanNs)
{
  return overviewSource(m_db, m_columns, sessionId, uniqueId, maxSpanNs);
}

#endif  // BUILD_COMMERCIAL
