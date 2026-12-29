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
#  include <QSqlQuery>
#  include <utility>
#  include <vector>

#  include "Sessions/BlockReader.h"
#  include "Sessions/DatabaseWorker.h"
#  include "Sessions/Export.h"
#  include "Sessions/SessionMarks.h"

//--------------------------------------------------------------------------------------------------
// Session marks (spec 0146): the Historian's side, for sessions that are not being recorded
//--------------------------------------------------------------------------------------------------

/**
 * @brief One mark as a session row carries it to QML and the API.
 */
QVariantMap Sessions::DatabaseWorker::markRow(const SessionMark& mark)
{
  constexpr double kNsPerSecond = 1e9;

  QVariantMap row;
  row["markId"]      = mark.markId;
  row["timestampNs"] = mark.timestampNs;
  row["seconds"]     = static_cast<double>(mark.timestampNs) / kNsPerSecond;
  row["label"]       = mark.label;
  row["note"]        = mark.note;
  row["origin"]      = mark.origin;
  return row;
}

/**
 * @brief The session a mark belongs to, or -1 when no such mark exists.
 */
int Sessions::DatabaseWorker::sessionOfMark(int markId)
{
  if (!archiveHasTable(m_db, QStringLiteral("session_marks")))
    return -1;

  QSqlQuery q(m_db);
  q.prepare(QStringLiteral("SELECT session_id FROM session_marks WHERE mark_id = ?"));
  q.addBindValue(markId);
  return (q.exec() && q.next()) ? q.value(0).toInt() : -1;
}

/**
 * @brief Re-reads one session's marks into its cached row and republishes the list, without
 *        re-running the size queries a full refresh costs.
 */
void Sessions::DatabaseWorker::refreshMarksOf(int sessionId)
{
  QVariantList marks;
  for (const auto& mark : sessionMarks(m_db, sessionId))
    marks.append(markRow(mark));

  for (auto& v : m_sessionList) {
    auto m = v.toMap();
    if (m.value("session_id").toInt() != sessionId)
      continue;

    m["marks"] = marks;
    v          = m;
    break;
  }

  Q_EMIT sessionListRefreshed(m_sessionList);
}

/**
 * @brief Renames a mark and replaces its note. Refused for the session being recorded, like its
 *        note: while a file records, the recorder is its only writer.
 */
void Sessions::DatabaseWorker::updateMark(int markId,
                                          const QString& label,
                                          const QString& note,
                                          quint64 token)
{
  if (!m_db.isOpen()) {
    Q_EMIT mutationFinished(token, false, tr("Database not open"));
    return;
  }

  const int sessionId = sessionOfMark(markId);
  if (sessionId < 0) {
    Q_EMIT mutationFinished(token, false, tr("Mark not found"));
    return;
  }

  if (sessionId == Sessions::Export::currentSessionIdOrNone()) {
    Q_EMIT mutationFinished(token, false, tr("This session is being recorded"));
    return;
  }

  if (markTextProblem(label, note) != MarkProblem::None) {
    Q_EMIT mutationFinished(token, false, tr("The mark name or note is not valid"));
    return;
  }

  QSqlQuery q(m_db);
  q.prepare(QStringLiteral("UPDATE session_marks SET label = ?, note = ? WHERE mark_id = ?"));
  q.addBindValue(label);
  q.addBindValue(note.isEmpty() ? QVariant(QMetaType(QMetaType::QString)) : QVariant(note));
  q.addBindValue(markId);
  if (!q.exec()) {
    Q_EMIT mutationFinished(token, false, q.lastError().text());
    return;
  }

  refreshMarksOf(sessionId);
  Q_EMIT mutationFinished(token, true, QString());
}

/**
 * @brief Deletes one mark. Touches the marks table only: no sample, block or fingerprint.
 */
void Sessions::DatabaseWorker::deleteMark(int markId, quint64 token)
{
  if (!m_db.isOpen()) {
    Q_EMIT mutationFinished(token, false, tr("Database not open"));
    return;
  }

  const int sessionId = sessionOfMark(markId);
  if (sessionId < 0) {
    Q_EMIT mutationFinished(token, false, tr("Mark not found"));
    return;
  }

  if (sessionId == Sessions::Export::currentSessionIdOrNone()) {
    Q_EMIT mutationFinished(token, false, tr("This session is being recorded"));
    return;
  }

  QSqlQuery q(m_db);
  q.prepare(QStringLiteral("DELETE FROM session_marks WHERE mark_id = ?"));
  q.addBindValue(markId);
  if (!q.exec()) {
    Q_EMIT mutationFinished(token, false, q.lastError().text());
    return;
  }

  refreshMarksOf(sessionId);
  Q_EMIT mutationFinished(token, true, QString());
}

/**
 * @brief Writes the marks found in the data, one per edge, in one transaction, each named after
 *        the dataset and the value it took.
 */
bool Sessions::DatabaseWorker::storeDataMarks(int sessionId,
                                              const QString& title,
                                              const std::vector<std::pair<qint64, QString>>& edges)
{
  QSqlQuery insert(m_db);
  if (!insert.prepare(QString::fromLatin1(kMarkInsertSql)) || !m_db.transaction())
    return false;

  bool ok = true;
  for (const auto& edge : edges) {
    const QString label = QStringLiteral("%1 = %2").arg(title, edge.second).left(kMaxMarkLabel);
    ok = ok && insertMarkRow(insert, sessionId, edge.first, label, QString(), MarkOrigin::Data);
  }

  if (ok && m_db.commit())
    return true;

  m_db.rollback();
  return false;
}

/**
 * @brief Generates marks from the data of a completed session (R7): one where dataset
 *        @p uniqueId enters a value, or changes at all. More than kMaxMarksPerRequest edges is
 *        refused with the count, so a noisy flag cannot write a mark per sample. A scan cut
 *        short by a close stores nothing: half a session's marks would read as the whole.
 */
void Sessions::DatabaseWorker::markValueChanges(
  int sessionId, int uniqueId, int mode, double number, const QString& text, quint64 token)
{
  const auto finish = [this, sessionId, token](int count, const QString& error) {
    Q_EMIT marksGenerated(sessionId, count, error);
    Q_EMIT mutationFinished(token, error.isEmpty(), error);
  };

  if (!m_db.isOpen() || !archiveHasTable(m_db, QStringLiteral("session_marks")))
    return finish(0, tr("Database not open"));

  if (sessionId < 0 || sessionId == Sessions::Export::currentSessionIdOrNone())
    return finish(0, tr("This session is being recorded"));

  if (mode < 0 || mode > static_cast<int>(MarkEdgeMode::EntersText))
    return finish(0, tr("Unknown value rule"));

  QSqlQuery q(m_db);
  q.prepare(QStringLiteral("SELECT title FROM columns WHERE session_id = ? AND unique_id = ?"));
  q.addBindValue(sessionId);
  q.addBindValue(uniqueId);
  if (!q.exec() || !q.next())
    return finish(0, tr("This session has no such dataset"));

  const QString title = q.value(0).toString();
  ReadingCursor cursor;
  if (!cursor.open(m_db, sessionId, uniqueId))
    return finish(0, tr("The session data could not be read"));

  MarkEdgeFinder finder(static_cast<MarkEdgeMode>(mode), number, text);
  std::vector<std::pair<qint64, QString>> edges;
  ReadingRow row;
  int found = 0;
  // code-verify off
  // Bounded by the session: the cursor serves each stored sample of one dataset once.
  // code-verify on
  while (cursor.next(row) && !m_cancelRequested.load(std::memory_order_acquire)) {
    if (!finder.feed(row.isNumeric, row.finalNumeric, row.finalString))
      continue;

    ++found;
    if (found <= kMaxMarksPerRequest)
      edges.emplace_back(row.timestampNs,
                         row.isNumeric ? QString::number(row.finalNumeric, 'g', 12)
                                       : row.finalString);
  }

  if (m_cancelRequested.load(std::memory_order_acquire))
    return finish(0, tr("Cancelled"));

  if (cursor.damaged())
    return finish(0, tr("The session data is damaged"));

  if (found > kMaxMarksPerRequest)
    return finish(found,
                  tr("%1 marks would be created; the limit is %2 per request")
                    .arg(found)
                    .arg(kMaxMarksPerRequest));

  const int held = static_cast<int>(sessionMarks(m_db, sessionId).size());
  if (held + found > kMaxMarksPerSession)
    return finish(found, tr("A session holds at most %1 marks").arg(kMaxMarksPerSession));

  if (found > 0 && !storeDataMarks(sessionId, title, edges))
    return finish(0, tr("The marks could not be stored"));

  refreshMarksOf(sessionId);
  finish(found, QString());
}

#endif  // BUILD_COMMERCIAL
