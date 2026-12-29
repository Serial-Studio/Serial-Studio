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

#  include "Sessions/SessionMarks.h"

#  include <QMetaObject>
#  include <vector>

#  include "Core/SSAssert.h"
#  include "Sessions/DatabaseManager.h"
#  include "Sessions/Player.h"

//--------------------------------------------------------------------------------------------------
// Session marks (spec 0146): the Historian window's and the API's view of them
//--------------------------------------------------------------------------------------------------

/**
 * @brief The marks of the selected session, in time order, as the session list carries them.
 */
QVariantList Sessions::DatabaseManager::selectedSessionMarks() const
{
  if (m_selectedSessionId < 0)
    return {};

  return sessionMetadata(m_selectedSessionId).value("marks").toList();
}

/**
 * @brief The session a cached mark belongs to, or -1.
 */
int Sessions::DatabaseManager::sessionOfMark(int markId) const
{
  for (const auto& v : m_sessionList) {
    const auto session = v.toMap();
    for (const auto& mark : session.value("marks").toList())
      if (mark.toMap().value("markId").toInt() == markId)
        return session.value("session_id").toInt();
  }

  return -1;
}

/**
 * @brief The mark times of a session, for the replay's previous and next mark.
 */
std::vector<qint64> Sessions::DatabaseManager::markTimesOf(int sessionId) const
{
  std::vector<qint64> times;
  for (const auto& mark : sessionMetadata(sessionId).value("marks").toList())
    times.push_back(mark.toMap().value("timestampNs").toLongLong());

  return times;
}

/**
 * @brief Opens the replay of a mark's session positioned at the mark. The player applies the
 *        position when its load finishes, since the open is asynchronous.
 */
bool Sessions::DatabaseManager::replayAtMark(int markId)
{
  const int sessionId = sessionOfMark(markId);
  if (sessionId < 0 || m_filePath.isEmpty())
    return false;

  SS_ASSERT(m_player != nullptr, return false);
  qint64 timestampNs = 0;
  for (const auto& mark : sessionMetadata(sessionId).value("marks").toList())
    if (mark.toMap().value("markId").toInt() == markId)
      timestampNs = mark.toMap().value("timestampNs").toLongLong();

  m_player->openFile(m_filePath, sessionId);
  m_player->setMarkTimes(markTimesOf(sessionId));
  m_player->seekToSessionTime(timestampNs);
  return true;
}

/**
 * @brief Renames a mark and replaces its note. Refused for the session being recorded, like its
 *        note; the worker checks again on its own thread.
 */
bool Sessions::DatabaseManager::updateMark(int markId, const QString& label, const QString& note)
{
  const int sessionId = sessionOfMark(markId);
  if (!isOpen() || sessionId < 0 || refuseLive(sessionId))
    return false;

  if (markTextProblem(label, note) != MarkProblem::None)
    return false;

  setBusy(true);
  QMetaObject::invokeMethod(m_worker,
                            "updateMark",
                            Qt::QueuedConnection,
                            Q_ARG(int, markId),
                            Q_ARG(QString, label),
                            Q_ARG(QString, note),
                            Q_ARG(quint64, nextToken()));
  return true;
}

/**
 * @brief Deletes one mark of a session that is not being recorded. The file lock refuses it, as
 *        it refuses every deletion.
 */
bool Sessions::DatabaseManager::deleteMark(int markId)
{
  const int sessionId = sessionOfMark(markId);
  if (!isOpen() || m_locked || sessionId < 0 || refuseLive(sessionId))
    return false;

  setBusy(true);
  QMetaObject::invokeMethod(
    m_worker, "deleteMark", Qt::QueuedConnection, Q_ARG(int, markId), Q_ARG(quint64, nextToken()));
  return true;
}

/**
 * @brief Asks the worker for one mark at each time a dataset enters a value (or changes at all,
 *        @p mode 0). The outcome arrives as marksGenerated, with the count or the refusal.
 */
bool Sessions::DatabaseManager::markValueChanges(
  int sessionId, int uniqueId, int mode, double number, const QString& text)
{
  if (!isOpen() || sessionId < 0 || refuseLive(sessionId))
    return false;

  setBusy(true);
  QMetaObject::invokeMethod(m_worker,
                            "markValueChanges",
                            Qt::QueuedConnection,
                            Q_ARG(int, sessionId),
                            Q_ARG(int, uniqueId),
                            Q_ARG(int, mode),
                            Q_ARG(double, number),
                            Q_ARG(QString, text),
                            Q_ARG(quint64, nextToken()));
  return true;
}

#endif  // BUILD_COMMERCIAL
