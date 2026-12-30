/*
 * Serial Studio
 * https://serial-studio.com/
 *
 * Copyright (C) 2020-2025 Alex Spataru
 *
 * This file is licensed under the Serial Studio Commercial License.
 *
 * For commercial terms, see LICENSES/LicenseRef-SerialStudio-Commercial.txt.
 *
 * SPDX-License-Identifier: LicenseRef-SerialStudio-Commercial
 */

#ifdef BUILD_COMMERCIAL

#  include "API/Handlers/SessionsHandler.h"

#  include <QCoreApplication>
#  include <QDir>
#  include <QFile>
#  include <QJsonArray>
#  include <QJsonObject>
#  include <QTemporaryFile>

#  include "API/CommandRegistry.h"
#  include "API/HandlerContext.h"
#  include "API/SchemaBuilder.h"
#  include "DataModel/ProjectModel.h"
#  include "Sessions/DatabaseManager.h"
#  include "Sessions/Export.h"

//--------------------------------------------------------------------------------------------------
// Constants
//--------------------------------------------------------------------------------------------------

// Newest projectJson scratch file, removed when the next call replaces it (GUI thread only)
static QString s_regressScratchPath;

//--------------------------------------------------------------------------------------------------
// Command registration
//--------------------------------------------------------------------------------------------------

/**
 * @brief Register all session-recording commands.
 */
void API::Handlers::SessionsHandler::registerCommands()
{
  registerLifecycleCommands();
  registerBrowsingCommands();
  registerRegressionCommands();
  registerTagCommands();
  registerMarkCommands();
}

/**
 * @brief Register the recorder lifecycle commands (status, enable, close, dbPath).
 */
void API::Handlers::SessionsHandler::registerLifecycleCommands()
{
  static auto& registry = CommandRegistry::instance();

  registry.registerCommand(
    QStringLiteral("sessions.getStatus"),
    QStringLiteral("Return the session-recording flags (exportEnabled, isOpen)"),
    API::emptySchema(),
    &getStatus);

  registry.registerCommand(QStringLiteral("sessions.setExportEnabled"),
                           QStringLiteral("Turn session recording on/off (params: enabled)"),
                           API::makeSchema({
                             {QStringLiteral("enabled"),
                              QStringLiteral("boolean"),
                              QStringLiteral("Turn session recording on (true) or off (false)")}
  }),
                           &setExportEnabled);

  registry.registerCommand(
    QStringLiteral("sessions.close"),
    QStringLiteral("Finalize and close the current session (no-op if none open)"),
    API::emptySchema(),
    &close);

  registry.registerCommand(
    QStringLiteral("sessions.getDbPath"),
    QStringLiteral("Return the canonical .db path for a given project title"),
    API::makeSchema({
      {QStringLiteral("projectTitle"),
       QStringLiteral("string"),
       QStringLiteral("Project title used for the session .db path")}
  }),
    &getCanonicalDbPath);
}

/**
 * @brief Register database browsing/management commands (open, list, get, delete...).
 */
void API::Handlers::SessionsHandler::registerBrowsingCommands()
{
  static auto& registry = CommandRegistry::instance();

  registry.registerCommand(
    QStringLiteral("sessions.openDatabase"),
    QStringLiteral("Open a historian database file for browsing (params: filePath)"),
    API::makeSchema({
      {QStringLiteral("filePath"),
       QStringLiteral("string"),
       QStringLiteral("Absolute path to the .db file to open")}
  }),
    &openDatabase);

  registry.registerCommand(
    QStringLiteral("sessions.list"),
    QStringLiteral("List all sessions stored in the currently open database"),
    API::emptySchema(),
    &list);

  {
    const auto schema = API::makeSchema({
      {QStringLiteral("sessionId"),
       QStringLiteral("integer"),
       QStringLiteral("Session id (from sessions.list)")}
    });

    registry.registerCommand(
      QStringLiteral("sessions.get"),
      QStringLiteral("Return metadata + tags for one stored session (params: sessionId)"),
      schema,
      &get);
    registry.registerCommand(QStringLiteral("sessions.delete"),
                             QStringLiteral("Delete a stored session by id (params: sessionId)"),
                             schema,
                             &deleteSession);
    registry.registerCommand(
      QStringLiteral("sessions.replay"),
      QStringLiteral("Start the player on a stored session (params: sessionId)"),
      schema,
      &replay);
    registry.registerCommand(
      QStringLiteral("sessions.exportToCsv"),
      QStringLiteral("Export a stored session to CSV (async; params: sessionId)"),
      schema,
      &exportToCsv);
    registry.registerCommand(
      QStringLiteral("sessions.verify"),
      QStringLiteral("Verify a stored session's reproducibility in a child process (async; "
                     "poll sessions.getVerification; params: sessionId)"),
      schema,
      &verify);
    registry.registerCommand(
      QStringLiteral("sessions.getVerification"),
      QStringLiteral("Return the latest stored verification verdict for a session "
                     "(params: sessionId)"),
      schema,
      &getVerification);
  }

  registry.registerCommand(
    QStringLiteral("sessions.setNotes"),
    QStringLiteral("Set free-form notes on a stored session (params: sessionId, notes)"),
    API::makeSchema({
      {QStringLiteral("sessionId"),QStringLiteral("integer"),QStringLiteral("Session id")                           },
      {    QStringLiteral("notes"),
       QStringLiteral("string"),
       QStringLiteral("Free-form notes for the session")}
  }),
    &setNotes);
}

/**
 * @brief Register the spec-0047 regression commands (regress, getRegression).
 */
void API::Handlers::SessionsHandler::registerRegressionCommands()
{
  static auto& registry = CommandRegistry::instance();

  registry.registerCommand(
    QStringLiteral("sessions.regress"),
    QStringLiteral("Compare a stored session (or every session with a tag) against a "
                   "candidate project in a child process (async; poll "
                   "sessions.getRegression; params: sessionId | tag, projectPath?, "
                   "projectJson?)"),
    API::makeSchema(
      {
  },
      {{QStringLiteral("sessionId"),
        QStringLiteral("integer"),
        QStringLiteral("Session id (exclusive with 'tag')")},
       {QStringLiteral("tag"),
        QStringLiteral("string"),
        QStringLiteral("Regress every completed session carrying this tag (golden sweep)")},
       {QStringLiteral("projectPath"),
        QStringLiteral("string"),
        QStringLiteral("Candidate project file path (default: current editor project)")},
       {QStringLiteral("projectJson"),
        QStringLiteral("string"),
        QStringLiteral("Candidate project JSON content (alternative to projectPath)")}}),
    &regress);
  registry.registerCommand(
    QStringLiteral("sessions.getRegression"),
    QStringLiteral("Return the running flag, last regression drift report, and sweep "
                   "status (no params)"),
    QJsonObject{
      {QStringLiteral("type"), QStringLiteral("object")}
  },
    &getRegression);
}

/**
 * @brief Register tag-related commands (list/add/delete/rename/assign/remove).
 */
void API::Handlers::SessionsHandler::registerTagCommands()
{
  static auto& registry = CommandRegistry::instance();

  registry.registerCommand(QStringLiteral("sessions.listTags"),
                           QStringLiteral("List all tags defined in the open database"),
                           API::emptySchema(),
                           &listTags);

  registry.registerCommand(
    QStringLiteral("sessions.addTag"),
    QStringLiteral("Create a new tag (params: label)"),
    API::makeSchema({
      {QStringLiteral("label"), QStringLiteral("string"), QStringLiteral("Tag label")}
  }),
    &addTag);

  registry.registerCommand(
    QStringLiteral("sessions.deleteTag"),
    QStringLiteral("Delete a tag by id (params: tagId)"),
    API::makeSchema({
      {QStringLiteral("tagId"), QStringLiteral("integer"), QStringLiteral("Tag id")}
  }),
    &deleteTag);

  registry.registerCommand(
    QStringLiteral("sessions.renameTag"),
    QStringLiteral("Rename a tag (params: tagId, newLabel)"),
    API::makeSchema({
      {   QStringLiteral("tagId"), QStringLiteral("integer"),    QStringLiteral("Tag id")},
      {QStringLiteral("newLabel"),  QStringLiteral("string"), QStringLiteral("New label")}
  }),
    &renameTag);

  {
    const auto schema = API::makeSchema({
      {QStringLiteral("sessionId"), QStringLiteral("integer"), QStringLiteral("Session id")},
      {    QStringLiteral("tagId"), QStringLiteral("integer"),     QStringLiteral("Tag id")}
    });
    registry.registerCommand(QStringLiteral("sessions.assignTag"),
                             QStringLiteral("Assign a tag to a session (params: sessionId, tagId)"),
                             schema,
                             &assignTag);
    registry.registerCommand(
      QStringLiteral("sessions.removeTag"),
      QStringLiteral("Remove a tag from a session (params: sessionId, tagId)"),
      schema,
      &removeTag);
  }
}

//--------------------------------------------------------------------------------------------------
// Command implementations
//--------------------------------------------------------------------------------------------------

/**
 * @brief Reports current session recording state.
 */
API::CommandResponse API::Handlers::SessionsHandler::getStatus(const QString& id,
                                                               const QJsonObject& params)
{
  Q_UNUSED(params)

  auto& exp = API::handlerContext().sessionsExport;

  QJsonObject result;
  result[QStringLiteral("exportEnabled")]    = exp.exportEnabled();
  result[QStringLiteral("isOpen")]           = exp.isOpen();
  result[QStringLiteral("writeFailed")]      = exp.writeFailed();
  result[QStringLiteral("rawOverruns")]      = static_cast<qint64>(exp.rawOverruns());
  result[QStringLiteral("droppedBlocks")]    = static_cast<qint64>(exp.droppedBlocks());
  result[QStringLiteral("queueOverruns")]    = static_cast<qint64>(exp.queueOverruns());
  result[QStringLiteral("currentSessionId")] = exp.currentSessionId();
  return CommandResponse::makeSuccess(id, result);
}

/**
 * @brief Turns session recording on or off.
 */
API::CommandResponse API::Handlers::SessionsHandler::setExportEnabled(const QString& id,
                                                                      const QJsonObject& params)
{
  if (!params.contains(QStringLiteral("enabled")))
    return CommandResponse::makeMissingParam(id, "enabled");

  const bool enabled = params.value(QStringLiteral("enabled")).toBool();
  auto& exp          = API::handlerContext().sessionsExport;
  exp.setExportEnabled(enabled);

  QJsonObject result;
  result[QStringLiteral("enabled")] = enabled;
  result[QStringLiteral("updated")] = true;
  return CommandResponse::makeSuccess(id, result);
}

/**
 * @brief Closes the current session file if one is open.
 */
API::CommandResponse API::Handlers::SessionsHandler::close(const QString& id,
                                                           const QJsonObject& params)
{
  Q_UNUSED(params)

  auto& exp = API::handlerContext().sessionsExport;
  exp.closeFile();

  QJsonObject result;
  result[QStringLiteral("closed")] = true;
  result[QStringLiteral("isOpen")] = exp.isOpen();
  return CommandResponse::makeSuccess(id, result);
}

/**
 * @brief Returns the canonical .db path used by the session recorder for a given project title.
 * Useful for tests that need to verify the recorder wrote to the expected location.
 */
API::CommandResponse API::Handlers::SessionsHandler::getCanonicalDbPath(const QString& id,
                                                                        const QJsonObject& params)
{
  if (!params.contains(QStringLiteral("projectTitle")))
    return CommandResponse::makeMissingParam(id, "projectTitle");

  const auto title = params.value(QStringLiteral("projectTitle")).toString();
  const auto path  = Sessions::DatabaseManager::canonicalDbPath(title);

  QJsonObject result;
  result[QStringLiteral("projectTitle")] = title;
  result[QStringLiteral("path")]         = path;
  return CommandResponse::makeSuccess(id, result);
}

//--------------------------------------------------------------------------------------------------
// Database browsing / management
//--------------------------------------------------------------------------------------------------

/**
 * @brief Open a historian database file by path.
 */
API::CommandResponse API::Handlers::SessionsHandler::openDatabase(const QString& id,
                                                                  const QJsonObject& params)
{
  if (!params.contains(QStringLiteral("filePath")))
    return CommandResponse::makeMissingParam(id, "filePath");

  const auto filePath = params.value(QStringLiteral("filePath")).toString();
  auto& db            = API::handlerContext().databaseManager;
  db.openDatabase(filePath);

  QJsonObject result;
  result[QStringLiteral("filePath")] = filePath;
  result[QStringLiteral("opening")]  = true;
  return CommandResponse::makeSuccess(id, result);
}

/**
 * @brief Return all sessions in the open database.
 */
API::CommandResponse API::Handlers::SessionsHandler::list(const QString& id,
                                                          const QJsonObject& params)
{
  Q_UNUSED(params)

  auto& db = API::handlerContext().databaseManager;
  if (!db.isOpen())
    return CommandResponse::makeError(
      id,
      ErrorCode::ExecutionError,
      QStringLiteral("No database open. Call sessions.openDatabase first."));

  QJsonObject result;
  result[QStringLiteral("isOpen")]   = db.isOpen();
  result[QStringLiteral("filePath")] = db.filePath();
  result[QStringLiteral("count")]    = db.sessionCount();
  result[QStringLiteral("sessions")] = QJsonArray::fromVariantList(db.sessionList());
  return CommandResponse::makeSuccess(id, result);
}

/**
 * @brief Return one session's metadata + tags.
 */
API::CommandResponse API::Handlers::SessionsHandler::get(const QString& id,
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

  QJsonObject result;
  result[QStringLiteral("sessionId")] = sessionId;
  const auto losses                   = meta.value(QStringLiteral("losses")).toList();
  qint64 lossRecords                  = 0;
  for (const auto& loss : losses)
    lossRecords += loss.toMap().value(QStringLiteral("records")).toLongLong();

  result[QStringLiteral("metadata")]    = QJsonObject::fromVariantMap(meta);
  result[QStringLiteral("tags")]        = QJsonArray::fromVariantList(db.tagsForSession(sessionId));
  result[QStringLiteral("losses")]      = QJsonArray::fromVariantList(losses);
  result[QStringLiteral("lossRecords")] = lossRecords;
  return CommandResponse::makeSuccess(id, result);
}

/**
 * @brief Delete a stored session by id. The command tier is the confirmation: a message box here
 *        would park the API client behind a modal, and answers Ok (not Yes) offscreen.
 */
API::CommandResponse API::Handlers::SessionsHandler::deleteSession(const QString& id,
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

  if (sessionId >= 0 && sessionId == Sessions::Export::currentSessionIdOrNone())
    return CommandResponse::makeError(
      id,
      ErrorCode::SessionLive,
      QStringLiteral("This session is being recorded; stop the recording first."));

  if (db.sessionMetadata(sessionId).isEmpty())
    return CommandResponse::makeError(
      id, ErrorCode::InvalidParam, QStringLiteral("Session not found: %1").arg(sessionId));

  if (db.locked())
    return CommandResponse::makeError(
      id,
      ErrorCode::ExecutionError,
      QStringLiteral("The session file is locked; unlock it to delete sessions."));

  db.deleteSession(sessionId);

  QJsonObject result;
  result[QStringLiteral("sessionId")] = sessionId;
  result[QStringLiteral("deleting")]  = true;
  return CommandResponse::makeSuccess(id, result);
}

/**
 * @brief Set the free-form notes on a stored session.
 */
API::CommandResponse API::Handlers::SessionsHandler::setNotes(const QString& id,
                                                              const QJsonObject& params)
{
  if (!params.contains(QStringLiteral("sessionId")))
    return CommandResponse::makeMissingParam(id, "sessionId");

  if (!params.contains(QStringLiteral("notes")))
    return CommandResponse::makeMissingParam(id, "notes");

  const int sessionId = params.value(QStringLiteral("sessionId")).toInt();
  const auto notes    = params.value(QStringLiteral("notes")).toString();
  auto& db            = API::handlerContext().databaseManager;
  db.setSelectedSessionId(sessionId);
  db.setSelectedSessionNotes(notes);

  QJsonObject result;
  result[QStringLiteral("sessionId")] = sessionId;
  result[QStringLiteral("updated")]   = true;
  return CommandResponse::makeSuccess(id, result);
}

/**
 * @brief Replay a stored session through the player.
 */
API::CommandResponse API::Handlers::SessionsHandler::replay(const QString& id,
                                                            const QJsonObject& params)
{
  if (!params.contains(QStringLiteral("sessionId")))
    return CommandResponse::makeMissingParam(id, "sessionId");

  const int sessionId = params.value(QStringLiteral("sessionId")).toInt();
  auto& db            = API::handlerContext().databaseManager;
  db.setSelectedSessionId(sessionId);

  if (!db.replaySelectedSession()) {
    return CommandResponse::makeError(
      id,
      ErrorCode::ExecutionError,
      QStringLiteral(
        "No database open, or no session selected. Call sessions.openDatabase first."));
  }

  QJsonObject result;
  result[QStringLiteral("sessionId")] = sessionId;
  result[QStringLiteral("replaying")] = true;
  return CommandResponse::makeSuccess(id, result);
}

/**
 * @brief Export a session to CSV (async; check sessions.getStatus / busy).
 */
API::CommandResponse API::Handlers::SessionsHandler::exportToCsv(const QString& id,
                                                                 const QJsonObject& params)
{
  if (!params.contains(QStringLiteral("sessionId")))
    return CommandResponse::makeMissingParam(id, "sessionId");

  const int sessionId = params.value(QStringLiteral("sessionId")).toInt();
  auto& db            = API::handlerContext().databaseManager;
  db.exportSessionToCsv(sessionId);

  QJsonObject result;
  result[QStringLiteral("sessionId")] = sessionId;
  result[QStringLiteral("exporting")] = true;
  return CommandResponse::makeSuccess(id, result);
}

/**
 * @brief Start a reproducibility verification (async; poll sessions.getVerification).
 */
API::CommandResponse API::Handlers::SessionsHandler::verify(const QString& id,
                                                            const QJsonObject& params)
{
  if (!params.contains(QStringLiteral("sessionId")))
    return CommandResponse::makeMissingParam(id, "sessionId");

  auto& db = API::handlerContext().databaseManager;
  if (!db.isOpen())
    return CommandResponse::makeError(
      id,
      ErrorCode::ExecutionError,
      QStringLiteral("No database open. Call sessions.openDatabase first."));

  if (db.verificationBusy())
    return CommandResponse::makeError(
      id, ErrorCode::ExecutionError, QStringLiteral("A verification is already running."));

  const auto idValue = params.value(QStringLiteral("sessionId"));
  if (!idValue.isDouble() || idValue.toInt() < 1)
    return CommandResponse::makeError(
      id, ErrorCode::InvalidParam, QStringLiteral("sessionId must be a positive integer"));

  const int sessionId = idValue.toInt();
  db.verifySession(sessionId);

  QJsonObject result;
  result[QStringLiteral("sessionId")] = sessionId;
  result[QStringLiteral("verifying")] = true;
  return CommandResponse::makeSuccess(id, result);
}

/**
 * @brief Return the latest stored verification verdict for a session.
 */
API::CommandResponse API::Handlers::SessionsHandler::getVerification(const QString& id,
                                                                     const QJsonObject& params)
{
  if (!params.contains(QStringLiteral("sessionId")))
    return CommandResponse::makeMissingParam(id, "sessionId");

  auto& db = API::handlerContext().databaseManager;
  if (!db.isOpen())
    return CommandResponse::makeError(
      id,
      ErrorCode::ExecutionError,
      QStringLiteral("No database open. Call sessions.openDatabase first."));

  const auto idValue = params.value(QStringLiteral("sessionId"));
  if (!idValue.isDouble() || idValue.toInt() < 1)
    return CommandResponse::makeError(
      id, ErrorCode::InvalidParam, QStringLiteral("sessionId must be a positive integer"));

  const int sessionId = idValue.toInt();

  QJsonObject result;
  result[QStringLiteral("sessionId")] = sessionId;
  result[QStringLiteral("verifying")] = db.verificationBusy();
  result[QStringLiteral("verification")] =
    QJsonObject::fromVariantMap(db.latestVerification(sessionId));
  return CommandResponse::makeSuccess(id, result);
}

/**
 * @brief Start a spec-0047 regression pass (async; poll sessions.getRegression). One session
 *        via sessionId, or a golden-tag sweep via tag. The candidate is projectPath (held to the
 *        same allowlist as every other file command), projectJson (written to an exclusively
 *        created scratch file, the previous one removed), or the current editor project.
 */
API::CommandResponse API::Handlers::SessionsHandler::regress(const QString& id,
                                                             const QJsonObject& params)
{
  auto& db = API::handlerContext().databaseManager;
  if (!db.isOpen())
    return CommandResponse::makeError(
      id,
      ErrorCode::ExecutionError,
      QStringLiteral("No database open. Call sessions.openDatabase first."));

  if (db.verificationBusy() || db.regressionSweepStatus().value(QStringLiteral("active")).toBool())
    return CommandResponse::makeError(id,
                                      ErrorCode::ExecutionError,
                                      QStringLiteral("A verification or regression is already "
                                                     "running."));

  const bool hasSession = params.contains(QStringLiteral("sessionId"));
  const bool hasTag     = params.contains(QStringLiteral("tag"));
  if (hasSession == hasTag)
    return CommandResponse::makeError(
      id, ErrorCode::InvalidParam, QStringLiteral("Pass exactly one of 'sessionId' or 'tag'."));

  const QString tag  = params.value(QStringLiteral("tag")).toString();
  const auto idValue = params.value(QStringLiteral("sessionId"));
  if (hasTag && tag.trimmed().isEmpty())
    return CommandResponse::makeError(
      id, ErrorCode::InvalidParam, QStringLiteral("tag must be a non-empty string"));

  if (hasSession && (!idValue.isDouble() || idValue.toInt() < 1))
    return CommandResponse::makeError(
      id, ErrorCode::InvalidParam, QStringLiteral("sessionId must be a positive integer"));

  QString candidate = params.value(QStringLiteral("projectPath")).toString();
  if (!candidate.isEmpty() && params.contains(QStringLiteral("projectJson")))
    return CommandResponse::makeError(
      id,
      ErrorCode::InvalidParam,
      QStringLiteral("Pass at most one of 'projectPath' or 'projectJson'."));

  if (candidate.isEmpty() && params.contains(QStringLiteral("projectJson"))) {
    const QByteArray json = params.value(QStringLiteral("projectJson")).toString().toUtf8();
    if (!s_regressScratchPath.isEmpty())
      QFile::remove(s_regressScratchPath);

    QTemporaryFile file(QDir::temp().filePath(QStringLiteral("ss-regress-api-XXXXXX.json")));
    file.setAutoRemove(false);
    if (!file.open() || file.write(json) != json.size())
      return CommandResponse::makeError(
        id, ErrorCode::ExecutionError, QStringLiteral("Cannot write candidate scratch file."));

    file.close();
    candidate            = file.fileName();
    s_regressScratchPath = candidate;
  }

  QJsonObject result;
  if (hasTag) {
    if (!db.regressSessionsByTag(tag, candidate))
      return CommandResponse::makeError(
        id,
        ErrorCode::ExecutionError,
        QStringLiteral("Sweep did not start; sessions.getRegression carries the failure "
                       "report."));

    result[QStringLiteral("tag")]      = tag;
    result[QStringLiteral("sweeping")] = true;
    return CommandResponse::makeSuccess(id, result);
  }

  if (!db.regressSession(idValue.toInt(), candidate))
    return CommandResponse::makeError(
      id,
      ErrorCode::ExecutionError,
      QStringLiteral("Regression did not start; sessions.getRegression carries the failure "
                     "report."));

  result[QStringLiteral("sessionId")]  = idValue.toInt();
  result[QStringLiteral("regressing")] = true;
  return CommandResponse::makeSuccess(id, result);
}

/**
 * @brief Return the regression state: running flag, last drift report, and sweep status.
 */
API::CommandResponse API::Handlers::SessionsHandler::getRegression(const QString& id,
                                                                   const QJsonObject& params)
{
  Q_UNUSED(params)

  auto& db         = API::handlerContext().databaseManager;
  const auto sweep = db.regressionSweepStatus();

  QJsonObject result;
  result[QStringLiteral("running")] =
    db.regressionBusy() || sweep.value(QStringLiteral("active")).toBool();
  result[QStringLiteral("report")] = QJsonObject::fromVariantMap(db.lastRegressionReport());
  result[QStringLiteral("sweep")]  = QJsonObject::fromVariantMap(sweep);
  return CommandResponse::makeSuccess(id, result);
}

//--------------------------------------------------------------------------------------------------
// Tags
//--------------------------------------------------------------------------------------------------

/**
 * @brief List all tags defined in the open database.
 */
API::CommandResponse API::Handlers::SessionsHandler::listTags(const QString& id,
                                                              const QJsonObject& params)
{
  Q_UNUSED(params)

  auto& db = API::handlerContext().databaseManager;
  if (!db.isOpen())
    return CommandResponse::makeError(
      id,
      ErrorCode::ExecutionError,
      QStringLiteral("No database open. Call sessions.openDatabase first."));

  QJsonObject result;
  result[QStringLiteral("tags")] = QJsonArray::fromVariantList(db.tagList());
  return CommandResponse::makeSuccess(id, result);
}

/**
 * @brief Queues a tag insert on the database worker. Refuses the two requests the manager would
 *        drop without a word (blank label, no database), so `added` never reports one of those.
 */
API::CommandResponse API::Handlers::SessionsHandler::addTag(const QString& id,
                                                            const QJsonObject& params)
{
  if (!params.contains(QStringLiteral("label")))
    return CommandResponse::makeMissingParam(id, "label");

  const auto label = params.value(QStringLiteral("label")).toString();
  if (label.trimmed().isEmpty())
    return CommandResponse::makeError(
      id, ErrorCode::InvalidParam, QStringLiteral("The tag label must not be empty."));

  auto& db = API::handlerContext().databaseManager;
  if (!db.isOpen())
    return CommandResponse::makeError(
      id,
      ErrorCode::ExecutionError,
      QStringLiteral("No database open. Call sessions.openDatabase first."));

  db.addTag(label);

  QJsonObject result;
  result[QStringLiteral("label")] = label;
  result[QStringLiteral("added")] = true;
  return CommandResponse::makeSuccess(id, result);
}

/**
 * @brief Delete a tag by id.
 */
API::CommandResponse API::Handlers::SessionsHandler::deleteTag(const QString& id,
                                                               const QJsonObject& params)
{
  if (!params.contains(QStringLiteral("tagId")))
    return CommandResponse::makeMissingParam(id, "tagId");

  const int tagId = params.value(QStringLiteral("tagId")).toInt();
  auto& db        = API::handlerContext().databaseManager;
  db.deleteTag(tagId);

  QJsonObject result;
  result[QStringLiteral("tagId")]   = tagId;
  result[QStringLiteral("deleted")] = true;
  return CommandResponse::makeSuccess(id, result);
}

/**
 * @brief Rename a tag.
 */
API::CommandResponse API::Handlers::SessionsHandler::renameTag(const QString& id,
                                                               const QJsonObject& params)
{
  if (!params.contains(QStringLiteral("tagId")))
    return CommandResponse::makeMissingParam(id, "tagId");

  if (!params.contains(QStringLiteral("newLabel")))
    return CommandResponse::makeMissingParam(id, "newLabel");

  const int tagId     = params.value(QStringLiteral("tagId")).toInt();
  const auto newLabel = params.value(QStringLiteral("newLabel")).toString();
  auto& db            = API::handlerContext().databaseManager;
  db.renameTag(tagId, newLabel);

  QJsonObject result;
  result[QStringLiteral("tagId")]    = tagId;
  result[QStringLiteral("newLabel")] = newLabel;
  result[QStringLiteral("renamed")]  = true;
  return CommandResponse::makeSuccess(id, result);
}

/**
 * @brief Attach a tag to a stored session.
 */
API::CommandResponse API::Handlers::SessionsHandler::assignTag(const QString& id,
                                                               const QJsonObject& params)
{
  if (!params.contains(QStringLiteral("sessionId")))
    return CommandResponse::makeMissingParam(id, "sessionId");

  if (!params.contains(QStringLiteral("tagId")))
    return CommandResponse::makeMissingParam(id, "tagId");

  const int sessionId = params.value(QStringLiteral("sessionId")).toInt();
  const int tagId     = params.value(QStringLiteral("tagId")).toInt();
  auto& db            = API::handlerContext().databaseManager;
  db.assignTagToSession(sessionId, tagId);

  QJsonObject result;
  result[QStringLiteral("sessionId")] = sessionId;
  result[QStringLiteral("tagId")]     = tagId;
  result[QStringLiteral("assigned")]  = true;
  return CommandResponse::makeSuccess(id, result);
}

/**
 * @brief Detach a tag from a stored session.
 */
API::CommandResponse API::Handlers::SessionsHandler::removeTag(const QString& id,
                                                               const QJsonObject& params)
{
  if (!params.contains(QStringLiteral("sessionId")))
    return CommandResponse::makeMissingParam(id, "sessionId");

  if (!params.contains(QStringLiteral("tagId")))
    return CommandResponse::makeMissingParam(id, "tagId");

  const int sessionId = params.value(QStringLiteral("sessionId")).toInt();
  const int tagId     = params.value(QStringLiteral("tagId")).toInt();
  auto& db            = API::handlerContext().databaseManager;
  db.removeTagFromSession(sessionId, tagId);

  QJsonObject result;
  result[QStringLiteral("sessionId")] = sessionId;
  result[QStringLiteral("tagId")]     = tagId;
  result[QStringLiteral("removed")]   = true;
  return CommandResponse::makeSuccess(id, result);
}

#endif  // BUILD_COMMERCIAL
