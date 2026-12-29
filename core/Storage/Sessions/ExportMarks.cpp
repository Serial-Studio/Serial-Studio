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

#  include <QSqlError>
#  include <QThread>

#  include "Core/SSAssert.h"
#  include "DataModel/NotificationCenter.h"
#  include "DataModel/PipelineModules.h"
#  include "Sessions/Export.h"

//--------------------------------------------------------------------------------------------------
// Session marks (spec 0146): the controller's side, main thread
//--------------------------------------------------------------------------------------------------

/**
 * @brief A session time as the confirmation shows it: hours, minutes, seconds and tenths.
 */
static QString markClock(qint64 timestampNs)
{
  const qint64 tenths = qMax<qint64>(0, timestampNs) / 100'000'000;
  const qint64 secs   = tenths / 10;
  return QStringLiteral("%1:%2:%3.%4")
    .arg(secs / 3600)
    .arg((secs / 60) % 60, 2, 10, QLatin1Char('0'))
    .arg(secs % 60, 2, 10, QLatin1Char('0'))
    .arg(tenths % 10);
}

/**
 * @brief Places a mark on the session being recorded. The steady clock is read here, once, when
 *        the command is handled, and the worker only converts it against the session's time
 *        zero. An empty @p label becomes "Mark N", N counting the session's marks from 1. With
 *        no session there is nothing to attach a mark to, so the request is refused, not held.
 */
Sessions::MarkRequest Sessions::Export::addMark(const QString& label,
                                                const QString& note,
                                                MarkOrigin origin)
{
  SS_ASSERT_LOG(QThread::currentThread() == thread());

  MarkRequest request{MarkRefusal::NoSession, MarkProblem::None, QString()};
  const int session = currentSessionId();
  if (!isOpen() || session < 0)
    return request;

  if (m_markSessionId != session) {
    m_markSessionId = session;
    m_marksPlaced   = 0;
  }

  request.refusal = MarkRefusal::TooMany;
  if (m_marksPlaced >= kMaxMarksPerSession)
    return request;

  request.label   = label.isEmpty() ? tr("Mark %1").arg(m_marksPlaced + 1) : label;
  request.problem = markTextProblem(request.label, note);
  request.refusal = MarkRefusal::BadText;
  if (request.problem != MarkProblem::None)
    return request;

  request.refusal = MarkRefusal::Busy;
  MarkEntry entry{DataModel::TimestampedFrame::SteadyClock::now(), request.label, note, origin};
  if (!m_markQueue.try_enqueue(std::move(entry)))
    return request;

  ++m_marksPlaced;
  request.refusal = MarkRefusal::None;
  return request;
}

/**
 * @brief The Mark command: one action, no dialog. A refusal is said in a notification, since the
 *        operator pressed a key and is looking at the dashboard.
 */
void Sessions::Export::placeMark()
{
  const auto request = addMark(QString(), QString(), MarkOrigin::Operator);
  if (request.refusal == MarkRefusal::None)
    return;

  QString reason = tr("Wait a moment and try again.");
  if (request.refusal == MarkRefusal::NoSession)
    reason = tr("No session is being recorded.");

  if (request.refusal == MarkRefusal::TooMany)
    reason = tr("This session already holds the maximum number of marks.");

  DataModel::pipelineModules().notifications.postInfo(
    tr("Historian"), tr("Mark not placed"), reason);
}

/**
 * @brief Confirms a mark the worker stored, with its name and its time in the session, or says
 *        that the database did not take it.
 */
void Sessions::Export::onWorkerMarkStored(const QString& label, qint64 timestampNs, bool ok)
{
  auto& notifications = DataModel::pipelineModules().notifications;
  if (ok)
    notifications.postInfo(tr("Historian"), label, tr("Marked at %1").arg(markClock(timestampNs)));
  else
    notifications.postInfo(tr("Historian"), tr("Mark not stored"), label);
}

//--------------------------------------------------------------------------------------------------
// The worker's side of the mark lane
//--------------------------------------------------------------------------------------------------

/**
 * @brief Adopts the queue the controller places marks on; bound once, before any drain.
 */
void Sessions::ExportWorker::bindMarkQueue(moodycamel::ReaderWriterQueue<MarkEntry>* queue)
{
  SS_ASSERT(queue != nullptr, return);
  m_markQueue = queue;
}

/**
 * @brief Drains the mark queue into session_marks, timed against the session baseline. The worker
 *        is the only writer of a recording file, which is why live marks come through here and
 *        not through the Historian window's connection. Marks stay out of both fingerprints.
 *        One pass takes more than the queue can hold, so the pass at close leaves none behind.
 */
void Sessions::ExportWorker::writeMarks()
{
  if (!m_markQueue || !m_db || m_sessionId < 0 || !m_markQueue->peek())
    return;

  QSqlQuery insert(*m_db);
  if (!insert.prepare(QString::fromLatin1(kMarkInsertSql))) [[unlikely]] {
    qWarning() << "[SQLite] Prepare session_marks failed:" << insert.lastError().text();
    return;
  }

  if (!m_db->transaction()) [[unlikely]] {
    noteWriteFailure(0, QStringLiteral("mark transaction"));
    return;
  }

  constexpr size_t kMaxMarkBatch = 256;

  struct Stored {
    QString label;
    qint64 ns;
    bool ok;
  };

  std::vector<Stored> stored;
  stored.reserve(kMaxMarkBatch);
  MarkEntry entry;
  while (stored.size() < kMaxMarkBatch && m_markQueue->try_dequeue(entry)) {
    const qint64 ns = markTimeNs(entry.stamped, m_steadyBaseline);
    const bool ok   = insertMarkRow(insert, m_sessionId, ns, entry.label, entry.note, entry.origin);
    if (!ok) [[unlikely]]
      qWarning() << "[SQLite] Insert session_marks failed:" << insert.lastError().text();

    stored.push_back({entry.label, ns, ok});
  }

  const bool committed = m_db->commit();
  if (!committed) [[unlikely]] {
    m_db->rollback();
    noteWriteFailure(0, QStringLiteral("mark commit"));
  }

  for (const auto& mark : stored)
    Q_EMIT markStored(mark.label, mark.ns, mark.ok && committed);
}

/**
 * @brief Drops marks left in the queue after a session closed, so one requested in the instant
 *        the file was closing cannot be written into the next session. Each is reported as not
 *        stored: its caller was told it had been placed.
 */
void Sessions::ExportWorker::discardMarks()
{
  if (!m_markQueue)
    return;

  constexpr int kMaxStaleMarks = 4096;
  MarkEntry stale;
  int dropped = 0;
  while (dropped < kMaxStaleMarks && m_markQueue->try_dequeue(stale)) {
    ++dropped;
    Q_EMIT markStored(stale.label, 0, false);
  }
}

#endif  // BUILD_COMMERCIAL
