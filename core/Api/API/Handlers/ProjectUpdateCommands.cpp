/*
 * Serial Studio
 * https://serial-studio.com/
 *
 * Copyright (C) 2020-2025 Alex Spataru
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

#include "API/Handlers/ProjectUpdateCommands.h"

#include <cmath>
#include <limits>
#include <optional>
#include <QJsonArray>
#include <QJsonObject>
#include <QSet>

#include "API/Handlers/ProjectApiSupport.h"
#include "API/Handlers/ProjectHandler.h"
#include "API/SchemaBuilder.h"
#include "Core/Checksum.h"
#include "Core/DataModel/Frame.h"
#include "Core/DataModel/FrameSupport.h"
#include "Core/License.h"
#include "Core/SerialStudio.h"
#include "DataModel/Filters/FilterRegistry.h"
#include "DataModel/PipelineModules.h"
#include "DataModel/ProjectModel.h"

using namespace API::Handlers::ProjectApiSupport;

namespace API::Handlers {

//--------------------------------------------------------------------------------------------------
// Legacy alarm-field synthesis for MCP input compatibility
//--------------------------------------------------------------------------------------------------

/**
 * @brief Applies simple-mode alarmEnabled / alarmLow / alarmHigh fields to a dataset's alarmBands.
 *        Non-static: the generated dataset field appliers call it for the v3.3 legacy inputs.
 */
void applySimpleAlarmFields(DataModel::Dataset& d,
                            std::optional<bool> enabled,
                            std::optional<double> low,
                            std::optional<double> high)
{
  bool curEnabled       = !d.alarmBands.empty();
  double curLow         = std::numeric_limits<double>::quiet_NaN();
  double curHigh        = std::numeric_limits<double>::quiet_NaN();
  const double rangeMin = qMin(d.wgtMin, d.wgtMax);
  const double rangeMax = qMax(d.wgtMin, d.wgtMax);
  for (const auto& b : d.alarmBands) {
    if (static_cast<int>(b.severity) < 2)
      continue;

    const double bLo = qMin(b.min, b.max);
    const double bHi = qMax(b.min, b.max);
    if (qFuzzyCompare(1.0 + bLo, 1.0 + rangeMin) && bHi < rangeMax)
      curLow = bHi;
    else if (bLo > rangeMin && qFuzzyCompare(1.0 + bHi, 1.0 + rangeMax))
      curHigh = bLo;
  }

  const bool useEnabled = enabled.value_or(curEnabled);
  const double useLow   = low.value_or(curLow);
  const double useHigh  = high.value_or(curHigh);

  d.alarmBands.clear();
  if (!useEnabled)
    return;

  const double range = rangeMax - rangeMin;
  if (range <= 0)
    return;

  const double lo = std::isnan(useLow) ? rangeMin + range * 0.20 : useLow;
  const double hi = std::isnan(useHigh) ? rangeMin + range * 0.80 : useHigh;
  if (lo > rangeMin && lo < rangeMax) {
    DataModel::AlarmBand band;
    band.min      = rangeMin;
    band.max      = lo;
    band.severity = DataModel::AlarmSeverity::Warning;
    d.alarmBands.push_back(band);
  }

  if (hi > rangeMin && hi < rangeMax && hi > lo) {
    DataModel::AlarmBand band;
    band.min      = hi;
    band.max      = rangeMax;
    band.severity = DataModel::AlarmSeverity::Warning;
    d.alarmBands.push_back(band);
  }
}

/**
 * @brief Appends an unknown_field warning to @p result when @p params has unconsumed keys.
 */
static void appendUnknownFieldsWarning(QJsonObject& result,
                                       const QJsonObject& params,
                                       const QSet<QString>& consumed,
                                       const QString& command)
{
  QJsonArray unknownFields;
  for (const auto& key : params.keys())
    if (!consumed.contains(key))
      unknownFields.append(key);

  if (unknownFields.isEmpty())
    return;

  QJsonArray warnings;
  if (result.contains(QStringLiteral("warnings")))
    warnings = result.value(QStringLiteral("warnings")).toArray();

  QJsonObject w;
  w[QStringLiteral("code")]   = QStringLiteral("unknown_field");
  w[QStringLiteral("fields")] = unknownFields;
  w[QStringLiteral("message")] =
    QStringLiteral("These fields were ignored because they are not patchable via %1. "
                   "Call meta.describeCommand for the list of writable fields, "
                   "or check your spelling.")
      .arg(command);
  warnings.append(w);

  result[QStringLiteral("warnings")] = warnings;
}

/**
 * @brief Returns true and marks @p key consumed when @p params carries it.
 */
[[nodiscard]] static bool takeParam(const QJsonObject& params,
                                    QSet<QString>& consumed,
                                    const QString& key)
{
  if (!params.contains(key))
    return false;

  consumed.insert(key);
  return true;
}

/**
 * @brief Applies the spec-0080 state binding (where a control reads the state it displays) under
 *        the same keys the project file uses, so a binding written here reads back through
 *        project.outputWidget.get and survives a save.
 */
static void applyOutputStateFields(DataModel::OutputWidget& w,
                                   const QJsonObject& params,
                                   QSet<QString>& consumed)
{
  const auto take = [&](const QString& key) {
    return takeParam(params, consumed, key);
  };

  if (take(Keys::OutputStateSource))
    w.stateSource =
      static_cast<DataModel::OutputStateSource>(params.value(Keys::OutputStateSource).toInt());

  if (take(Keys::OutputStateDatasetId))
    w.stateDatasetId = params.value(Keys::OutputStateDatasetId).toInt();

  if (take(Keys::OutputStateTable))
    w.stateTable = params.value(Keys::OutputStateTable).toString().simplified();

  if (take(Keys::OutputStateVariable))
    w.stateVariable = params.value(Keys::OutputStateVariable).toString().simplified();

  if (take(Keys::OutputStateOnValue))
    w.stateOnValue = params.value(Keys::OutputStateOnValue).toString();

  if (take(Keys::OutputStateConfirmMs))
    w.stateConfirmMs = params.value(Keys::OutputStateConfirmMs).toInt();

  if (take(Keys::OutputReplyTokenId))
    w.replyTokenDatasetId = params.value(Keys::OutputReplyTokenId).toInt();

  if (take(Keys::OutputReplyCodeId))
    w.replyCodeDatasetId = params.value(Keys::OutputReplyCodeId).toInt();

  if (take(Keys::OutputReplyMessageId))
    w.replyMessageDatasetId = params.value(Keys::OutputReplyMessageId).toInt();
}

/**
 * @brief True when @p params names a joystick input the binding reader refuses (an unknown
 *        input, layout or control name). An object that names no input clears the binding and
 *        is not refused; a refused one would clear it too, with the caller told it worked.
 */
[[nodiscard]] static bool joystickPatchRefused(const QJsonObject& params)
{
  const auto obj = params.value(Keys::OutputJoystick).toObject();
  if (obj.value(Keys::JoystickInputKind).toString().isEmpty())
    return false;

  DataModel::JoystickBinding probe;
  return !DataModel::read(probe, obj);
}

/**
 * @brief Applies every patchable output-widget field present in @p params, recording each key it
 *        consumed so the caller can warn about the rest. Finishes through DataModel::normalize, so
 *        this door enforces what read() enforces for a project file: an unclamped encoding fell
 *        back to UTF-8 silently, and a negative source id tripped an assertion much later.
 */
static void applyOutputWidgetFields(DataModel::OutputWidget& w,
                                    const QJsonObject& params,
                                    QSet<QString>& consumed)
{
  const auto take = [&](const QString& key) {
    return takeParam(params, consumed, key);
  };

  if (take(QStringLiteral("title")))
    w.title = params.value(QStringLiteral("title")).toString();

  if (take(QStringLiteral("icon")))
    w.icon = params.value(QStringLiteral("icon")).toString();

  if (take(QStringLiteral("transmitFunction")))
    w.transmitFunction = params.value(QStringLiteral("transmitFunction")).toString();

  if (take(Keys::SourceId))
    w.sourceId = params.value(Keys::SourceId).toInt();

  if (take(QStringLiteral("txEncoding")))
    w.txEncoding = params.value(QStringLiteral("txEncoding")).toInt();

  if (take(QStringLiteral("monoIcon")))
    w.monoIcon = params.value(QStringLiteral("monoIcon")).toBool();

  if (take(QStringLiteral("checkable")))
    w.checkable = params.value(QStringLiteral("checkable")).toBool();

  if (take(QStringLiteral("showTitle")))
    w.hideTitle = !params.value(QStringLiteral("showTitle")).toBool();

  if (take(QStringLiteral("labels")))
    w.positionLabels = params.value(QStringLiteral("labels")).toString();

  if (take(QStringLiteral("springReturn")))
    w.springReturn = params.value(QStringLiteral("springReturn")).toBool();

  if (take(QStringLiteral("style")))
    w.style =
      static_cast<DataModel::OutputWidgetStyle>(params.value(QStringLiteral("style")).toInt());

  if (take(QStringLiteral("color")))
    w.color = params.value(QStringLiteral("color")).toString();

  if (take(QStringLiteral("size")))
    w.size = static_cast<DataModel::OutputWidgetSize>(params.value(QStringLiteral("size")).toInt());

  if (take(QStringLiteral("onLabel")))
    w.onLabel = params.value(QStringLiteral("onLabel")).toString();

  if (take(QStringLiteral("offLabel")))
    w.offLabel = params.value(QStringLiteral("offLabel")).toString();

  if (take(QStringLiteral("minValue")))
    w.minValue = SerialStudio::toDouble(params.value(QStringLiteral("minValue")));

  if (take(QStringLiteral("maxValue")))
    w.maxValue = SerialStudio::toDouble(params.value(QStringLiteral("maxValue")));

  if (take(QStringLiteral("stepSize")))
    w.stepSize = SerialStudio::toDouble(params.value(QStringLiteral("stepSize")));

  if (take(QStringLiteral("initialValue")))
    w.initialValue = SerialStudio::toDouble(params.value(QStringLiteral("initialValue")));

  if (take(Keys::OutputInputKind))
    w.inputKind =
      static_cast<DataModel::OutputInputKind>(params.value(Keys::OutputInputKind).toInt());

  if (take(QStringLiteral("decimals")))
    w.decimals = params.value(QStringLiteral("decimals")).toInt();

  if (take(QStringLiteral("units")))
    w.units = params.value(QStringLiteral("units")).toString();

  if (take(QStringLiteral("quantize")))
    w.quantize = params.value(QStringLiteral("quantize")).toBool();

  if (take(Keys::OutputJoystick))
    (void)DataModel::read(w.joystick, params.value(Keys::OutputJoystick).toObject());

  applyOutputStateFields(w, params, consumed);
  DataModel::normalize(w);
}

}  // namespace API::Handlers

//--------------------------------------------------------------------------------------------------
// Command registration
//--------------------------------------------------------------------------------------------------

/**
 * @brief Builds the project.dataset.update schema: the two identity params plus every typed field
 *        the property registry declares, so callers read the field list instead of parsing prose.
 */
[[nodiscard]] static QJsonObject datasetUpdateSchema()
{
  auto schema = API::makeSchema({
    {QStringLiteral("groupId"), QStringLiteral("integer"),   QStringLiteral("Target group id")},
    {          Keys::DatasetId, QStringLiteral("integer"), QStringLiteral("Target dataset id")}
  });

  auto properties   = schema.value(QStringLiteral("properties")).toObject();
  const auto fields = API::Handlers::datasetFieldSchema();
  for (auto it = fields.constBegin(); it != fields.constEnd(); ++it)
    properties.insert(it.key(), it.value());

  schema.insert(QStringLiteral("properties"), properties);
  return schema;
}

/**
 * @brief Binds the command class to the registry it publishes into.
 */
API::Handlers::ProjectUpdateCommands::ProjectUpdateCommands(CommandRegistry& registry)
  : m_registry(registry)
{}

/**
 * @brief Registers project.group.update, project.dataset.update, project.action.update and
 *        project.outputWidget.update.
 */
void API::Handlers::ProjectUpdateCommands::registerCommands()
{
  auto& registry = m_registry;

  registry.registerCommand(
    QStringLiteral("project.group.update"),
    QStringLiteral("Patch group fields by id (params: groupId, plus any of title, "
                   "widget, columns, sourceId, painterCode). Unknown fields are "
                   "accepted but ignored, and surfaced in result.warnings[].fields "
                   "with code 'unknown_field'."),
    makeSchema({
      {QStringLiteral("groupId"), QStringLiteral("integer"), QStringLiteral("Target group id")}
  }),
    &groupUpdate);

  registry.registerCommand(
    QStringLiteral("project.dataset.update"),
    QStringLiteral("Patch dataset fields by id: params are groupId, datasetId, plus any of "
                   "the writable fields declared in this command's schema -- read the typed "
                   "'properties' block for each field's type, description and enum domain "
                   "instead of guessing from prose.\n"
                   "Fields whose project-file spelling differs from the API name (plotMin, "
                   "plotMax, widgetMin, widgetMax, xAxis, datasetSourceId) are accepted as "
                   "aliases, so an object read back from the API can be written straight "
                   "through without loss.\n"
                   "Nested collections: alarmBands takes an array of "
                   "{min,max,severity,color,label,blink} objects (severity=0..3 for "
                   "Info/Ok/Warning/Critical), and legacy alarmLow/alarmHigh/alarmEnabled "
                   "still drive the 2-band simple mode; fftMarkers takes an array of "
                   "{freq,endFreq,label,color,warningDb,alarmDb} objects (see "
                   "project.dataset.setFFTMarkers for field semantics).\n"
                   "The boolean fields graph/fft/led/waterfall toggle the same flags as "
                   "project.dataset.setOption -- use them here when patching multiple "
                   "fields at once. Multiplot groups follow the group's FIRST dataset for "
                   "plotLogX/plotLogY, so set those flags on every member to keep the group "
                   "coherent.\n"
                   "Unknown fields are accepted but ignored, and surfaced in "
                   "result.warnings[].fields with code 'unknown_field' so the caller "
                   "can self-correct on the next turn instead of silently mis-applying "
                   "a typo.\n"
                   "REMINDERS for compute-only datasets:\n"
                   "  - Set virtual=true when the dataset's value comes from "
                   "transformCode rather than from a slot in the parser output. "
                   "Without virtual=true the dataset still tries to read "
                   "channels[index-1] and ends up empty.\n"
                   "  - `index` is the 1-based parser-output slot (0 = unassigned). "
                   "Patchable via this call; bulk-renumbering 40 datasets is best "
                   "done through project.batch to avoid round-trip overhead.\n"
                   "  - Set transformLanguage explicitly (0=JavaScript, 1=Lua, "
                   "-1=inherit from source). Mismatched language vs code = silent "
                   "compile failure. Lua is the recommended default; it's faster "
                   "on the hotpath."),
    datasetUpdateSchema(),
    &datasetUpdate);

  registry.registerCommand(
    QStringLiteral("project.action.update"),
    QStringLiteral("Patch action fields by id (params: actionId, plus any of title, icon, "
                   "txData, eolSequence, timerMode, timerIntervalMs, repeatCount, "
                   "sourceId, txEncoding, binaryData, autoExecuteOnConnect, and checksum: "
                   "a registry name like 'CRC-16-MODBUS', empty = none, appended to the "
                   "payload after the EOL). Unknown "
                   "fields are accepted but ignored, and surfaced in "
                   "result.warnings[].fields with code 'unknown_field'."),
    makeSchema({
      {QStringLiteral("actionId"), QStringLiteral("integer"), QStringLiteral("Target action id")}
  }),
    &actionUpdate);

  registry.registerCommand(
    QStringLiteral("project.outputWidget.update"),
    QStringLiteral(
      "Patch output-widget fields by id (params: groupId, widgetId, plus any "
      "of title, icon, transmitFunction, sourceId, txEncoding, monoIcon, "
      "checkable, color, size, onLabel, offLabel, minValue, maxValue, "
      "stepSize, initialValue, stateSource, stateDatasetId, stateTable, "
      "stateVariable, stateOnValue, stateConfirmMs, inputKind, decimals, "
      "units, quantize, style, labels, springReturn, replyTokenDatasetId, replyCodeDatasetId, "
      "replyMessageDatasetId, joystick). style is 0=standard, 1=illuminated and "
      "2=emergency stop for a button (an emergency stop always latches), and "
      "3=selector for a knob, with one detent per stepSize from minValue to "
      "maxValue named by labels (comma-separated, one per position) and, with "
      "springReturn, going back to initialValue (sent once) when let go. A text "
      "field takes 4=readout display and 5=keypad entry (a number field), "
      "6=command line (a text field) and 7=compact; a style its inputKind "
      "cannot take draws as standard but is kept. A style the control type "
      "does not take reverts to standard. A checkable button "
      "latches and transmits 1 (on) / 0 (off) like a toggle, instead of "
      "pulsing a single value on click; color is a hex fill override (empty "
      "= group accent) and size (a button or a text field) is 0=small, 1=normal, 2=large, 3=extra "
      "large. stateSource binds the displayed state to feedback (0=none, "
      "1=dataset via stateDatasetId, 2=variable via stateTable/"
      "stateVariable); stateOnValue is the value that reads as on (empty = "
      "any non-zero) and stateConfirmMs how long a request stays "
      "outstanding. The reply ids are dataset uniqueIds (-1 = unbound): the "
      "device echoes the token transmit(value, token) was given in the token "
      "dataset and reports a result code (0 acknowledges, anything else "
      "refuses) with an optional message; token and code must both be set. "
      "inputKind is 0=text, 1=number for a text field; a "
      "number field, slider and knob enforce minValue to maxValue before "
      "transmit() runs and refuse a value outside it as out of range, so a "
      "transmitFunction needs no range clamp. decimals (-1 = automatic) and "
      "units are display only; quantize snaps a typed number field value to "
      "stepSize counted from minValue. joystick binds one joystick input to "
      "the control and replaces the whole binding: {slot (0 = Joystick 1), layout ('standard' with control, a gamepad input by name such as "
      "'leftx', 'righttrigger', 'a' or 'dpup', the same on every gamepad and operating system, "
      "or 'device' with index, one joystick's own input number), "
      "input ('axis' for a slider or knob, 'button' or 'hat' for a button or "
      "toggle), and for an axis mode ('position' maps the stick onto "
      "minValue to maxValue, 'rate' moves the value at speed units per second "
      "and holds it), rest ('centre' for a stick, 'end' for a trigger), "
      "invert, deadzone (0 to 0.5); for a hat direction ('up', 'right', "
      "'down', 'left'); for a button or hat hold (on while held instead of "
      "flipping on each press)}. An empty object unbinds, and a binding the "
      "control type cannot use is dropped. The operator still has to arm "
      "joystick control in the app before a binding sends anything. The transmitFunction is "
      "**JavaScript only** -- runs in QJSEngine to convert UI state into "
      "device bytes. **Call meta.fetchScriptingDocs{kind:'output_widget_js'} "
      "before authoring** for the function signature (transmit(value) "
      "returning a Uint8Array / string), the per-widget value semantics, and "
      "the injected Modbus/CAN helper globals (modbusWriteRegister / "
      "modbusWriteRegisters / modbusWriteCoil / modbusWriteFloat, each with an "
      "optional trailing unit 1..247 to write to another unit on the bus / "
      "canSendFrame / canSendValue). "
      "Validate first with project.outputWidget.dryRun."),
    makeSchema({
      { QStringLiteral("groupId"),QStringLiteral("integer"),QStringLiteral("Target group id")                           },
      {QStringLiteral("widgetId"),
       QStringLiteral("integer"),
       QStringLiteral("Target widget index within the group")}
  }),
    &outputWidgetUpdate);
}

//--------------------------------------------------------------------------------------------------
// Bulk update mutators: stateless, id required, PATCH semantics
//--------------------------------------------------------------------------------------------------

/**
 * @brief Patch any subset of group fields by id.
 */
API::CommandResponse API::Handlers::ProjectUpdateCommands::groupUpdate(const QString& id,
                                                                       const QJsonObject& params)
{
  if (!params.contains(QStringLiteral("groupId")))
    return CommandResponse::makeMissingParam(id, "groupId");

  const int groupId  = params.value(QStringLiteral("groupId")).toInt();
  auto& project      = DataModel::pipelineModules().projectModel;
  const auto& groups = project.groups();
  if (groupId < 0 || static_cast<size_t>(groupId) >= groups.size())
    return CommandResponse::makeError(
      id, ErrorCode::InvalidParam, QStringLiteral("Group id not found: %1").arg(groupId));

  DataModel::Group g = groups[groupId];
  bool rebuildTree   = false;
  QSet<QString> consumed{QStringLiteral("groupId")};
  const auto identityKeyCount = consumed.size();

  const auto take = [&](const QString& key) {
    return takeParam(params, consumed, key);
  };

  if (take(QStringLiteral("title"))) {
    g.title     = params.value(QStringLiteral("title")).toString();
    rebuildTree = true;
  }
  if (take(QStringLiteral("widget"))) {
    g.widget    = params.value(QStringLiteral("widget")).toString();
    rebuildTree = true;
  }
  if (take(QStringLiteral("columns")))
    g.columns = params.value(QStringLiteral("columns")).toInt();

  if (take(Keys::SourceId))
    g.sourceId = params.value(Keys::SourceId).toInt();

  if (take(QStringLiteral("painterCode")))
    g.painterCode = params.value(QStringLiteral("painterCode")).toString();

  if (consumed.size() > identityKeyCount)
    rebuildTree = true;

  project.updateGroup(groupId, g, rebuildTree);

  QJsonObject result;
  result[QStringLiteral("groupId")] = groupId;
  result[QStringLiteral("updated")] = true;
  appendUnknownFieldsWarning(result, params, consumed, QStringLiteral("project.group.update"));
  return CommandResponse::makeSuccess(id, result);
}

/**
 * @brief Patch any subset of dataset fields by groupId + datasetId; any applied field forces
 *        the tree rebuild so the epoch-gated dashboard apply and editor reload fire.
 */
API::CommandResponse API::Handlers::ProjectUpdateCommands::datasetUpdate(const QString& id,
                                                                         const QJsonObject& params)
{
  if (!params.contains(QStringLiteral("groupId")))
    return CommandResponse::makeMissingParam(id, "groupId");

  if (!params.contains(Keys::DatasetId))
    return CommandResponse::makeError(
      id, ErrorCode::MissingParam, QStringLiteral("Missing required parameter: datasetId"));

  const int groupId   = params.value(QStringLiteral("groupId")).toInt();
  const int datasetId = params.value(Keys::DatasetId).toInt();
  auto& project       = DataModel::pipelineModules().projectModel;
  const auto& groups  = project.groups();
  if (groupId < 0 || static_cast<size_t>(groupId) >= groups.size())
    return CommandResponse::makeError(
      id, ErrorCode::InvalidParam, QStringLiteral("Group id not found: %1").arg(groupId));

  const auto& datasets = groups[groupId].datasets;
  if (datasetId < 0 || static_cast<size_t>(datasetId) >= datasets.size())
    return CommandResponse::makeError(id,
                                      ErrorCode::InvalidParam,
                                      QStringLiteral("Dataset id not found: %1 in group %2")
                                        .arg(QString::number(datasetId), QString::number(groupId)));

  const auto labelsShape =
    params.contains(Keys::Labels) ? labelRowsShapeError(params.value(Keys::Labels)) : QString();
  if (!labelsShape.isEmpty())
    return CommandResponse::makeError(id, ErrorCode::InvalidParam, labelsShape);

  DataModel::Dataset d = datasets[datasetId];
  bool rebuildTree     = false;
  QSet<QString> consumed{
    QStringLiteral("groupId"), Keys::DatasetId, QStringLiteral("expectedProjectEpoch")};
  const auto identityKeyCount = consumed.size();
  const QString err = ProjectHandler::applyDatasetUpdateParams(d, params, rebuildTree, consumed);
  if (!err.isEmpty())
    return CommandResponse::makeError(id, ErrorCode::InvalidParam, err);

  if (SerialStudio::authorsTransform(datasets[datasetId], d) && !Core::License::activated())
    return CommandResponse::makeError(id, ErrorCode::OperationFailed, transformsRequirePro());

  if (SerialStudio::authorsFilter(datasets[datasetId], d) && !Core::License::activated())
    return CommandResponse::makeError(id, ErrorCode::OperationFailed, filtersRequirePro());

  QString filterError;
  d.filter           = d.filter.trimmed();
  const auto tunings = QJsonObject::fromVariantMap(d.filterParams);
  if (SerialStudio::authorsFilter(datasets[datasetId], d)
      && !DataModel::makeFilterChannel(d.filter, tunings, filterError))
    return CommandResponse::makeError(id, ErrorCode::InvalidParam, filterError);

  if (consumed.size() > identityKeyCount)
    rebuildTree = true;

  const auto preEpoch = captureProjectEpoch();
  project.updateDataset(groupId, datasetId, d, rebuildTree);

  QJsonObject result;
  result[QStringLiteral("groupId")] = groupId;
  result[Keys::DatasetId]           = datasetId;
  result[QStringLiteral("updated")] = true;

  appendUnknownFieldsWarning(result, params, consumed, QStringLiteral("project.dataset.update"));
  appendStaleProjectWarning(result, params, preEpoch);
  attachProjectEpoch(result);

  if (!d.transformCode.isEmpty() && d.transformLanguage != -1
      && d.transformLanguage != SerialStudio::Expression) {
    const auto warning = detectLanguageMismatch(d.transformCode, d.transformLanguage);
    if (!warning.isEmpty())
      result[QStringLiteral("warning")] = warning;
  }

  if (!d.transformCode.isEmpty() && !d.virtual_ && d.index <= 0)
    result[QStringLiteral("hint")] =
      QStringLiteral("transformCode set but virtual=false and index<=0; if this "
                     "dataset has no slot in the parser output array, set "
                     "virtual=true (next call: project.dataset.update{virtual:true}).");

  return CommandResponse::makeSuccess(id, result);
}

/**
 * @brief Patch any subset of action fields by id.
 */
API::CommandResponse API::Handlers::ProjectUpdateCommands::actionUpdate(const QString& id,
                                                                        const QJsonObject& params)
{
  if (!params.contains(QStringLiteral("actionId")))
    return CommandResponse::makeMissingParam(id, "actionId");

  const int actionId  = params.value(QStringLiteral("actionId")).toInt();
  auto& project       = DataModel::pipelineModules().projectModel;
  const auto& actions = project.actions();
  if (actionId < 0 || static_cast<size_t>(actionId) >= actions.size())
    return CommandResponse::makeError(
      id, ErrorCode::InvalidParam, QStringLiteral("Action id not found: %1").arg(actionId));

  DataModel::Action a = actions[actionId];
  bool rebuildTree    = false;
  QSet<QString> consumed{QStringLiteral("actionId")};
  const auto identityKeyCount = consumed.size();

  const auto take = [&](const QString& key) {
    return takeParam(params, consumed, key);
  };

  if (take(QStringLiteral("title"))) {
    a.title     = params.value(QStringLiteral("title")).toString();
    rebuildTree = true;
  }
  if (take(QStringLiteral("icon"))) {
    a.icon      = params.value(QStringLiteral("icon")).toString();
    rebuildTree = true;
  }
  if (take(QStringLiteral("txData")))
    a.txData = params.value(QStringLiteral("txData")).toString();

  if (take(QStringLiteral("eolSequence")))
    a.eolSequence = params.value(QStringLiteral("eolSequence")).toString();

  if (take(QStringLiteral("timerMode")))
    a.timerMode =
      static_cast<DataModel::TimerMode>(params.value(QStringLiteral("timerMode")).toInt());

  if (take(QStringLiteral("timerIntervalMs")))
    a.timerIntervalMs = params.value(QStringLiteral("timerIntervalMs")).toInt();

  if (take(QStringLiteral("repeatCount")))
    a.repeatCount = params.value(QStringLiteral("repeatCount")).toInt();

  if (take(Keys::SourceId))
    a.sourceId = params.value(Keys::SourceId).toInt();

  if (take(QStringLiteral("txEncoding")))
    a.txEncoding = params.value(QStringLiteral("txEncoding")).toInt();

  if (take(QStringLiteral("binaryData")))
    a.binaryData = params.value(QStringLiteral("binaryData")).toBool();

  if (take(QStringLiteral("autoExecuteOnConnect")))
    a.autoExecuteOnConnect = params.value(QStringLiteral("autoExecuteOnConnect")).toBool();

  if (take(QStringLiteral("checksum"))) {
    const auto name = params.value(QStringLiteral("checksum")).toString();
    if (!name.isEmpty() && !IO::availableChecksums().contains(name))
      return CommandResponse::makeError(
        id,
        ErrorCode::InvalidParam,
        QStringLiteral("Unknown checksum '%1'; valid names: %2")
          .arg(name, IO::availableChecksums().join(QStringLiteral(", "))));

    a.checksum = name;
  }

  if (consumed.size() > identityKeyCount)
    rebuildTree = true;

  project.updateAction(actionId, a, rebuildTree);

  QJsonObject result;
  result[QStringLiteral("actionId")] = actionId;
  result[QStringLiteral("updated")]  = true;
  appendUnknownFieldsWarning(result, params, consumed, QStringLiteral("project.action.update"));
  return CommandResponse::makeSuccess(id, result);
}

/**
 * @brief Patch any subset of output-widget fields by groupId + widgetId.
 */
API::CommandResponse API::Handlers::ProjectUpdateCommands::outputWidgetUpdate(
  const QString& id, const QJsonObject& params)
{
  if (!params.contains(QStringLiteral("groupId")))
    return CommandResponse::makeMissingParam(id, "groupId");

  if (!params.contains(QStringLiteral("widgetId")))
    return CommandResponse::makeMissingParam(id, "widgetId");

  if (joystickPatchRefused(params))
    return CommandResponse::makeError(
      id,
      ErrorCode::InvalidParam,
      QStringLiteral("joystick names an input, layout or control this version does not know; "
                     "nothing was changed"));

  const int groupId  = params.value(QStringLiteral("groupId")).toInt();
  const int widgetId = params.value(QStringLiteral("widgetId")).toInt();
  auto& project      = DataModel::pipelineModules().projectModel;
  const auto& groups = project.groups();
  if (groupId < 0 || static_cast<size_t>(groupId) >= groups.size())
    return CommandResponse::makeError(
      id, ErrorCode::InvalidParam, QStringLiteral("Group id not found: %1").arg(groupId));

  DataModel::Group g = groups[groupId];
  if (widgetId < 0 || static_cast<size_t>(widgetId) >= g.outputWidgets.size())
    return CommandResponse::makeError(id,
                                      ErrorCode::InvalidParam,
                                      QStringLiteral("Widget id not found: %1 in group %2")
                                        .arg(QString::number(widgetId), QString::number(groupId)));

  DataModel::OutputWidget& w = g.outputWidgets[widgetId];
  QSet<QString> consumed{QStringLiteral("groupId"), QStringLiteral("widgetId")};
  const auto identityKeyCount = consumed.size();

  applyOutputWidgetFields(w, params, consumed);

  const bool rebuildTree = consumed.size() > identityKeyCount;
  project.updateGroup(groupId, g, rebuildTree);

  QJsonObject result;
  result[QStringLiteral("groupId")]  = groupId;
  result[QStringLiteral("widgetId")] = widgetId;
  result[QStringLiteral("updated")]  = true;
  appendUnknownFieldsWarning(
    result, params, consumed, QStringLiteral("project.outputWidget.update"));
  return CommandResponse::makeSuccess(id, result);
}
