/*
 * Serial Studio
 * https://serial-studio.com/
 *
 * Copyright (C) 2020-2026 Alex Spataru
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

#include "DataModel/Project/ProjectPresentation.h"

#include <QInputDialog>
#include <QJSValue>
#include <QMap>
#include <QSet>

#include "AppState.h"
#include "Core/DataModel/PropertyValidators.h"
#include "Core/SerialStudio.h"
#include "DataModel/Project/ProjectEntities.h"
#include "DataModel/Project/ProjectTables.h"
#include "DataModel/ProjectModel.h"
#include "DataModel/Scripting/ScriptReferenceScan.h"

namespace DataModel {

/**
 * @brief True while per-widget settings are live. Only a loaded project owns them, and a widget id
 *        is just type:groupId:datasetIndex: outside ProjectFile a QuickPlot widget reusing an id
 *        would read settings the loaded project's widget saved and it can never save back.
 */
static bool widget_settings_active()
{
  static auto& appState = AppState::instance();
  return appState.operationMode() == SerialStudio::ProjectFile;
}

/**
 * @brief Builds the widget-scoped subkey ("<type>:<uid>") used by the titles and
 *        freezeTitle maps.
 */
static QString widget_scope_key(int widgetType, int uniqueId)
{
  return QString::number(widgetType) + QLatin1Char(':') + QString::number(uniqueId);
}

/**
 * @brief Builds the widget-scoped subkey for a widget-extension slot
 * ("ext:&lt;id&gt;:&lt;uid&gt;"). Extension widgets share one enum value, so the numeric key cannot
 * address one; the package id comes from the entity's own widget string (the dashboard's
 * title-resolution key), falling back to the numeric key when the entity names no package.
 */
static QString extension_scope_key(int widgetType,
                                   int uniqueId,
                                   const std::vector<DataModel::Group>& groups)
{
  if (widgetType != static_cast<int>(SerialStudio::DashboardExtension))
    return widget_scope_key(widgetType, uniqueId);

  QString package;
  for (const auto& group : groups) {
    if (group.uniqueId == uniqueId)
      package = group.widget;

    for (const auto& dataset : group.datasets)
      if (dataset.uniqueId == uniqueId)
        package = dataset.widget;
  }

  if (package.isEmpty())
    return widget_scope_key(widgetType, uniqueId);

  return SerialStudio::persistedExtensionTypeToken(package) + QLatin1Char(':')
       + QString::number(uniqueId);
}

}  // namespace DataModel

//--------------------------------------------------------------------------------------------------
// Construction & blob access
//--------------------------------------------------------------------------------------------------

/**
 * @brief Binds the presentation store to @p model.
 */
DataModel::ProjectPresentation::ProjectPresentation(ProjectModel& model) : m_model(model) {}

/**
 * @brief Returns the raw per-widget settings blob (serializer and migrations).
 */
const QJsonObject& DataModel::ProjectPresentation::widgetSettingsBlob() const noexcept
{
  return m_widgetSettings;
}

/**
 * @brief Returns the raw display-override blob (serializer).
 */
const QJsonObject& DataModel::ProjectPresentation::widgetDisplayBlob() const noexcept
{
  return m_widgetDisplay;
}

/**
 * @brief Path-keyed Project Editor tree node expansion map (persisted in the file).
 */
const QJsonObject& DataModel::ProjectPresentation::treeExpansion() const noexcept
{
  return m_treeExpansion;
}

/**
 * @brief Stable-id keyed Project Overview diagram node collapse map (persisted in the file).
 */
const QJsonObject& DataModel::ProjectPresentation::diagramCollapse() const noexcept
{
  return m_diagramCollapse;
}

/**
 * @brief Mutable settings blob for the group-renumbering and legacy-key migrations, which rewrite
 *        layout keys in place rather than through the per-widget setters.
 */
QJsonObject& DataModel::ProjectPresentation::mutableWidgetSettings() noexcept
{
  return m_widgetSettings;
}

/**
 * @brief Drops every blob (document reset).
 */
void DataModel::ProjectPresentation::resetDocument()
{
  m_widgetSettings  = QJsonObject();
  m_widgetDisplay   = QJsonObject();
  m_treeExpansion   = QJsonObject();
  m_diagramCollapse = QJsonObject();
}

/**
 * @brief Drops the per-widget settings blob only; returns whether anything was discarded.
 */
bool DataModel::ProjectPresentation::clearWidgetSettings()
{
  if (m_widgetSettings.isEmpty())
    return false;

  m_widgetSettings = QJsonObject();
  return true;
}

/**
 * @brief Installs the four blobs straight from a parsed project document.
 */
void DataModel::ProjectPresentation::loadBlobs(const QJsonObject& widgetSettings,
                                               const QJsonObject& widgetDisplay,
                                               const QJsonObject& treeExpansion,
                                               const QJsonObject& diagramCollapse)
{
  m_widgetSettings  = widgetSettings;
  m_widgetDisplay   = widgetDisplay;
  m_treeExpansion   = treeExpansion;
  m_diagramCollapse = diagramCollapse;
}

//--------------------------------------------------------------------------------------------------
// Dashboard tab and layouts
//--------------------------------------------------------------------------------------------------

/**
 * @brief Returns the active group ID for the dashboard tab bar, or -1.
 */
int DataModel::ProjectPresentation::activeGroupId() const
{
  return m_widgetSettings.value(Keys::kActiveGroupSubKey).toInt(-1);
}

/**
 * @brief Stages the active dashboard tab group ID.
 */
void DataModel::ProjectPresentation::setActiveGroupId(const int groupId)
{
  static auto& appState = AppState::instance();
  if (appState.operationMode() != SerialStudio::ProjectFile)
    return;

  const int current = m_widgetSettings.value(Keys::kActiveGroupSubKey).toInt(-1);
  if (current == groupId)
    return;

  if (groupId >= 0)
    m_widgetSettings.insert(Keys::kActiveGroupSubKey, groupId);
  else
    m_widgetSettings.remove(Keys::kActiveGroupSubKey);

  m_model.setModified(true);
  Q_EMIT m_model.activeGroupIdChanged();
  Q_EMIT m_model.widgetSettingsChanged();
}

/**
 * @brief Returns the persisted layout for the given group ID.
 */
QJsonObject DataModel::ProjectPresentation::groupLayout(int groupId) const
{
  return m_widgetSettings.value(Keys::layoutKey(groupId)).toObject().value("data").toObject();
}

/**
 * @brief Returns the persisted layout for the given group within a window scope. A scope that
 *        never saved the group (an external window opened on a workspace the main window laid
 *        out by hand) inherits the main window's layout, so the workspace does not come back
 *        auto-tiled there; the window's first save then diverges under its own key.
 */
QJsonObject DataModel::ProjectPresentation::groupLayout(const QString& scope, int groupId) const
{
  const auto entry = m_widgetSettings.value(Keys::layoutKey(scope, groupId)).toObject();
  if (scope.isEmpty() || entry.contains(QStringLiteral("data")))
    return entry.value(QStringLiteral("data")).toObject();

  return groupLayout(groupId);
}

/**
 * @brief Returns the auto-layout pattern and split ratio stored for a group or workspace, as
 *        "pattern" and "ratio". These live beside the manual geometry under the same layout
 *        key, which keeps the choice out of the workspace list; a window scope without a
 *        choice of its own takes the main window's, like groupLayout().
 */
QJsonObject DataModel::ProjectPresentation::layoutChoice(const QString& scope, int groupId) const
{
  auto entry = m_widgetSettings.value(Keys::layoutKey(scope, groupId)).toObject();
  if (!scope.isEmpty() && !entry.contains(QStringLiteral("pattern")))
    entry = m_widgetSettings.value(Keys::layoutKey(groupId)).toObject();

  QJsonObject out;
  out.insert(QStringLiteral("pattern"), entry.value(QStringLiteral("pattern")).toString());
  out.insert(QStringLiteral("ratio"), entry.value(QStringLiteral("ratio")).toInt(8));
  return out;
}

/**
 * @brief Stores the auto-layout pattern and split ratio for a group or workspace. Writes the
 *        two sub-keys separately so the manual geometry sitting under "data" is untouched.
 */
void DataModel::ProjectPresentation::setLayoutChoice(const QString& scope,
                                                     int groupId,
                                                     const QString& pattern,
                                                     int ratio)
{
  const auto key = Keys::layoutKey(scope, groupId);
  saveWidgetSetting(key, QStringLiteral("pattern"), pattern.trimmed().toLower());
  saveWidgetSetting(key, QStringLiteral("ratio"), qBound(1, ratio, 15));
}

/**
 * @brief Stages the widget layout for a specific group.
 */
void DataModel::ProjectPresentation::setGroupLayout(const int groupId, const QJsonObject& layout)
{
  static auto& appState = AppState::instance();
  if (appState.operationMode() != SerialStudio::ProjectFile)
    return;

  QJsonObject entry;
  entry[QStringLiteral("data")] = layout;
  m_widgetSettings.insert(Keys::layoutKey(groupId), entry);

  m_model.setModified(true);
  Q_EMIT m_model.widgetSettingsChanged();
}

/**
 * @brief Returns the persisted external-window records (workspace, geometry, state).
 */
QJsonArray DataModel::ProjectPresentation::externalWindows() const
{
  return m_widgetSettings.value(Keys::kDashboardWindowsSubKey).toArray();
}

/**
 * @brief Persists the external dashboard windows and prunes layouts of closed windows.
 */
void DataModel::ProjectPresentation::setExternalWindows(const QJsonArray& windows)
{
  static auto& appState = AppState::instance();
  if (appState.operationMode() != SerialStudio::ProjectFile)
    return;

  if (m_widgetSettings.value(Keys::kDashboardWindowsSubKey).toArray() == windows)
    return;

  QSet<QString> liveScopes;
  for (const auto& value : windows) {
    const auto id = value.toObject().value(QStringLiteral("id")).toString();
    if (!id.isEmpty())
      liveScopes.insert(id);
  }

  const auto keys = m_widgetSettings.keys();
  for (const auto& key : keys) {
    const auto parts = key.split(QLatin1Char(':'));
    if (parts.size() == 3 && parts.first() == QLatin1String("layout")
        && !liveScopes.contains(parts.at(1)))
      m_widgetSettings.remove(key);
  }

  if (windows.isEmpty())
    m_widgetSettings.remove(Keys::kDashboardWindowsSubKey);
  else
    m_widgetSettings.insert(Keys::kDashboardWindowsSubKey, windows);

  m_model.setModified(true);
  Q_EMIT m_model.widgetSettingsChanged();
}

//--------------------------------------------------------------------------------------------------
// Per-widget and per-plugin settings
//--------------------------------------------------------------------------------------------------

/**
 * @brief Returns the persisted settings object for the given widget.
 */
QJsonObject DataModel::ProjectPresentation::widgetSettings(const QString& widgetId) const
{
  if (!widget_settings_active())
    return QJsonObject();

  return m_widgetSettings.value(widgetId).toObject();
}

/**
 * @brief Stages a single widget setting and marks the project dirty. QML callers pass JS
 *        arrays/objects as QJSValue-wrapped variants, which QJsonValue::fromVariant silently
 *        turns into null, so they are unwrapped first.
 */
void DataModel::ProjectPresentation::saveWidgetSetting(const QString& widgetId,
                                                       const QString& key,
                                                       const QVariant& value)
{
  if (!widget_settings_active())
    return;

  auto normalized = value;
  if (normalized.userType() == qMetaTypeId<QJSValue>())
    normalized = normalized.value<QJSValue>().toVariant();

  auto obj            = m_widgetSettings.value(widgetId).toObject();
  const auto newValue = QJsonValue::fromVariant(normalized);
  if (obj.value(key) == newValue)
    return;

  obj.insert(key, newValue);
  m_widgetSettings.insert(widgetId, obj);

  m_model.setModified(true);
  Q_EMIT m_model.widgetSettingsChanged();
}

/**
 * @brief Returns the persisted state object for the given plugin.
 */
QJsonObject DataModel::ProjectPresentation::pluginState(const QString& pluginId) const
{
  return m_widgetSettings.value(QStringLiteral("plugin:") + pluginId).toObject();
}

/**
 * @brief Stages a plugin's state in the project and marks it dirty.
 */
void DataModel::ProjectPresentation::savePluginState(const QString& pluginId,
                                                     const QJsonObject& state)
{
  if (!widget_settings_active())
    return;

  const auto key = QStringLiteral("plugin:") + pluginId;
  if (m_widgetSettings.value(key).toObject() == state)
    return;

  m_widgetSettings.insert(key, state);
  m_model.setModified(true);
  Q_EMIT m_model.widgetSettingsChanged();
}

//--------------------------------------------------------------------------------------------------
// Display-title and freeze-title overrides
//--------------------------------------------------------------------------------------------------

/**
 * @brief Returns the entity-level display-title override for the given unique ID (empty =
 *        no entity-level override; widget-level entries may still exist).
 */
QString DataModel::ProjectPresentation::displayTitle(int uniqueId) const
{
  const auto titles = m_widgetDisplay.value(Keys::Titles).toObject();
  return titles.value(QString::number(uniqueId)).toString();
}

/**
 * @brief Returns the widget-level display-title override for (widgetType, uniqueId); this
 *        scope wins over the entity-level override during resolution.
 */
QString DataModel::ProjectPresentation::widgetDisplayTitle(int widgetType, int uniqueId) const
{
  const auto titles = m_widgetDisplay.value(Keys::Titles).toObject();
  return titles.value(extension_scope_key(widgetType, uniqueId, m_model.groups())).toString();
}

/**
 * @brief Returns the freeze-title mode ("bar", "painted", "both" or "hidden") for the given
 *        widget; unset widgets resolve to "painted" for title-painting instruments, "bar"
 *        otherwise. Only "hidden" is exclusive: "both" shows the panel header and the face title.
 */
QString DataModel::ProjectPresentation::freezeTitleMode(int widgetType, int uniqueId) const
{
  const auto modes = m_widgetDisplay.value(Keys::FreezeTitle).toObject();
  const auto mode =
    modes.value(extension_scope_key(widgetType, uniqueId, m_model.groups())).toString();
  if (!mode.isEmpty())
    return mode;

  const auto widget = static_cast<SerialStudio::DashboardWidget>(widgetType);
  return SerialStudio::dashboardWidgetPaintsTitle(widget) ? QStringLiteral("painted")
                                                          : QStringLiteral("bar");
}

/**
 * @brief Returns the full display-title override map (uniqueId -> title).
 */
QJsonObject DataModel::ProjectPresentation::displayTitles() const
{
  return m_widgetDisplay.value(Keys::Titles).toObject();
}

/**
 * @brief Stages one titles-map entry under @p key; an empty title removes the entry.
 *        Display-only: canonical dataset/group titles are never touched.
 */
void DataModel::ProjectPresentation::stageDisplayTitle(const QString& key, const QString& title)
{
  static auto& appState = AppState::instance();
  if (appState.operationMode() != SerialStudio::ProjectFile)
    return;

  auto titles    = m_widgetDisplay.value(Keys::Titles).toObject();
  const auto old = titles.value(key).toString();
  if (old == title)
    return;

  if (title.isEmpty())
    titles.remove(key);
  else
    titles.insert(key, title);

  if (titles.isEmpty())
    m_widgetDisplay.remove(Keys::Titles);
  else
    m_widgetDisplay.insert(Keys::Titles, titles);

  m_model.setModified(true);
  Q_EMIT m_model.widgetDisplayChanged();
}

/**
 * @brief Stages an entity-level display-title override (every widget of the dataset/group
 *        with the given unique ID); an empty title removes the entry.
 */
void DataModel::ProjectPresentation::setDisplayTitle(int uniqueId, const QString& title)
{
  stageDisplayTitle(QString::number(uniqueId), title);
}

/**
 * @brief Stages a widget-level display-title override for (widgetType, uniqueId); wins over
 *        the entity-level entry, an empty title removes it.
 */
void DataModel::ProjectPresentation::setWidgetDisplayTitle(int widgetType,
                                                           int uniqueId,
                                                           const QString& title)
{
  stageDisplayTitle(extension_scope_key(widgetType, uniqueId, m_model.groups()), title);
}

/**
 * @brief Stages the freeze-title mode ("bar", "painted" or "hidden") for the given widget;
 *        "painted" is only valid for title-painting instruments, and writing a widget's
 *        per-type default removes the stored entry instead of recording it.
 */
void DataModel::ProjectPresentation::setFreezeTitleMode(int widgetType,
                                                        int uniqueId,
                                                        const QString& mode)
{
  static auto& appState = AppState::instance();
  if (appState.operationMode() != SerialStudio::ProjectFile)
    return;

  const auto widget   = static_cast<SerialStudio::DashboardWidget>(widgetType);
  const bool paints   = SerialStudio::dashboardWidgetPaintsTitle(widget);
  const bool showFace = (mode == QLatin1String("painted") || mode == QLatin1String("both"));
  if (mode != QLatin1String("bar") && mode != QLatin1String("hidden") && !(showFace && paints))
    return;

  const auto fallback = paints ? QLatin1String("painted") : QLatin1String("bar");
  const auto key      = extension_scope_key(widgetType, uniqueId, m_model.groups());
  auto modes          = m_widgetDisplay.value(Keys::FreezeTitle).toObject();
  const auto old      = modes.value(key).toString();
  const auto now      = (mode == fallback) ? QString() : mode;
  if (old == now)
    return;

  if (now.isEmpty())
    modes.remove(key);
  else
    modes.insert(key, now);

  if (modes.isEmpty())
    m_widgetDisplay.remove(Keys::FreezeTitle);
  else
    m_widgetDisplay.insert(Keys::FreezeTitle, modes);

  m_model.setModified(true);
  Q_EMIT m_model.widgetDisplayChanged();
}

/**
 * @brief Prompts for a widget display title and stages it as a widget-level override;
 *        clearing the field restores the entity-level or canonical title.
 */
void DataModel::ProjectPresentation::promptRenameWidget(int widgetType,
                                                        int uniqueId,
                                                        const QString& currentTitle)
{
  if (widgetType < 0 || uniqueId < 0)
    return;

  bool ok = false;
  const QString name =
    QInputDialog::getText(nullptr,
                          ProjectModel::tr("Rename Widget"),
                          ProjectModel::tr("Display title (empty restores the original):"),
                          QLineEdit::Normal,
                          currentTitle,
                          &ok,
                          Qt::WindowStaysOnTopHint);

  if (!ok || name.trimmed() == currentTitle)
    return;

  stageDisplayTitle(extension_scope_key(widgetType, uniqueId, m_model.groups()), name.trimmed());
}

//--------------------------------------------------------------------------------------------------
// Editor view state
//--------------------------------------------------------------------------------------------------

/**
 * @brief Stores the editor tree expansion map, marking the project dirty when it changed.
 */
void DataModel::ProjectPresentation::setTreeExpansion(const QJsonObject& expansion)
{
  if (m_treeExpansion == expansion)
    return;

  m_treeExpansion = expansion;
  m_model.setModified(true);
  m_model.scheduleAutoSave();
}

/**
 * @brief Stores the editor tree expansion map a rebuild derived, without dirtying the document:
 *        a rebuild queued behind a save must not re-mark the project modified.
 */
void DataModel::ProjectPresentation::storeTreeExpansion(const QJsonObject& expansion)
{
  m_treeExpansion = expansion;
}

/**
 * @brief Stores the diagram collapse map, marking the project dirty when it changed.
 */
void DataModel::ProjectPresentation::setDiagramCollapse(const QJsonObject& state)
{
  if (m_diagramCollapse == state)
    return;

  m_diagramCollapse = state;
  Q_EMIT m_model.diagramCollapseChanged();
  m_model.setModified(true);
  m_model.scheduleAutoSave();
}

//--------------------------------------------------------------------------------------------------
// QML combo-box and diagram snapshots
//--------------------------------------------------------------------------------------------------

/**
 * @brief Maps each dataset uniqueId to its "title (group)" label, first dataset winning a shared
 *        id, sorted by uniqueId.
 */
[[nodiscard]] static QMap<int, QString> datasetLabelsByUid(const DataModel::ProjectModel& model)
{
  QMap<int, QString> labels;
  for (const auto& group : model.groups()) {
    for (const auto& dataset : group.datasets) {
      const auto uid = dataset.uniqueId;
      if (!labels.contains(uid))
        labels.insert(uid, QString("%1 (%2)").arg(dataset.title, group.title));
    }
  }

  return labels;
}

/**
 * @brief Returns "Time", "Samples", then every dataset label sorted by uniqueId.
 */
QStringList DataModel::ProjectPresentation::xDataSources() const
{
  QStringList list;
  list.append(ProjectModel::tr("Time"));
  list.append(ProjectModel::tr("Samples"));
  list.append(datasetLabelsByUid(m_model).values());
  return list;
}

/**
 * @brief Parallel to xDataSources(): the dataset uniqueId at each combo position
 *        (position 0 -> -2 "Time", 1 -> -1 "Samples", then dataset uniqueIds).
 */
QList<int> DataModel::ProjectPresentation::xDataSourceUniqueIds() const
{
  QList<int> out;
  out.append(kXAxisTime);
  out.append(kXAxisSamples);
  out.append(datasetLabelsByUid(m_model).keys());
  return out;
}

/**
 * @brief Returns "Time" plus every dataset label, sorted by uniqueId.
 */
QStringList DataModel::ProjectPresentation::yWaterfallSources() const
{
  QStringList list;
  list.append(ProjectModel::tr("Time"));
  list.append(datasetLabelsByUid(m_model).values());
  return list;
}

/**
 * @brief Parallel to yWaterfallSources(): the dataset uniqueId at each combo position
 *        (position 0 -> 0, the "Time" sentinel).
 */
QList<int> DataModel::ProjectPresentation::yWaterfallSourceUniqueIds() const
{
  QList<int> out;
  out.append(0);
  out.append(datasetLabelsByUid(m_model).keys());
  return out;
}

/**
 * @brief Returns a snapshot of all sources suitable for QML diagram consumption.
 */
QVariantList DataModel::ProjectPresentation::sourcesForDiagram() const
{
  const auto& sources = m_model.sources();

  QVariantList result;
  result.reserve(static_cast<qsizetype>(sources.size()));

  for (const auto& src : sources) {
    QVariantMap map;
    map[Keys::SourceId] = src.sourceId;
    map[Keys::BusType]  = src.busType;
    map[Keys::Title]    = src.title;
    result.append(map);
  }

  return result;
}

/**
 * @brief Returns a snapshot of all groups (with their datasets) for QML diagram consumption.
 */
QVariantList DataModel::ProjectPresentation::groupsForDiagram() const
{
  const auto& groups = m_model.groups();

  QVariantList result;
  result.reserve(static_cast<qsizetype>(groups.size()));

  for (const auto& grp : groups) {
    QVariantList datasets;
    datasets.reserve(static_cast<qsizetype>(grp.datasets.size()));

    for (const auto& ds : grp.datasets) {
      QVariantMap dsMap;
      dsMap[Keys::DatasetId]                = ds.datasetId;
      dsMap[Keys::Title]                    = ds.title;
      dsMap[Keys::Units]                    = ds.units;
      dsMap[Keys::Widget]                   = ds.widget;
      dsMap[QStringLiteral("hasTransform")] = !ds.transformCode.trimmed().isEmpty();
      dsMap[QStringLiteral("hasFilter")]    = !ds.filter.trimmed().isEmpty();
      datasets.append(dsMap);
    }

    QVariantMap map;
    map[Keys::GroupId] = grp.groupId;
    QVariantList outputWidgets;
    outputWidgets.reserve(static_cast<qsizetype>(grp.outputWidgets.size()));
    for (const auto& ow : grp.outputWidgets) {
      QVariantMap owMap;
      owMap[Keys::SourceId]   = ow.sourceId;
      owMap[Keys::Title]      = ow.title;
      owMap[Keys::OutputType] = static_cast<int>(ow.type);
      outputWidgets.append(owMap);
    }

    map[Keys::SourceId]                    = grp.sourceId;
    map[Keys::Title]                       = grp.title;
    map[Keys::Widget]                      = grp.widget;
    map[Keys::GroupType]                   = static_cast<int>(grp.groupType);
    map[Keys::ParentFolderId]              = grp.parentFolderId;
    map[QStringLiteral("acceptsDatasets")] = ProjectEntities::acceptsDatasets(grp);
    map[Keys::Datasets]                    = datasets;
    map[Keys::OutputWidgets]               = outputWidgets;
    result.append(map);
  }

  return result;
}

/**
 * @brief Returns a snapshot of all actions suitable for QML diagram consumption.
 */
QVariantList DataModel::ProjectPresentation::actionsForDiagram() const
{
  const auto& actions = m_model.actions();

  QVariantList result;
  result.reserve(static_cast<qsizetype>(actions.size()));

  for (const auto& act : actions) {
    QVariantMap map;
    map[Keys::ActionId] = act.actionId;
    map[Keys::SourceId] = act.sourceId;
    map[Keys::Title]    = act.title;
    map[Keys::Icon]     = DataModel::PropertyHooks::resolveActionIcon(act.icon);
    result.append(map);
  }

  return result;
}

/**
 * @brief Returns a snapshot of project data tables (name + register count) for the diagram.
 */
QVariantList DataModel::ProjectPresentation::tablesForDiagram() const
{
  const auto& tables = m_model.tables();

  QVariantList result;
  result.reserve(static_cast<qsizetype>(tables.size()));

  for (const auto& tbl : tables) {
    QVariantMap map;
    map[Keys::Name]                      = tbl.name;
    map[QStringLiteral("path")]          = m_model.m_tables.tablePathFor(tbl);
    map[Keys::ParentFolderId]            = tbl.parentFolderId;
    map[QStringLiteral("registerCount")] = static_cast<int>(tbl.registers.size());
    result.append(map);
  }

  return result;
}

//--------------------------------------------------------------------------------------------------
// Diagram links (spec 0134)
//--------------------------------------------------------------------------------------------------

/**
 * @brief Scans @p code for literal table and dataset names. A language of JavaScript or Lua
 *        picks that comment syntax; any other value scans both ways and merges, since a
 *        display link from a commented-out call costs less than a missing one.
 */
[[nodiscard]] static DataModel::ScriptReferenceScan::References scanScript(const QString& code,
                                                                           const int language)
{
  namespace Scan = DataModel::ScriptReferenceScan;
  if (language == SerialStudio::JavaScript || language == SerialStudio::Lua)
    return Scan::scan(code, language == SerialStudio::Lua);

  auto refs      = Scan::scan(code, false);
  const auto lua = Scan::scan(code, true);
  for (const auto& table : lua.tables)
    if (!refs.tables.contains(table))
      refs.tables.append(table);

  for (const auto& alias : lua.datasetAliases)
    if (!refs.datasetAliases.contains(alias))
      refs.datasetAliases.append(alias);

  for (const int id : lua.datasetIds)
    if (!refs.datasetIds.contains(id))
      refs.datasetIds.append(id);

  return refs;
}

/**
 * @brief Appends one link record; the keys are the overview diagram's node keys.
 */
static void appendLink(QVariantList& links,
                       const QString& kind,
                       const QString& from,
                       const QString& to)
{
  QVariantMap link;
  link[QStringLiteral("kind")] = kind;
  link[QStringLiteral("from")] = from;
  link[QStringLiteral("to")]   = to;
  links.append(link);
}

/**
 * @brief Appends a table link to @p reader for each existing table @p refs names.
 */
static void appendTableLinks(QVariantList& links,
                             const DataModel::ScriptReferenceScan::References& refs,
                             const QSet<QString>& tables,
                             const QString& reader)
{
  for (const auto& table : refs.tables)
    if (tables.contains(table))
      appendLink(links, QStringLiteral("table"), QStringLiteral("tbl:") + table, reader);
}

/**
 * @brief Builds the diagram node key of a dataset's pill ("ds") or transform block ("tx").
 */
[[nodiscard]] static QString datasetNodeKey(const QLatin1StringView prefix,
                                            const DataModel::Group& group,
                                            const DataModel::Dataset& dataset)
{
  return prefix + QLatin1Char(':') + QString::number(group.groupId) + QLatin1Char(':')
       + QString::number(dataset.datasetId);
}

/**
 * @brief Appends the links of one dataset transform: the tables it names and the datasets it
 *        reads by unique id or alias.
 */
static void appendTransformLinks(QVariantList& links,
                                 const DataModel::Group& group,
                                 const DataModel::Dataset& dataset,
                                 const QSet<QString>& tables,
                                 const QHash<int, QString>& pillByUid,
                                 const QHash<QString, QString>& pillByAlias)
{
  if (dataset.transformCode.trimmed().isEmpty())
    return;

  const auto reader = datasetNodeKey(QLatin1StringView("tx"), group, dataset);
  const auto refs   = scanScript(dataset.transformCode, dataset.transformLanguage);
  appendTableLinks(links, refs, tables, reader);

  QStringList inputs;
  for (const int uid : refs.datasetIds)
    inputs.append(pillByUid.value(uid));

  for (const auto& alias : refs.datasetAliases)
    inputs.append(pillByAlias.value(alias));

  for (const auto& input : std::as_const(inputs))
    if (!input.isEmpty())
      appendLink(links, QStringLiteral("dataset"), input, reader);
}

/**
 * @brief Returns the links the overview diagram draws beside the flow: a table to every script
 *        that names it, and a dataset to every transform that reads it. Derived from script
 *        text by a literal-name scan, so it is a display aid and never a dependency graph.
 */
QVariantList DataModel::ProjectPresentation::linksForDiagram() const
{
  QSet<QString> tables;
  for (const auto& table : m_model.tables())
    tables.insert(table.name);

  QHash<int, QString> pillByUid;
  QHash<QString, QString> pillByAlias;
  for (const auto& group : m_model.groups())
    for (const auto& dataset : group.datasets) {
      const auto key = datasetNodeKey(QLatin1StringView("ds"), group, dataset);
      pillByUid.insert(dataset.uniqueId, key);
      if (!dataset.alias.isEmpty())
        pillByAlias.insert(dataset.alias, key);
    }

  QVariantList links;
  for (const auto& source : m_model.sources())
    if (source.frameParserLanguage != SerialStudio::Native)
      appendTableLinks(links,
                       scanScript(source.frameParserCode, source.frameParserLanguage),
                       tables,
                       QStringLiteral("fp:%1").arg(source.sourceId));

  appendTableLinks(
    links, scanScript(m_model.controlScriptCode(), -1), tables, QStringLiteral("controlscript"));

  for (const auto& group : m_model.groups())
    for (const auto& dataset : group.datasets)
      appendTransformLinks(links, group, dataset, tables, pillByUid, pillByAlias);

  return links;
}
