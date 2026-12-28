/*
 * Serial Studio
 * https://serial-studio.com/
 *
 * Copyright (C) 2020–2025 Alex Spataru
 *
 * This file is dual-licensed:
 *
 * - Under the GNU GPLv3 (or later) for builds that exclude Pro modules.
 * - Under the Serial Studio Commercial License for builds that include
 *   any Pro functionality.
 *
 * You must comply with the terms of one of these licenses, depending
 * on your use case.
 *
 * For GPL terms, see <https://www.gnu.org/licenses/gpl-3.0.html>
 * For commercial terms, see LICENSES/LicenseRef-SerialStudio-Commercial.txt.
 *
 * SPDX-License-Identifier: GPL-3.0-or-later OR LicenseRef-SerialStudio-Commercial
 */

#include "API/CommandHandler.h"

#include <QScopedValueRollback>

#include "API/CommandRegistry.h"
#include "API/Handlers/BluetoothLEHandler.h"
#include "API/Handlers/ControlScriptHandler.h"
#include "API/Handlers/CSVExportHandler.h"
#include "API/Handlers/CSVPlayerHandler.h"
#include "API/Handlers/DataTablesHandler.h"
#include "API/Handlers/IOManagerHandler.h"
#include "API/Handlers/MirrorHandler.h"
#include "API/Handlers/NetworkHandler.h"
#include "API/Handlers/ProjectHandler.h"
#include "API/Handlers/ScriptsHandler.h"
#include "API/Handlers/SourceHandler.h"
#include "API/Handlers/StreamHandler.h"
#include "API/Handlers/SystemHandler.h"
#include "API/Handlers/TransformLibraryHandler.h"
#include "API/Handlers/UARTHandler.h"
#include "API/ScriptCommandPolicy.h"
#include "API/Server.h"
#include "DataModel/PipelineModules.h"
#include "DataModel/ProjectModel.h"

#ifdef BUILD_COMMERCIAL
#  include "API/Handlers/AudioHandler.h"
#  include "API/Handlers/CANBusHandler.h"
#  include "API/Handlers/EipHandler.h"
#  include "API/Handlers/HIDHandler.h"
#  include "API/Handlers/Iec104Handler.h"
#  include "API/Handlers/InfluxHandler.h"
#  include "API/Handlers/MDF4ExportHandler.h"
#  include "API/Handlers/MDF4PlayerHandler.h"
#  include "API/Handlers/ModbusHandler.h"
#  include "API/Handlers/MqttHandler.h"
#  include "API/Handlers/OpcUaHandler.h"
#  include "API/Handlers/ProcessHandler.h"
#  include "API/Handlers/S7Handler.h"
#  include "API/Handlers/SessionsHandler.h"
#  include "API/Handlers/USBHandler.h"
#endif

//--------------------------------------------------------------------------------------------------
// Constants
//--------------------------------------------------------------------------------------------------

constexpr int kMaxBatchCommands = 256;

//--------------------------------------------------------------------------------------------------
// Constructor/destructor & singleton access functions
//--------------------------------------------------------------------------------------------------

/**
 * @brief Constructs the CommandHandler
 */
API::CommandHandler::CommandHandler(QObject* parent) : QObject(parent), m_initialized(false) {}

/**
 * @brief Gets the singleton instance of the CommandHandler
 */
API::CommandHandler& API::CommandHandler::instance()
{
  static CommandHandler singleton;
  return singleton;
}

//--------------------------------------------------------------------------------------------------
// Message processing
//--------------------------------------------------------------------------------------------------

/**
 * @brief Process an incoming message and generate a response
 */
QByteArray API::CommandHandler::processMessage(const QByteArray& data, const CommandOrigin origin)
{
  QString type;
  QJsonObject json;

  if (!parseMessage(data, type, json)) {
    return CommandResponse::makeError(
             QString(), ErrorCode::InvalidJson, QStringLiteral("Failed to parse JSON message"))
      .toJsonBytes();
  }

  if (type == MessageType::Command) {
    const auto request = CommandRequest::fromJson(json);
    if (!request.isValid()) {
      return CommandResponse::makeError(
               request.id, ErrorCode::InvalidMessageType, QStringLiteral("Missing 'command' field"))
        .toJsonBytes();
    }
    return processCommand(request, origin).toJsonBytes();
  }

  else if (type == MessageType::Batch) {
    const QString batchId    = json.value(QStringLiteral("id")).toString();
    const auto commandsArray = json.value(QStringLiteral("commands")).toArray();

    if (commandsArray.isEmpty()) {
      return CommandResponse::makeError(batchId,
                                        ErrorCode::InvalidMessageType,
                                        QStringLiteral("Empty or invalid 'commands' array"))
        .toJsonBytes();
    }

    if (commandsArray.size() > kMaxBatchCommands) {
      return CommandResponse::makeError(
               batchId, ErrorCode::InvalidParam, QStringLiteral("Batch size exceeds limit"))
        .toJsonBytes();
    }

    const auto batch = BatchRequest::fromJson(json);
    return processBatch(batch, origin).toJsonBytes();
  }

  return CommandResponse::makeError(QString(),
                                    ErrorCode::InvalidMessageType,
                                    QStringLiteral("Unknown message type: %1").arg(type))
    .toJsonBytes();
}

/**
 * @brief The policy a project's own scripts dispatch under (spec 0120): every command, outer or
 *        nested, except the few ScriptCommandPolicy refuses. Refused, never prompted.
 */
static API::DispatchPolicy scriptDispatchPolicy()
{
  return [](const QString& id, const QString& name, const QJsonObject& params, int depth) {
    Q_UNUSED(depth)
    const auto& project = DataModel::pipelineModules().projectModel;
    const auto refusal  = API::ScriptCommandPolicy::refusal(name, params, project.jsonFilePath());
    if (!refusal.has_value())
      return std::optional<API::CommandResponse>();

    return std::optional<API::CommandResponse>(
      API::CommandResponse::makeError(id, API::ErrorCode::ExecutionError, *refusal));
  };
}

/**
 * @brief The origin mark of the command processCommand() is running, restored on exit so a
 *        request served inside a script's call answers for itself; GUI thread only, like the
 *        dispatch scopes.
 */
static bool& scriptOriginMark()
{
  static bool active = false;
  return active;
}

/**
 * @brief Whether the command running now came from a project's script, so what it loads is not
 *        something the person opened (the launch consent asks this when the project file changes).
 */
bool API::CommandHandler::scriptOriginActive() noexcept
{
  return scriptOriginMark();
}

/**
 * @brief Process a single command request under the origin's dispatch scope: a remote request
 *        answers to the server's policy for it and every command it nests; a trusted request
 *        shadows any remote scope it runs inside. Both scopes also shadow a caller's dispatch
 *        policy (spec 0098), so a script's own policy opens AFTER the trusted scope.
 */
API::CommandResponse API::CommandHandler::processCommand(const CommandRequest& request,
                                                         const CommandOrigin origin)
{
  static auto& registry = CommandRegistry::instance();
  const QScopedValueRollback<bool> mark(scriptOriginMark(), origin == CommandOrigin::Script);
  if (origin != CommandOrigin::Remote) {
    const RemoteDispatchScope trusted((RemoteGate()));
    if (origin != CommandOrigin::Script)
      return registry.execute(request.command, request.id, request.params);

    const DispatchPolicyScope scriptPolicy(scriptDispatchPolicy());
    return registry.execute(request.command, request.id, request.params);
  }

  static auto& server = Server::instance();
  const RemoteDispatchScope scope(
    [](const QString& id, const QString& name, const QJsonObject& params) {
      return server.authorizeRemoteCommand(id, name, params);
    });
  return registry.execute(request.command, request.id, request.params);
}

//--------------------------------------------------------------------------------------------------
// Batch processing
//--------------------------------------------------------------------------------------------------

/**
 * @brief Process a batch of commands in sequential order
 */
API::BatchResponse API::CommandHandler::processBatch(const BatchRequest& batch,
                                                     const CommandOrigin origin)
{
  BatchResponse response;
  response.id      = batch.id;
  response.success = true;

  for (const auto& cmd : batch.commands) {
    const auto result = processCommand(cmd, origin);
    response.results.append(result);

    if (!result.success)
      response.success = false;
  }

  return response;
}

//--------------------------------------------------------------------------------------------------
// Command metadata
//--------------------------------------------------------------------------------------------------

/**
 * @brief Get information about all available commands
 */
QJsonObject API::CommandHandler::getAvailableCommands() const
{
  QJsonObject result;
  QJsonArray commandList;

  static auto& registry = CommandRegistry::instance();
  const auto& commands  = registry.commands();
  for (auto it = commands.constBegin(); it != commands.constEnd(); ++it) {
    QJsonObject cmdInfo;
    cmdInfo[QStringLiteral("name")]        = it.key();
    cmdInfo[QStringLiteral("description")] = it.value().description;
    commandList.append(cmdInfo);
  }

  result[QStringLiteral("commands")] = commandList;
  return result;
}

//--------------------------------------------------------------------------------------------------
// ICommandExecutor
//--------------------------------------------------------------------------------------------------

/**
 * @brief Runs one in-process command for a project's script (parser, transform, control script or
 *        macro, the only ICommandExecutor callers); script origin, so the remote consent gate never
 *        applies and only the script policy does.
 */
API::CommandResponse API::CommandHandler::execute(const CommandRequest& request)
{
  return processCommand(request, CommandOrigin::Script);
}

/**
 * @brief Reports whether @p name is a registered command.
 */
bool API::CommandHandler::hasCommand(const QString& name) const
{
  static auto& registry = CommandRegistry::instance();
  return registry.hasCommand(name);
}

/**
 * @brief Lists every registered command name, sorted as the registry keeps them.
 */
QStringList API::CommandHandler::commandNames() const
{
  static auto& registry = CommandRegistry::instance();
  return registry.availableCommands();
}

//--------------------------------------------------------------------------------------------------
// Handler registration
//--------------------------------------------------------------------------------------------------

/**
 * @brief Registers the command handlers that live at or below the API layer. The handlers that
 *        reach the user interface register through UI::ApiHandlers::registerAll() and the
 *        licensing set through the composition root, so this library never names them.
 */
void API::CommandHandler::registerCoreHandlers()
{
  if (m_initialized)
    return;

  static auto& registry = CommandRegistry::instance();
  registry.registerCommand(QStringLiteral("api.getCommands"),
                           QStringLiteral("Get list of all available commands"),
                           [this](const QString& id, const QJsonObject&) {
                             return CommandResponse::makeSuccess(id, getAvailableCommands());
                           });

  Handlers::IOManagerHandler::registerCommands();
  Handlers::UARTHandler::registerCommands();
  Handlers::NetworkHandler::registerCommands();
  Handlers::BluetoothLEHandler::registerCommands();
  Handlers::CSVExportHandler::registerCommands();
  Handlers::ProjectHandler::registerCommands(registry);
  Handlers::CSVPlayerHandler::registerCommands();
  Handlers::SourceHandler::registerCommands();
  Handlers::DataTablesHandler::registerCommands();
  Handlers::ScriptsHandler::registerCommands();
  Handlers::ControlScriptHandler::registerCommands();
  Handlers::TransformLibraryHandler::registerCommands(registry);
  Handlers::SystemHandler::registerCommands();
  Handlers::StreamHandler::registerCommands();
  Handlers::MirrorHandler::registerCommands();

#ifdef BUILD_COMMERCIAL
  Handlers::ModbusHandler::registerCommands();
  Handlers::OpcUaHandler::registerCommands();
  Handlers::CANBusHandler::registerCommands();
  Handlers::MDF4ExportHandler::registerCommands();
  Handlers::AudioHandler::registerCommands();
  Handlers::MDF4PlayerHandler::registerCommands();
  Handlers::HIDHandler::registerCommands();
  Handlers::USBHandler::registerCommands();
  Handlers::ProcessHandler::registerCommands();
  Handlers::SessionsHandler::registerCommands();
  Handlers::MqttHandler::registerCommands();
  Handlers::InfluxHandler::registerCommands();
  Handlers::S7Handler::registerCommands();
  Handlers::EipHandler::registerCommands();
  Handlers::Iec104Handler::registerCommands();
#endif

  m_initialized = true;
}
