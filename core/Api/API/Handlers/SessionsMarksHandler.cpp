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

#  include <QJsonArray>
#  include <QJsonObject>

#  include "API/CommandRegistry.h"
#  include "API/HandlerContext.h"
#  include "API/Handlers/SessionsHandler.h"
#  include "API/SchemaBuilder.h"
#  include "Core/DataModel/FrameKeys.h"
#  include "Core/SerialStudio.h"
#  include "Sessions/DatabaseManager.h"
#  include "Sessions/Export.h"
#  include "Sessions/SessionMarks.h"
#  include "Sessions/SessionOverviewWorker.h"

//--------------------------------------------------------------------------------------------------
// Session marks (spec 0146)
//--------------------------------------------------------------------------------------------------

/**
 * @brief The mark with @p markId among the open database's sessions, or an empty map; the id of
 *        its session is returned through @p sessionId.
 */
static QVariantMap findMark(const Sessions::DatabaseManager& db, int markId, int& sessionId)
{
  sessionId = -1;
  for (const auto& v : db.sessionList()) {
    const auto session = v.toMap();
    for (const auto& entry : session.value(QStringLiteral("marks")).toList()) {
      auto mark = entry.toMap();
      if (mark.value(QStringLiteral("markId")).toInt() != markId)
        continue;

      sessionId = session.value(QStringLiteral("session_id")).toInt();
      return mark;
    }
  }

  return {};
}

/**
 * @brief What a command is about to do with a stored session.
 */
enum class StoredUse : int {
  ReadOrEdit,
  Delete,
};

/**
 * @brief The refusal shared by the commands that read a stored session or edit its marks, or an
 *        empty success when it may be used: the file must be open, the session known and not
 *        the one being recorded. The file lock refuses deletion only.
 */
static API::CommandResponse refuseStoredSession(const QString& id,
                                                const Sessions::DatabaseManager& db,
                                                int sessionId,
                                                StoredUse use)
{
  using API::CommandResponse;
  if (!db.isOpen())
    return CommandResponse::makeError(
      id,
      API::ErrorCode::ExecutionError,
      QStringLiteral("No database open. Call sessions.openDatabase first."));

  if (sessionId < 0)
    return CommandResponse::makeError(
      id, API::ErrorCode::InvalidParam, QStringLiteral("No such session or mark."));

  if (sessionId == Sessions::Export::currentSessionIdOrNone())
    return CommandResponse::makeError(
      id,
      API::ErrorCode::SessionLive,
      QStringLiteral("This session is being recorded; stop the recording first."));

  if (use == StoredUse::Delete && db.locked())
    return CommandResponse::makeError(
      id,
      API::ErrorCode::ExecutionError,
      QStringLiteral("The session file is locked; unlock it to delete marks."));

  return CommandResponse::makeSuccess(id, QJsonObject());
}

/**
 * @brief Register the mark commands: place one on the recording, list, update, delete, and
 *        generate from data.
 */
void API::Handlers::SessionsHandler::registerMarkCommands()
{
  auto& registry        = API::handlerContext().registry;
  const SchemaProp mark = {
    QStringLiteral("markId"), QStringLiteral("integer"), QStringLiteral("Mark id")};
  const SchemaProp label   = {QStringLiteral("label"),
                              QStringLiteral("string"),
                              QStringLiteral("Mark label, 1 to 128 characters")};
  const SchemaProp note    = {QStringLiteral("note"),
                              QStringLiteral("string"),
                              QStringLiteral("Mark note, at most 4096 characters")};
  const SchemaProp session = {
    QStringLiteral("sessionId"), QStringLiteral("integer"), QStringLiteral("Session id")};

  registry.registerCommand(
    QStringLiteral("sessions.addMark"),
    QStringLiteral("Place a mark at the current time on the session being recorded "
                   "(params: label?, note?; the label defaults to 'Mark N')"),
    API::makeSchema({}, {label, note}),
    &addMark);
  registry.registerCommand(
    QStringLiteral("sessions.listMarks"),
    QStringLiteral("List a stored session's marks in time order (params: sessionId)"),
    API::makeSchema({session}),
    &listMarks);
  registry.registerCommand(
    QStringLiteral("sessions.updateMark"),
    QStringLiteral("Rename a mark or replace its note, on a session that is not being "
                   "recorded (params: markId, label?, note?)"),
    API::makeSchema({mark}, {label, note}),
    &updateMark);
  registry.registerCommand(
    QStringLiteral("sessions.deleteMark"),
    QStringLiteral("Delete one mark of a session that is not being recorded (params: markId)"),
    API::makeSchema({mark}),
    &deleteMark);
  registry.registerCommand(
    QStringLiteral("sessions.markValueChanges"),
    QStringLiteral("Add one mark at each time a dataset of a stored session enters a value, "
                   "or changes at all when no value is given (async; read them back with "
                   "sessions.listMarks; params: sessionId, uniqueId, value?)"),
    API::makeSchema(
      {
        session,
        {QString(Keys::UniqueId),
          QStringLiteral("integer"),
          QStringLiteral("Dataset unique id within the session")}
  },
      {{QStringLiteral("value"),
        QStringLiteral("number|string"),
        QStringLiteral("Value to enter: a number, or text for a text dataset. "
                       "Omit to mark every change.")}}),
    &markValueChanges);
  registry.registerCommand(
    QStringLiteral("sessions.getOverview"),
    QStringLiteral("Reduce one dataset of a stored session to columns of minimum, maximum, mean "
                   "and sample count over a time range (params: sessionId, uniqueId, columns?, "
                   "fromNs?, toNs?)"),
    API::makeSchema(
      {
        session,
        {QString(Keys::UniqueId),
          QStringLiteral("integer"),
          QStringLiteral("Dataset unique id within the session")}
  },
      {{QStringLiteral("columns"),
        QStringLiteral("integer"),
        QStringLiteral("Number of columns, 1 to 4096 (default 1024)")},
       {QStringLiteral("fromNs"),
        QStringLiteral("integer"),
        QStringLiteral("Range start in ns on the session's time base (default: "
                       "the dataset's first sample)")},
       {QStringLiteral("toNs"),
        QStringLiteral("integer"),
        QStringLiteral("Range end in ns; a sample stamped exactly there is included "
                       "(default: just past the dataset's last sample)")}}),
    &getOverview);
}

/**
 * @brief Places a mark on the session being recorded. The recorder stamps it and its worker
 *        writes it; this handler never opens the file.
 */
API::CommandResponse API::Handlers::SessionsHandler::addMark(const QString& id,
                                                             const QJsonObject& params)
{
  const auto name = params.value(QStringLiteral("label")).toString();
  const auto note = params.value(QStringLiteral("note")).toString();
  const auto request =
    API::handlerContext().sessionsExport.addMark(name, note, Sessions::MarkOrigin::Api);

  switch (request.refusal) {
    case Sessions::MarkRefusal::NoSession:
      return CommandResponse::makeError(
        id,
        ErrorCode::ExecutionError,
        QStringLiteral("No session is being recorded. Connect a device with the Historian "
                       "recording, and wait for its first frame."));
    case Sessions::MarkRefusal::BadText:
      return CommandResponse::makeError(
        id, ErrorCode::InvalidParam, Sessions::markProblemText(request.problem));
    case Sessions::MarkRefusal::TooMany:
      return CommandResponse::makeError(
        id,
        ErrorCode::ExecutionError,
        QStringLiteral("This session already holds the maximum of %1 marks.")
          .arg(Sessions::kMaxMarksPerSession));
    case Sessions::MarkRefusal::Busy:
      return CommandResponse::makeError(
        id,
        ErrorCode::ExecutionError,
        QStringLiteral("The recorder is busy; try again in a moment."));
    case Sessions::MarkRefusal::None:
      break;
  }

  QJsonObject result;
  result[QStringLiteral("label")]     = request.label;
  result[QStringLiteral("sessionId")] = API::handlerContext().sessionsExport.currentSessionId();
  result[QStringLiteral("placed")]    = true;
  return CommandResponse::makeSuccess(id, result);
}

/**
 * @brief Lists a stored session's marks from the open database's session list.
 */
API::CommandResponse API::Handlers::SessionsHandler::listMarks(const QString& id,
                                                               const QJsonObject& params)
{
  if (!params.contains(QStringLiteral("sessionId")))
    return CommandResponse::makeMissingParam(id, "sessionId");

  const int sessionId = params.value(QStringLiteral("sessionId")).toInt();
  auto& db            = API::handlerContext().databaseManager;
  if (!db.isOpen())
    return CommandResponse::makeError(
      id,
      ErrorCode::ExecutionError,
      QStringLiteral("No database open. Call sessions.openDatabase first."));

  const auto meta = db.sessionMetadata(sessionId);
  if (meta.isEmpty())
    return CommandResponse::makeError(
      id, ErrorCode::InvalidParam, QStringLiteral("Session not found: %1").arg(sessionId));

  const auto marks = meta.value(QStringLiteral("marks")).toList();
  QJsonObject result;
  result[QStringLiteral("sessionId")] = sessionId;
  result[QStringLiteral("marks")]     = QJsonArray::fromVariantList(marks);
  result[QStringLiteral("count")]     = static_cast<int>(marks.size());
  return CommandResponse::makeSuccess(id, result);
}

/**
 * @brief Renames a mark or replaces its note; a field left out keeps its stored value.
 */
API::CommandResponse API::Handlers::SessionsHandler::updateMark(const QString& id,
                                                                const QJsonObject& params)
{
  if (!params.contains(QStringLiteral("markId")))
    return CommandResponse::makeMissingParam(id, "markId");

  auto& db         = API::handlerContext().databaseManager;
  const int markId = params.value(QStringLiteral("markId")).toInt();
  int sessionId    = -1;
  const auto mark  = findMark(db, markId, sessionId);
  auto refused     = refuseStoredSession(id, db, sessionId, StoredUse::ReadOrEdit);
  if (!refused.success)
    return refused;

  const auto name    = params.contains(QStringLiteral("label"))
                       ? params.value(QStringLiteral("label")).toString()
                       : mark.value(QStringLiteral("label")).toString();
  const auto note    = params.contains(QStringLiteral("note"))
                       ? params.value(QStringLiteral("note")).toString()
                       : mark.value(QStringLiteral("note")).toString();
  const auto problem = Sessions::markTextProblem(name, note);
  if (problem != Sessions::MarkProblem::None)
    return CommandResponse::makeError(
      id, ErrorCode::InvalidParam, Sessions::markProblemText(problem));

  if (!db.updateMark(markId, name, note))
    return CommandResponse::makeError(
      id, ErrorCode::ExecutionError, QStringLiteral("The mark could not be updated."));

  QJsonObject result;
  result[QStringLiteral("markId")]  = markId;
  result[QStringLiteral("label")]   = name;
  result[QStringLiteral("updated")] = true;
  return CommandResponse::makeSuccess(id, result);
}

/**
 * @brief Deletes one mark of a session that is not being recorded.
 */
API::CommandResponse API::Handlers::SessionsHandler::deleteMark(const QString& id,
                                                                const QJsonObject& params)
{
  if (!params.contains(QStringLiteral("markId")))
    return CommandResponse::makeMissingParam(id, "markId");

  auto& db         = API::handlerContext().databaseManager;
  const int markId = params.value(QStringLiteral("markId")).toInt();
  int sessionId    = -1;
  (void)findMark(db, markId, sessionId);
  auto refused = refuseStoredSession(id, db, sessionId, StoredUse::Delete);
  if (!refused.success)
    return refused;

  if (!db.deleteMark(markId))
    return CommandResponse::makeError(
      id, ErrorCode::ExecutionError, QStringLiteral("The mark could not be deleted."));

  QJsonObject result;
  result[QStringLiteral("markId")]   = markId;
  result[QStringLiteral("deleting")] = true;
  return CommandResponse::makeSuccess(id, result);
}

/**
 * @brief Starts the scan that adds one mark where a dataset enters a value. The value is a
 *        number when it parses as one, text otherwise, and absent for "any change".
 */
API::CommandResponse API::Handlers::SessionsHandler::markValueChanges(const QString& id,
                                                                      const QJsonObject& params)
{
  if (!params.contains(QStringLiteral("sessionId")))
    return CommandResponse::makeMissingParam(id, "sessionId");

  if (!params.contains(Keys::UniqueId))
    return CommandResponse::makeMissingParam(id, Keys::UniqueId.latin1());

  const auto value = params.value(QStringLiteral("value"));
  if (!params.value(QStringLiteral("sessionId")).isDouble()
      || !params.value(Keys::UniqueId).isDouble()
      || !(value.isUndefined() || value.isDouble() || value.isString()))
    return CommandResponse::makeError(
      id,
      ErrorCode::InvalidParam,
      QStringLiteral("sessionId and uniqueId must be numbers; value a number or text."));

  auto& db            = API::handlerContext().databaseManager;
  const int sessionId = params.value(QStringLiteral("sessionId")).toInt();
  const int uniqueId  = params.value(Keys::UniqueId).toInt();
  const bool known    = !db.sessionMetadata(sessionId).isEmpty();
  auto refused        = refuseStoredSession(id, db, known ? sessionId : -1, StoredUse::ReadOrEdit);
  if (!refused.success)
    return refused;

  bool numeric        = false;
  const double number = SerialStudio::toDouble(value, &numeric);
  const auto text     = value.isString() ? value.toString() : QString::number(number, 'g', 17);
  auto mode           = Sessions::MarkEdgeMode::AnyChange;
  if (params.contains(QStringLiteral("value")))
    mode = numeric ? Sessions::MarkEdgeMode::EntersNumber : Sessions::MarkEdgeMode::EntersText;

  if (!db.markValueChanges(sessionId, uniqueId, static_cast<int>(mode), number, text))
    return CommandResponse::makeError(
      id, ErrorCode::ExecutionError, QStringLiteral("The scan could not be started."));

  QJsonObject result;
  result[QStringLiteral("sessionId")] = sessionId;
  result[Keys::UniqueId]              = uniqueId;
  result[QStringLiteral("scanning")]  = true;
  return CommandResponse::makeSuccess(id, result);
}

//--------------------------------------------------------------------------------------------------
// Session overview (spec 0147)
//--------------------------------------------------------------------------------------------------

/**
 * @brief Why an overview could not be read, in words an API caller can act on.
 */
static QString overviewRefusal(Sessions::OverviewStatus status)
{
  switch (status) {
    case Sessions::OverviewStatus::LegacyFormat:
      return QStringLiteral("This session was recorded in an older format that stores no block "
                            "summaries. Open it with sessions.replay instead.");
    case Sessions::OverviewStatus::NoData:
      return QStringLiteral("The session holds no numeric samples for this dataset.");
    case Sessions::OverviewStatus::Damaged:
      return QStringLiteral("The session's blocks could not be read, or the range holds more "
                            "samples than one request decodes. Ask for fewer columns or a "
                            "wider range.");
    case Sessions::OverviewStatus::BadRequest:
      return QStringLiteral("The time range is empty.");
    case Sessions::OverviewStatus::NotOpen:
    case Sessions::OverviewStatus::Ok:
      break;
  }

  return QStringLiteral("The session file could not be opened.");
}

/**
 * @brief One column as JSON. A column nothing was drawn in has null minimum, maximum and mean;
 *        one a longer block only passes through has a range and a zero count.
 */
static QJsonObject overviewColumnJson(const Sessions::OverviewColumn& column)
{
  QJsonObject json;
  json[QStringLiteral("tNs")]   = column.tNs;
  json[QStringLiteral("count")] = column.count;
  json[QStringLiteral("min")]   = column.empty() ? QJsonValue() : QJsonValue(column.min);
  json[QStringLiteral("max")]   = column.empty() ? QJsonValue() : QJsonValue(column.max);
  json[QStringLiteral("mean")] =
    column.count > 0 ? QJsonValue(column.sum / static_cast<double>(column.count)) : QJsonValue();
  return json;
}

/**
 * @brief Returns what the session explorer draws for one dataset. The file is read on this
 *        thread over a read-only connection: one dataset, at most 4096 columns per call.
 */
API::CommandResponse API::Handlers::SessionsHandler::getOverview(const QString& id,
                                                                 const QJsonObject& params)
{
  if (!params.contains(QStringLiteral("sessionId")))
    return CommandResponse::makeMissingParam(id, "sessionId");

  if (!params.contains(Keys::UniqueId))
    return CommandResponse::makeMissingParam(id, Keys::UniqueId.latin1());

  auto& db            = API::handlerContext().databaseManager;
  const int sessionId = params.value(QStringLiteral("sessionId")).toInt();
  const int uniqueId  = params.value(Keys::UniqueId).toInt();
  const int columns   = params.value(QStringLiteral("columns")).toInt(1024);
  const bool known    = db.isOpen() && !db.sessionMetadata(sessionId).isEmpty();
  auto refused        = refuseStoredSession(id, db, known ? sessionId : -1, StoredUse::ReadOrEdit);
  if (!refused.success)
    return refused;

  if (columns < 1 || columns > Sessions::kMaxOverviewColumns)
    return CommandResponse::makeError(
      id,
      ErrorCode::InvalidParam,
      QStringLiteral("columns must be between 1 and %1.").arg(Sessions::kMaxOverviewColumns));

  const qint64 fromNs = params.value(QStringLiteral("fromNs")).toInteger(-1);
  const qint64 toNs   = params.value(QStringLiteral("toNs")).toInteger(-1);
  const auto reply =
    Sessions::readOverview(db.filePath(), sessionId, uniqueId, fromNs, toNs, columns);
  if (reply.status != Sessions::OverviewStatus::Ok)
    return CommandResponse::makeError(id, ErrorCode::ExecutionError, overviewRefusal(reply.status));

  QJsonArray list;
  for (const auto& column : reply.columns)
    list.append(overviewColumnJson(column));

  QJsonObject result;
  result[QStringLiteral("sessionId")] = sessionId;
  result[Keys::UniqueId]              = uniqueId;
  result[QStringLiteral("fromNs")]    = reply.fromNs;
  result[QStringLiteral("toNs")]      = reply.toNs;
  result[QStringLiteral("samples")]   = reply.samples;
  result[QStringLiteral("columns")]   = list;
  return CommandResponse::makeSuccess(id, result);
}

#endif  // BUILD_COMMERCIAL
