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

#include "DataModel/ProjectModel.h"

#include <algorithm>
#include <QApplication>
#include <QDebug>
#include <QFileDialog>
#include <QFileInfo>
#include <QInputDialog>
#include <QJsonDocument>
#include <QTimer>

#include "AppState.h"
#include "Core/Bus/MessageBus.h"
#include "Core/Bus/Messages.h"
#include "Core/License.h"
#include "Core/ModuleConstruction.h"
#include "Core/Prompt/UserPrompt.h"
#include "Core/Services.h"
#include "Core/SSAssert.h"
#include "Core/WorkspaceManager.h"
#include "DataModel/FrameBuilder.h"
#include "DataModel/PipelineModules.h"
#include "DataModel/Project/QuickPlotProject.h"
#include "DataModel/Scripting/ControlScript.h"
#include "Misc/PasswordHash.h"

DataModel::ProjectModel* DataModel::ProjectModel::s_instance = nullptr;

//--------------------------------------------------------------------------------------------------
// Constructor/destructor & singleton instance access
//--------------------------------------------------------------------------------------------------

/**
 * @brief Constructs the ProjectModel singleton and seeds an empty project. The sub-objects are
 *        value members built before the body runs, and none of them reaches another module's
 *        instance() at construction, so the protected ctor closure stays free of the Meyers-guard
 *        recursion that shipped and crashed once (2026-07-07).
 */
DataModel::ProjectModel::ProjectModel(Core::Bus::MessageBus& bus)
  : m_bus(bus)
  , m_title("")
  , m_frameEndSequence("")
  , m_checksumAlgorithm("")
  , m_frameStartSequence("")
  , m_writerVersionAtCreation("")
  , m_hexadecimalDelimiters(false)
  , m_frameDecoder(SerialStudio::PlainText)
  , m_frameDetection(SerialStudio::EndDelimiterOnly)
  , m_pointCount(100)
  , m_plotTimeRange(10.0)
  , m_frozen(false)
  , m_changeDrivenTransforms(false)
  , m_luaFastMode(false)
  , m_joystickControlOnConnect(false)
  , m_sessionFoldRepeats(false)
  , m_sessionFloat32Samples(false)
  , m_nextUniqueId(1)
  , m_modified(false)
  , m_silentReload(false)
  , m_workspaceRegenPending(false)
  , m_filePath("")
  , m_suppressMessageBoxes(false)
  , m_passwordHash("")
  , m_locked(false)
  , m_mutationEpoch(0)
  , m_structureGeneration(0)
  , m_presentation(*this)
  , m_persistence(*this)
  , m_folders(*this)
  , m_workspaces(*this)
  , m_tables(*this)
  , m_profiles(*this)
  , m_loader(*this)
  , m_sourceOps(*this)
  , m_entities(*this)
  , m_outputWidgets(*this)
  , m_reparent(*this)
  , m_bulk(*this)
  , m_declarationWatch(*this, bus)
{
  const auto bumpEpoch = [this] {
    ++m_mutationEpoch;
  };
  connect(this, &ProjectModel::groupAdded, this, bumpEpoch);
  connect(this, &ProjectModel::groupDeleted, this, bumpEpoch);
  connect(this, &ProjectModel::datasetAdded, this, bumpEpoch);
  connect(this, &ProjectModel::datasetDeleted, this, bumpEpoch);
  connect(this, &ProjectModel::sourceAdded, this, bumpEpoch);
  connect(this, &ProjectModel::sourceDeleted, this, bumpEpoch);
  connect(this, &ProjectModel::sourceStructureChanged, this, bumpEpoch);
  connect(this, &ProjectModel::groupsChanged, this, bumpEpoch);
  connect(this, &ProjectModel::actionsChanged, this, bumpEpoch);
  connect(this, &ProjectModel::sourceChanged, this, bumpEpoch);
  connect(this, &ProjectModel::sourcesChanged, this, bumpEpoch);
  connect(this, &ProjectModel::sourceFrameParserCodeChanged, this, bumpEpoch);
  connect(this, &ProjectModel::frameDetectionChanged, this, bumpEpoch);
  connect(this, &ProjectModel::editorWorkspacesChanged, this, bumpEpoch);
  connect(this, &ProjectModel::tablesChanged, this, bumpEpoch);
  connect(this, &ProjectModel::titleChanged, this, bumpEpoch);

  const auto markDirty = [this] {
    m_persistence.setRuntimeDirty(true);
    m_persistence.scheduleAutoSave();
  };
  connect(this, &ProjectModel::groupsChanged, this, markDirty);
  connect(this, &ProjectModel::groupDataChanged, this, markDirty);
  connect(this, &ProjectModel::actionsChanged, this, markDirty);
  connect(this, &ProjectModel::sourcesChanged, this, markDirty);
  connect(this, &ProjectModel::sourceChanged, this, markDirty);
  connect(this, &ProjectModel::sourceStructureChanged, this, markDirty);
  connect(this, &ProjectModel::frameDetectionChanged, this, markDirty);
  connect(this, &ProjectModel::sourceFrameParserCodeChanged, this, markDirty);
  connect(this, &ProjectModel::tablesChanged, this, markDirty);

  connect(this, &ProjectModel::titleChanged, this, &ProjectModel::saveStatusChanged);
  connect(this, &ProjectModel::groupsChanged, this, &ProjectModel::saveStatusChanged);

  connect(this, &ProjectModel::widgetSettingsChanged, this, &ProjectModel::scheduleAutoSave);
  connect(this, &ProjectModel::widgetDisplayChanged, this, &ProjectModel::scheduleAutoSave);
  connect(this, &ProjectModel::editorWorkspacesChanged, this, &ProjectModel::scheduleAutoSave);
  connect(this, &ProjectModel::titleChanged, this, &ProjectModel::scheduleAutoSave);

  wireStructureSnapshot();

  // code-verify off
  // Must run before the groupsChanged auto-regen connect below: newJsonFile()
  // emits groupsChanged while AppState is still mid-init, so wiring first would
  // fire the regen handler against half-initialized state.
  newJsonFile();
  // code-verify on

  connect(this, &ProjectModel::groupsChanged, this, &ProjectModel::scheduleWorkspaceRegen);

  m_history.setEnabled(true);
}

/**
 * @brief Returns this session's project document, bound by the session context right after
 * adoption; a reach before that is a named fatal (spec 0039 M2, spec 0077 T66).
 */
DataModel::ProjectModel& DataModel::ProjectModel::instance()
{
  SS_ASSERT(s_instance != nullptr, Core::ModuleConstruction::reportUnavailable(staticMetaObject));
  return *s_instance;
}

//--------------------------------------------------------------------------------------------------
// Document status
//--------------------------------------------------------------------------------------------------

/**
 * @brief Returns @c true if the project configuration is sufficient to generate a valid
 *        dashboard configuration
 */
bool DataModel::ProjectModel::validateProject(const bool silent)
{
  if (m_title.isEmpty()) {
    if (!silent) {
      Core::Prompt::showMessageBox(
        tr("Project error"), tr("Project title cannot be empty!"), Core::Prompt::Warning);
    }

    return false;
  }

  if (groupCount() <= 0) {
    if (!silent) {
      Core::Prompt::showMessageBox(
        tr("Project error"), tr("You need to add at least one group!"), Core::Prompt::Warning);
    }

    return false;
  }

  const bool hasDatasetlessGroup =
    std::any_of(m_groups.begin(), m_groups.end(), [](const Group& g) {
      return g.widget == QLatin1String("image") || g.widget == QLatin1String("painter");
    });

  if (datasetCount() <= 0 && !hasDatasetlessGroup) {
    if (!silent) {
      Core::Prompt::showMessageBox(
        tr("Project error"), tr("You need to add at least one dataset!"), Core::Prompt::Warning);
    }

    return false;
  }

  return true;
}

/**
 * @brief Identifies which (if any) save prerequisite is currently missing.
 */
DataModel::ProjectModel::SaveBlocker DataModel::ProjectModel::saveBlockerCode() const
{
  if (m_title.isEmpty())
    return SaveBlocker::MissingTitle;

  if (groupCount() <= 0)
    return SaveBlocker::MissingGroup;

  const bool hasDatasetlessGroup =
    std::any_of(m_groups.begin(), m_groups.end(), [](const Group& g) {
      return g.widget == QLatin1String("image") || g.widget == QLatin1String("painter");
    });

  if (datasetCount() <= 0 && !hasDatasetlessGroup)
    return SaveBlocker::MissingDataset;

  return SaveBlocker::None;
}

/**
 * @brief Returns a short, HIG-style heading describing the current save blocker.
 */
QString DataModel::ProjectModel::saveBlockerTitle() const
{
  switch (saveBlockerCode()) {
    case SaveBlocker::None:
      return QString();
    case SaveBlocker::MissingTitle:
      return tr("Your project needs a title");
    case SaveBlocker::MissingGroup:
      return tr("Add a group to get started");
    case SaveBlocker::MissingDataset:
      return tr("Add a dataset to a group");
  }
  return QString();
}

/**
 * @brief Returns one or two sentences of HIG-style guidance on how to fix the blocker.
 */
QString DataModel::ProjectModel::saveBlockerDetail() const
{
  switch (saveBlockerCode()) {
    case SaveBlocker::None:
      return QString();
    case SaveBlocker::MissingTitle:
      return tr("Open the Project view at the top of the tree and enter "
                "a name. You can rename the project at any time.");
    case SaveBlocker::MissingGroup:
      return tr("Groups organize datasets into dashboard widgets. Use the "
                "Group button in the toolbar above to create one, then add "
                "datasets to it.");
    case SaveBlocker::MissingDataset:
      return tr("Datasets are the values that appear on the dashboard. "
                "Select a group in the tree and use the Dataset button in "
                "the toolbar to add one.");
  }
  return QString();
}

//--------------------------------------------------------------------------------------------------
// Project lock: UX read-only flag (plain MD5, not crypto)
//--------------------------------------------------------------------------------------------------

/**
 * @brief Prompts for a password, hashes it, and locks the editor.
 */
void DataModel::ProjectModel::lockProject()
{
  bool ok          = false;
  const auto first = QInputDialog::getText(nullptr,
                                           tr("Lock Project"),
                                           tr("Choose a password to lock the project:"),
                                           QLineEdit::Password,
                                           QString(),
                                           &ok,
                                           Qt::WindowStaysOnTopHint);
  if (!ok || first.isEmpty())
    return;

  const auto second = QInputDialog::getText(nullptr,
                                            tr("Lock Project"),
                                            tr("Confirm the password:"),
                                            QLineEdit::Password,
                                            QString(),
                                            &ok,
                                            Qt::WindowStaysOnTopHint);

  if (first != second || !ok) {
    QTimer::singleShot(0, this, [] {
      Core::Prompt::showMessageBox(
        tr("Passwords do not match"),
        tr("The two passwords you entered do not match. The project was not locked."),
        Core::Prompt::Warning);
    });
    return;
  }

  m_passwordHash = Misc::PasswordHash::hashPassword(first);

  if (!m_locked) {
    m_locked = true;
    Q_EMIT lockedChanged();
  }

  m_history.clear();
  Q_EMIT projectHistoryChanged();

  if (validateProject(true)) {
    setModified(true);
    (void)saveJsonFile(false);
  }
}

/**
 * @brief Prompts for the password, verifies it, and clears the lock on success.
 */
void DataModel::ProjectModel::unlockProject()
{
  if (m_passwordHash.isEmpty()) {
    if (m_locked) {
      m_locked = false;
      Q_EMIT lockedChanged();
    }
    return;
  }

  bool ok        = false;
  const auto pwd = QInputDialog::getText(nullptr,
                                         tr("Unlock Project"),
                                         tr("Enter the project password:"),
                                         QLineEdit::Password,
                                         QString(),
                                         &ok,
                                         Qt::WindowStaysOnTopHint);
  if (!ok)
    return;

  if (!Misc::PasswordHash::verifyPassword(pwd, m_passwordHash)) {
    QTimer::singleShot(0, this, [] {
      Core::Prompt::showMessageBox(
        tr("Incorrect password"),
        tr("The password you entered does not match the one stored in the project file."),
        Core::Prompt::Warning);
    });
    return;
  }

  m_passwordHash.clear();

  if (m_locked) {
    m_locked = false;
    Q_EMIT lockedChanged();
  }

  m_history.clear();
  Q_EMIT projectHistoryChanged();

  if (validateProject(true)) {
    setModified(true);
    (void)saveJsonFile(false);
  }
}

//--------------------------------------------------------------------------------------------------
// Undo/redo history
//--------------------------------------------------------------------------------------------------

/**
 * @brief Reverts the most recent project-document step; the position moves only after the
 *        snapshot applied cleanly, so a failed apply leaves history consistent.
 */
bool DataModel::ProjectModel::undo()
{
  if (!m_history.canUndo() || m_history.applying())
    return false;

  const auto current = QJsonDocument(serializeToJson()).toJson(QJsonDocument::Compact);
  const auto state   = m_history.peekUndoState();
  if (!m_loader.applyHistorySnapshot(state)) {
    qWarning() << "[ProjectModel] Undo failed to apply the stored snapshot";
    return false;
  }

  m_history.confirmUndo(current);
  setModified(!m_history.isAtSavePoint());
  Q_EMIT projectHistoryChanged();
  return true;
}

/**
 * @brief Replays the most recently undone project-document step; position moves only on a
 *        clean apply.
 */
bool DataModel::ProjectModel::redo()
{
  if (!m_history.canRedo() || m_history.applying())
    return false;

  const auto state = m_history.peekRedoState();
  if (!m_loader.applyHistorySnapshot(state)) {
    qWarning() << "[ProjectModel] Redo failed to apply the stored snapshot";
    return false;
  }

  m_history.confirmRedo();
  setModified(!m_history.isAtSavePoint());
  Q_EMIT projectHistoryChanged();
  return true;
}

//--------------------------------------------------------------------------------------------------
// Quick Plot conversion
//--------------------------------------------------------------------------------------------------

/**
 * @brief Saves the running Quick Plot session as a project (spec 0100 R8). The live structure is
 *        copied off the pipeline thread in one command-rate blocking hop and paired with the
 *        active device's retained settings while the link is still up; the user then picks
 *        where to save, and only an accepted path disconnects and adopts the project.
 */
bool DataModel::ProjectModel::saveQuickPlotAsProject()
{
  auto& modules = DataModel::pipelineModules();
  if (modules.appState.operationMode() != SerialStudio::QuickPlot || !m_persistence.askSave())
    return false;

  LineFormat format;
  Source declaredSource;
  QString declaredTitle;
  std::vector<Group> groups;
  auto& frameBuilder = modules.frameBuilder;
  frameBuilder.invokeOnBuilderThreadBlocking([&] {
    const auto& frame = frameBuilder.quickPlotFrame();
    groups            = frame.groups;
    format            = frameBuilder.quickPlotFormat();
    if (frameBuilder.quickPlotDeclared()) {
      declaredTitle = frame.title;
      if (!frame.sources.empty())
        declaredSource = frame.sources.front();
    }
  });
  if (groups.empty())
    return false;

  const auto driver   = m_bus.latest<Core::Bus::ActiveUiDriverSettings>();
  const int busType   = driver ? driver->busType : static_cast<int>(SerialStudio::BusType::UART);
  const auto settings = driver ? driver->settings : QJsonObject();
  const auto project =
    QuickPlotProject::build(groups, busType, settings, format, declaredTitle, declaredSource);
  if (project.isEmpty())
    return false;

  auto* dialog = new QFileDialog(qApp->activeWindow(),
                                 tr("Save Quick Plot as Project"),
                                 jsonProjectsPath() + "/" + tr("Quick Plot Project") + ".ssproj",
                                 tr("Serial Studio Project Files (*.ssproj)"));
  dialog->setAcceptMode(QFileDialog::AcceptSave);
  dialog->setFileMode(QFileDialog::AnyFile);
  dialog->setAttribute(Qt::WA_DeleteOnClose);
  connect(dialog, &QFileDialog::fileSelected, this, [this, project](const QString& path) {
    if (path.isEmpty())
      return;

    QMetaObject::invokeMethod(
      this, [this, project, path] { adoptQuickPlotProject(project, path); }, Qt::QueuedConnection);
  });

  dialog->open();
  return true;
}

/**
 * @brief Finishes Save as Project once a path is chosen: drops the live link (the bus request is
 *        delivered directly, so the link is down on return), switches to Project File mode, then
 *        loads the generated project so workspaces and framing derive in that mode, and writes it
 *        through the normal save path. Nothing reconnects; the user connects when ready.
 */
void DataModel::ProjectModel::adoptQuickPlotProject(const QJsonObject& generated,
                                                    const QString& path)
{
  QJsonObject project = generated;
  QString finalPath   = path;
  if (!finalPath.endsWith(QStringLiteral(".ssproj"), Qt::CaseInsensitive))
    finalPath += QStringLiteral(".ssproj");

  const auto title = QFileInfo(finalPath).completeBaseName();
  if (!title.isEmpty())
    project[Keys::Title] = title;

  m_bus.publish<Core::Bus::DisconnectRequested>(0);
  DataModel::pipelineModules().appState.setOperationMode(SerialStudio::ProjectFile);
  if (!m_loader.loadGeneratedProject(QJsonDocument(project)))
    return;

  m_filePath = finalPath;
  if (m_persistence.finalizeProjectSave())
    Q_EMIT quickPlotProjectSaved();
}

//--------------------------------------------------------------------------------------------------
// Document information
//--------------------------------------------------------------------------------------------------

/**
 * @brief Returns the project filename, or "New Project" when none is loaded.
 */
QString DataModel::ProjectModel::jsonFileName() const
{
  if (!m_filePath.isEmpty())
    return QFileInfo(m_filePath).fileName();

  return tr("New Project");
}

/**
 * @brief Returns the workspace folder used for project files.
 */
QString DataModel::ProjectModel::jsonProjectsPath() const
{
  auto& workspaceManager = Core::services().workspaceManager;
  return workspaceManager.path("Projects");
}

/**
 * @brief Resolves a Group.uniqueId to its current positional groupId; returns -1 if absent.
 */
int DataModel::ProjectModel::groupIdForUniqueId(int uniqueId) const
{
  if (uniqueId < 0)
    return -1;

  for (const auto& group : m_groups)
    if (group.uniqueId == uniqueId)
      return group.groupId;

  return -1;
}

/**
 * @brief Resolves a positional groupId to its Group.uniqueId; returns -1 if out of range.
 */
int DataModel::ProjectModel::groupUniqueIdForGroupId(int groupId) const
{
  if (groupId < 0 || static_cast<size_t>(groupId) >= m_groups.size())
    return -1;

  return m_groups[static_cast<size_t>(groupId)].uniqueId;
}

/**
 * @brief Returns the frame parser source code from source 0.
 */
QString DataModel::ProjectModel::frameParserCode() const
{
  if (m_sources.empty())
    return QString();

  return m_sources[0].frameParserCode;
}

/**
 * @brief Returns the scripting language for the global frame parser (source 0).
 */
int DataModel::ProjectModel::frameParserLanguage() const
{
  if (m_sources.empty())
    return 0;

  return m_sources[0].frameParserLanguage;
}

/**
 * @brief Returns the scripting language for the source, or source 0's.
 */
int DataModel::ProjectModel::frameParserLanguage(int sourceId) const
{
  for (const auto& src : m_sources)
    if (src.sourceId == sourceId)
      return src.frameParserLanguage;

  return frameParserLanguage();
}

/**
 * @brief Returns the native parser template id for the global frame parser (source 0).
 */
QString DataModel::ProjectModel::frameParserTemplate() const
{
  if (m_sources.empty())
    return QString();

  return m_sources[0].frameParserTemplate;
}

/**
 * @brief Returns the native parser template id for the source, or source 0's.
 */
QString DataModel::ProjectModel::frameParserTemplate(int sourceId) const
{
  for (const auto& src : m_sources)
    if (src.sourceId == sourceId)
      return src.frameParserTemplate;

  return frameParserTemplate();
}

/**
 * @brief Returns the native parser template params for the global frame parser (source 0).
 */
QJsonObject DataModel::ProjectModel::frameParserParams() const
{
  if (m_sources.empty())
    return QJsonObject();

  return m_sources[0].frameParserParams;
}

/**
 * @brief Returns the native parser template params for the source, or source 0's.
 */
QJsonObject DataModel::ProjectModel::frameParserParams(int sourceId) const
{
  for (const auto& src : m_sources)
    if (src.sourceId == sourceId)
      return src.frameParserParams;

  return frameParserParams();
}

/**
 * @brief Returns the total number of datasets across all groups.
 */
int DataModel::ProjectModel::datasetCount() const
{
  int count = 0;
  for (const auto& group : m_groups)
    count += static_cast<int>(group.datasets.size());

  return count;
}

//--------------------------------------------------------------------------------------------------
// Sink configuration
//--------------------------------------------------------------------------------------------------

/**
 * @brief Replaces the MQTT publisher configuration and marks the project as modified.
 */
void DataModel::ProjectModel::setMqttPublisher(const QJsonObject& config)
{
  if (m_mqttPublisher == config)
    return;

  const ProjectUndoScope undo_scope{*this, tr("Change MQTT Publisher")};

  m_mqttPublisher = config;
  setModified(true);
  Q_EMIT mqttPublisherChanged();
}

/**
 * @brief Replaces the InfluxDB sink configuration and marks the project as modified. The API
 *        token is never part of @p config: it stays in the machine-bound credential vault.
 */
void DataModel::ProjectModel::setInfluxSink(const QJsonObject& config)
{
  if (m_influxSink == config)
    return;

  const ProjectUndoScope undo_scope{*this, tr("Change InfluxDB Sink")};

  m_influxSink = config;
  setModified(true);
  Q_EMIT influxSinkChanged();
}

/**
 * @brief Replaces the per-project aural alert overrides (spec 0087) and marks the project as
 *        modified; the object is opaque to the model and parsed by the annunciator.
 */
void DataModel::ProjectModel::setSounds(const QJsonObject& config)
{
  if (m_sounds == config)
    return;

  const ProjectUndoScope undo_scope{*this, tr("Change Alarm Sounds")};

  m_sounds = config;
  setModified(true);
  Q_EMIT soundsChanged();
}

/**
 * @brief Notifies the sink modules that a document reset cleared their configuration, each one
 *        only when it actually had one, so a fresh document does not churn every sink.
 */
void DataModel::ProjectModel::emitSinkConfigResets(bool hadMqttPublisher,
                                                   bool hadInfluxSink,
                                                   bool hadSounds)
{
  if (hadMqttPublisher)
    Q_EMIT mqttPublisherChanged();

  if (hadInfluxSink)
    Q_EMIT influxSinkChanged();

  if (hadSounds)
    Q_EMIT soundsChanged();
}

//--------------------------------------------------------------------------------------------------
// Signal/slot setup
//--------------------------------------------------------------------------------------------------

/**
 * @brief Wires Dashboard, ConnectionManager, AppState and licensing signals to this model.
 *        The activation hook re-derives the workspace list because the auto layout bakes the
 *        Pro/fallback widget choice (Plot3D vs MultiPlot) in at build time, so a license flip
 *        after project load would otherwise leave stale fallback refs on screen.
 */
void DataModel::ProjectModel::setupExternalConnections()
{
  m_dashboardStructure = m_bus.subscribe<Core::Bus::DashboardStructureChanged>(
    this, [this](const std::shared_ptr<const Core::Bus::DashboardStructureChanged>&) {
      if (AppState::instance().operationMode() != SerialStudio::QuickPlot)
        return;

      m_workspaces.rebuildSessionWorkspaces();
      Q_EMIT activeWorkspacesChanged();
    });

  connect(&AppState::instance(), &AppState::operationModeChanged, this, [this] {
    if (AppState::instance().operationMode() != SerialStudio::ProjectFile) {
      m_workspaces.rebuildSessionWorkspaces();
      Q_EMIT activeWorkspacesChanged();
      return;
    }

    m_workspaces.enterProjectMode();
    Q_EMIT editorWorkspacesChanged();
    Q_EMIT activeWorkspacesChanged();
  });

  m_linkState = m_bus.subscribe<Core::Bus::ConnectionStateChanged>(
    this, [this](const std::shared_ptr<const Core::Bus::ConnectionStateChanged>& link) {
      if (!link->connected)
        clearTransientState();
    });

  m_licenseState = m_bus.subscribe<Core::Bus::LicenseStateChanged>(
    this, [this](const std::shared_ptr<const Core::Bus::LicenseStateChanged>&) {
      if (AppState::instance().operationMode() != SerialStudio::ProjectFile) {
        m_workspaces.rebuildSessionWorkspaces();
        Q_EMIT activeWorkspacesChanged();
        return;
      }

      if (m_workspaces.customizeWorkspaces()) {
        if (m_workspaces.mergeAutoWorkspaceUpdates()) {
          Q_EMIT editorWorkspacesChanged();
          Q_EMIT activeWorkspacesChanged();
        }

        return;
      }

      m_workspaces.regenerateAutoWorkspacesUnnotified();
      Q_EMIT editorWorkspacesChanged();
      Q_EMIT activeWorkspacesChanged();
    });

  m_source0Settings = m_bus.subscribe<Core::Bus::Source0ConnectionSettingsChanged>(
    this,
    [this](const std::shared_ptr<const Core::Bus::Source0ConnectionSettingsChanged>& message) {
      m_sourceOps.applySource0Settings(*message);
    },
    Qt::DirectConnection);
  m_capturedSettings = m_bus.subscribe<Core::Bus::SourceConnectionSettingsCaptured>(
    this,
    [this](const std::shared_ptr<const Core::Bus::SourceConnectionSettingsCaptured>& message) {
      m_sourceOps.applyCapturedSettings(message->sourceId, message->settings);
    },
    Qt::DirectConnection);
  m_loader.watchGeneratedProjectRequests();
  m_declarationWatch.setupExternalConnections();
}

/**
 * @brief Connects the model's own structure signals to the retained project snapshot (spec 0077):
 *        the device layer reads the project from it and dispatches on the change kind, so the
 *        kinds mirror the four signals it used to connect to; every other edit refreshes the data.
 */
void DataModel::ProjectModel::wireStructureSnapshot()
{
  using Snapshot = Core::Bus::ProjectStructureSnapshot;
  connect(this, &ProjectModel::sourceStructureChanged, this, [this] {
    publishStructureSnapshot(Snapshot::Structure);
  });
  connect(this, &ProjectModel::sourceChanged, this, [this](int sourceId) {
    publishStructureSnapshot(Snapshot::Source, sourceId);
  });
  connect(this, &ProjectModel::sourceStreamLaneChanged, this, [this](int sourceId) {
    publishStructureSnapshot(Snapshot::StreamLane, sourceId);
  });
  connect(this, &ProjectModel::luaFastModeChanged, this, [this] {
    publishStructureSnapshot(Snapshot::LuaFastMode);
  });

  const auto refresh = [this] {
    publishStructureSnapshot(Snapshot::Content);
  };
  connect(this, &ProjectModel::sourcesChanged, this, refresh);
  connect(this, &ProjectModel::frameDetectionChanged, this, refresh);
  connect(this, &ProjectModel::groupsChanged, this, refresh);
  connect(this, &ProjectModel::groupDataChanged, this, refresh);
  connect(this, &ProjectModel::jsonFileChanged, this, refresh);
  connect(this, &ProjectModel::modifiedChanged, this, refresh);
  connect(this, &ProjectModel::contentTouched, this, refresh);
}

/**
 * @brief Retains the project structure the libraries below read (sources, groups, the Lua mode,
 *        the frame detection, the file path and the user-table count the connect gate needs)
 *        with the kind of change that produced it.
 */
void DataModel::ProjectModel::publishStructureSnapshot(int change, int sourceId)
{
  m_bus.publishState<Core::Bus::ProjectStructureSnapshot>(m_sources,
                                                          m_groups,
                                                          m_filePath,
                                                          m_luaFastMode,
                                                          static_cast<int>(m_frameDetection),
                                                          change,
                                                          sourceId,
                                                          ++m_structureGeneration,
                                                          m_transformLibrary,
                                                          m_transformLibraryJs,
                                                          m_tables.count());
}

//--------------------------------------------------------------------------------------------------
// Document initialisation
//--------------------------------------------------------------------------------------------------

/**
 * @brief Resets all project state to factory defaults.
 */
void DataModel::ProjectModel::newJsonFile()
{
  m_groups.clear();
  m_actions.clear();
  m_sources.clear();
  m_workspaces.resetDocument();
  m_tables.clear();
  m_folders.mutableGroupFolders().clear();
  m_folders.mutableTableFolders().clear();

  const bool hadMqttPublisher = !m_mqttPublisher.isEmpty();
  const bool hadInfluxSink    = !m_influxSink.isEmpty();
  const bool hadSounds        = !m_sounds.isEmpty();
  m_mqttPublisher             = QJsonObject();
  m_influxSink                = QJsonObject();
  m_sounds                    = QJsonObject();

  const bool wasLocked = m_locked;
  m_passwordHash.clear();
  m_locked = false;

  m_frameEndSequence        = "\\n";
  m_checksumAlgorithm       = "";
  m_frameStartSequence      = "$";
  m_writerVersionAtCreation = "";
  m_hexadecimalDelimiters   = false;
  m_title                   = tr("Untitled Project");
  m_pointCount              = 100;
  m_plotTimeRange           = 10.0;
  m_frozen                  = false;
  m_changeDrivenTransforms.store(false, std::memory_order_relaxed);
  m_luaFastMode              = false;
  m_joystickControlOnConnect = false;
  m_sessionFoldRepeats       = false;
  m_sessionFloat32Samples    = false;
  m_nextUniqueId             = 1;
  m_controlScriptCode        = "";
  m_transformLibrary.clear();
  m_transformLibraryJs.clear();
  static auto& controlScript = DataModel::ControlScript::instance();
  controlScript.setCode(m_controlScriptCode);
  m_frameDecoder   = SerialStudio::PlainText;
  m_frameDetection = SerialStudio::EndDelimiterOnly;
  m_presentation.resetDocument();

  DataModel::Source defaultSource;
  defaultSource.sourceId              = 0;
  defaultSource.title                 = tr("Device A");
  defaultSource.busType               = static_cast<int>(SerialStudio::BusType::UART);
  defaultSource.frameStart            = m_frameStartSequence;
  defaultSource.frameEnd              = m_frameEndSequence;
  defaultSource.checksumAlgorithm     = m_checksumAlgorithm;
  defaultSource.frameDetection        = static_cast<int>(m_frameDetection);
  defaultSource.decoderMethod         = static_cast<int>(m_frameDecoder);
  defaultSource.hexadecimalDelimiters = m_hexadecimalDelimiters;
  ProjectSources::seedDefaultFrameParser(defaultSource);
  m_sources.push_back(defaultSource);

  m_filePath = "";
  m_persistence.watchProjectFile();

  Q_EMIT groupsChanged();
  Q_EMIT actionsChanged();
  Q_EMIT sourcesChanged();
  Q_EMIT titleChanged();
  Q_EMIT jsonFileChanged();
  Q_EMIT tablesChanged();
  Q_EMIT editorWorkspacesChanged();
  Q_EMIT activeWorkspacesChanged();
  Q_EMIT customizeWorkspacesChanged();
  Q_EMIT frameDetectionChanged();
  Q_EMIT frameParserCodeChanged();
  Q_EMIT controlScriptChanged();
  Q_EMIT pointCountChanged();
  Q_EMIT plotTimeRangeChanged();
  Q_EMIT frozenChanged();
  Q_EMIT changeDrivenTransformsChanged();
  Q_EMIT luaFastModeChanged();
  Q_EMIT joystickControlOnConnectChanged();
  Q_EMIT sessionStorageChanged();

  if (wasLocked)
    Q_EMIT lockedChanged();

  emitSinkConfigResets(hadMqttPublisher, hadInfluxSink, hadSounds);

  if (!m_silentReload)
    Q_EMIT sourceStructureChanged();

  m_history.clear();
  Q_EMIT projectHistoryChanged();
  setModified(false);
}

/**
 * @brief Queues one auto-workspace regeneration for the end of the current event-loop turn: a
 *        bulk delete emits groupsChanged per removed group and each pass rebuilt the whole
 *        workspace list. groupsChanged itself stays synchronous, so the mutation epoch, the
 *        dirty flag and the queued tree rebuild keep their ordering.
 */
void DataModel::ProjectModel::scheduleWorkspaceRegen()
{
  if (m_workspaceRegenPending)
    return;

  m_workspaceRegenPending = true;
  QTimer::singleShot(0, this, &ProjectModel::flushWorkspaceRegen);
}

/**
 * @brief Runs a queued auto-workspace regeneration now. Every disk write calls this first, so a
 *        save can never serialize the workspace list the queued pass was about to replace.
 */
void DataModel::ProjectModel::flushWorkspaceRegen()
{
  if (!m_workspaceRegenPending)
    return;

  m_workspaceRegenPending = false;

  static auto& appState = AppState::instance();
  if (appState.operationMode() != SerialStudio::ProjectFile)
    return;

  if (m_workspaces.customizeWorkspaces()) {
    const bool merged = m_workspaces.mergeAutoWorkspaceUpdates();
    (void)m_workspaces.rebindWidgetRefs();
    if (merged) {
      Q_EMIT editorWorkspacesChanged();
      Q_EMIT activeWorkspacesChanged();
    }

    return;
  }

  m_workspaces.regenerateAutoWorkspacesUnnotified();
  (void)m_workspaces.rebindWidgetRefs();
  Q_EMIT editorWorkspacesChanged();
  Q_EMIT activeWorkspacesChanged();
}

/**
 * @brief Clears workspaces and widget settings for QuickPlot/ConsoleOnly sessions that have no
 * backing project file.
 */
void DataModel::ProjectModel::clearTransientState()
{
  static auto& appState = AppState::instance();
  const auto opMode     = appState.operationMode();
  if (opMode == SerialStudio::ProjectFile || !m_filePath.isEmpty()
      || m_workspaces.customizeWorkspaces())
    return;

  if (m_workspaces.clearTransientState()) {
    Q_EMIT editorWorkspacesChanged();
    Q_EMIT activeWorkspacesChanged();
  }

  if (m_presentation.clearWidgetSettings())
    Q_EMIT widgetSettingsChanged();

  if (!m_mqttPublisher.isEmpty()) {
    m_mqttPublisher = QJsonObject();
    Q_EMIT mqttPublisherChanged();
  }

  if (!m_influxSink.isEmpty()) {
    m_influxSink = QJsonObject();
    Q_EMIT influxSinkChanged();
  }

  if (!m_sounds.isEmpty()) {
    m_sounds = QJsonObject();
    Q_EMIT soundsChanged();
  }

  setModified(false);
}

/**
 * @brief Returns the next available dataset frame index.
 */
int DataModel::ProjectModel::nextDatasetIndex()
{
  int maxIndex = 1;
  for (const auto& group : m_groups) {
    for (const auto& dataset : group.datasets)
      if (dataset.index >= maxIndex)
        maxIndex = dataset.index + 1;
  }

  return maxIndex;
}

//--------------------------------------------------------------------------------------------------
// Scalar property setters
//--------------------------------------------------------------------------------------------------

/**
 * @brief Updates the project title and emits titleChanged.
 */
void DataModel::ProjectModel::setTitle(const QString& title)
{
  if (m_title != title) {
    const ProjectUndoScope undo_scope{*this, tr("Change Project Title")};
    m_title = title;
    setModified(true);
    Q_EMIT titleChanged();
  }
}

/**
 * @brief Stages a new control script and pushes it to the live runtime.
 */
void DataModel::ProjectModel::setControlScriptCode(const QString& code)
{
  if (m_controlScriptCode == code)
    return;

  const ProjectUndoScope undo_scope{
    *this, tr("Edit Control Loop"), QStringLiteral("control-script")};

  m_controlScriptCode        = code;
  static auto& controlScript = DataModel::ControlScript::instance();
  controlScript.setCode(code);
  setModified(true);
  Q_EMIT controlScriptChanged();
}

/**
 * @brief Stages a new shared Lua library (spec 0083); the frame builder recompiles every transform
 *        engine on the notify, so the change reaches running transforms without a reconnect.
 */
void DataModel::ProjectModel::setTransformLibraryCode(const QString& code)
{
  if (m_transformLibrary == code)
    return;

  const ProjectUndoScope undo_scope{
    *this, tr("Edit Shared Library"), QStringLiteral("transform-library")};

  m_transformLibrary = code;
  setModified(true);
  Q_EMIT transformLibraryChanged();
}

/**
 * @brief Stages a new shared JavaScript library (spec 0083 addendum); same recompile-on-notify
 *        contract as the Lua one.
 */
void DataModel::ProjectModel::setTransformLibraryJsCode(const QString& code)
{
  if (m_transformLibraryJs == code)
    return;

  const ProjectUndoScope undo_scope{
    *this, tr("Edit JavaScript Library"), QStringLiteral("transform-library-js")};

  m_transformLibraryJs = code;
  setModified(true);
  Q_EMIT transformLibraryJsChanged();
}

/**
 * @brief Sets the project's point count; the dashboard follows pointCountChanged in ProjectFile
 *        mode and writes its own edits back through here (spec 0077 inversion).
 */
void DataModel::ProjectModel::setPointCount(const int points)
{
  if (m_pointCount == points)
    return;

  const ProjectUndoScope undo_scope{*this, tr("Change Point Count")};

  m_pointCount = points;

  setModified(true);
  Q_EMIT pointCountChanged();
}

/**
 * @brief Sets the project's plot time range (seconds); the dashboard follows plotTimeRangeChanged
 *        in ProjectFile mode and writes its own edits back through here.
 */
void DataModel::ProjectModel::setPlotTimeRange(const double seconds)
{
  const double clamped = qMax(0.001, seconds);
  if (qFuzzyCompare(m_plotTimeRange, clamped))
    return;

  const ProjectUndoScope undo_scope{*this, tr("Change Plot Time Range")};

  m_plotTimeRange = clamped;

  setModified(true);
  Q_EMIT plotTimeRangeChanged();
}

/**
 * @brief Sets the dashboard freeze flag; enabling is license-gated, disabling always works
 *        so an expired license can never trap a project frozen.
 */
void DataModel::ProjectModel::setFrozen(const bool frozen)
{
  if (m_frozen == frozen)
    return;

  if (frozen && !Core::License::activated()) {
    Core::License::requestProFeature(QStringLiteral("dashboard.freeze"));
    return;
  }

  const ProjectUndoScope undo_scope{*this, tr("Toggle Freeze")};

  m_frozen = frozen;
  setModified(true);
  Q_EMIT frozenChanged();
}

/**
 * @brief Toggles change-driven transform execution; the FrameBuilder refreshes its cached flag.
 */
void DataModel::ProjectModel::setChangeDrivenTransforms(const bool enabled)
{
  if (m_changeDrivenTransforms.load(std::memory_order_relaxed) == enabled)
    return;

  const ProjectUndoScope undo_scope{*this, tr("Toggle Change-Driven Transforms")};

  m_changeDrivenTransforms.store(enabled, std::memory_order_relaxed);
  setModified(true);
  Q_EMIT changeDrivenTransformsChanged();
}

/**
 * @brief Toggles Fast Lua execution (spec 0051 R20): one mode switch, because JIT-compiled
 *        traces never fire the count hook -- a "watchdog" alongside an active JIT would be a
 *        silently dead safety control. Engines re-read the flag on their next (re)compile.
 */
void DataModel::ProjectModel::setLuaFastMode(const bool enabled)
{
  if (m_luaFastMode == enabled)
    return;

  const ProjectUndoScope undo_scope{*this, tr("Toggle Fast Lua Execution")};

  m_luaFastMode = enabled;
  setModified(true);
  Q_EMIT luaFastModeChanged();
}

/**
 * @brief Sets whether Joystick Control turns on when the user connects this project (spec
 *        0149). Not license-gated: the flag only asks, and turning control on is where the
 *        license and the confirmed joystick are checked.
 */
void DataModel::ProjectModel::setJoystickControlOnConnect(const bool enabled)
{
  if (m_joystickControlOnConnect == enabled)
    return;

  const ProjectUndoScope undo_scope{*this, tr("Toggle Joystick Control on Connect")};

  m_joystickControlOnConnect = enabled;
  setModified(true);
  Q_EMIT joystickControlOnConnectChanged();
}

/**
 * @brief Toggles compact storage of repeated values in session recordings (spec 0138). The
 *        recorder reads it from its project snapshot when the next session starts.
 */
void DataModel::ProjectModel::setSessionFoldRepeats(const bool enabled)
{
  if (m_sessionFoldRepeats == enabled)
    return;

  const ProjectUndoScope undo_scope{*this, tr("Toggle Compact Session Storage")};

  m_sessionFoldRepeats = enabled;
  setModified(true);
  Q_EMIT sessionStorageChanged();
}

/**
 * @brief Toggles 32-bit storage of dense samples in session recordings (spec 0138); lossy by
 *        design, so it applies to the next session only and never rewrites a recorded one.
 */
void DataModel::ProjectModel::setSessionFloat32Samples(const bool enabled)
{
  if (m_sessionFloat32Samples == enabled)
    return;

  const ProjectUndoScope undo_scope{*this, tr("Toggle 32-Bit Session Samples")};

  m_sessionFloat32Samples = enabled;
  setModified(true);
  Q_EMIT sessionStorageChanged();
}

/**
 * @brief Loader half of the session storage options: a missing key reads as off, so every project
 *        saved before spec 0138 keeps recording in the plain layout. No signal here; the loader
 *        emits sessionStorageChanged with its other post-load signals.
 */
void DataModel::ProjectModel::loadSessionStorage(const QJsonObject& json)
{
  m_sessionFoldRepeats    = json.value(Keys::SessionFoldRepeats).toBool(false);
  m_sessionFloat32Samples = json.value(Keys::SessionFloat32Samples).toBool(false);
}

/**
 * @brief UI entry point for the Fast-mode toggle: enabling walks through the native consent
 *        box that names the traded-away watchdog (spec 0051 R20) before the property flips.
 *        Programmatic callers (API handlers, tests) use setLuaFastMode directly and never see
 *        a modal.
 */
void DataModel::ProjectModel::requestLuaFastMode(const bool enabled)
{
  if (!enabled || m_luaFastMode == enabled) {
    setLuaFastMode(enabled);
    return;
  }

  const int choice = Core::Prompt::showMessageBox(
    tr("Enable Fast Lua Execution?"),
    tr("Fast mode runs Lua parsers and transforms through the JIT compiler (up to ~40x "
       "faster), but the runaway-script watchdog and the Safe-mode memory budget cannot "
       "operate: a script stuck in an infinite loop will stall its device until you "
       "disconnect, and one that keeps allocating will grow without limit.\n\n"
       "Enable it only for scripts you trust and have tested in Safe mode first."),
    Core::Prompt::Warning,
    tr("Fast Lua Execution"),
    Core::Prompt::Ok | Core::Prompt::Cancel,
    Core::Prompt::Cancel);

  if (choice == Core::Prompt::Ok)
    setLuaFastMode(true);
  else
    Q_EMIT luaFastModeChanged();
}

/**
 * @brief Clears the project file path without changing project data.
 */
void DataModel::ProjectModel::clearJsonFilePath()
{
  if (!m_filePath.isEmpty()) {
    m_filePath.clear();
    Q_EMIT jsonFileChanged();
  }
}

/**
 * @brief Sets the frame start delimiter sequence.
 */
void DataModel::ProjectModel::setFrameStartSequence(const QString& sequence)
{
  if (m_frameStartSequence == sequence)
    return;

  const ProjectUndoScope undo_scope{*this, tr("Change Frame Start Sequence")};

  m_frameStartSequence = sequence;

  if (!m_sources.empty())
    m_sources[0].frameStart = sequence;

  Q_EMIT frameDetectionChanged();
  setModified(true);
}

/**
 * @brief Sets the frame end delimiter sequence.
 */
void DataModel::ProjectModel::setFrameEndSequence(const QString& sequence)
{
  if (m_frameEndSequence == sequence)
    return;

  const ProjectUndoScope undo_scope{*this, tr("Change Frame End Sequence")};

  m_frameEndSequence = sequence;

  if (!m_sources.empty())
    m_sources[0].frameEnd = sequence;

  Q_EMIT frameDetectionChanged();
  setModified(true);
}

/**
 * @brief Sets the checksum algorithm name.
 */
void DataModel::ProjectModel::setChecksumAlgorithm(const QString& algorithm)
{
  if (m_checksumAlgorithm == algorithm)
    return;

  const ProjectUndoScope undo_scope{*this, tr("Change Checksum")};

  m_checksumAlgorithm = algorithm;

  if (!m_sources.empty())
    m_sources[0].checksumAlgorithm = algorithm;

  Q_EMIT frameDetectionChanged();
  setModified(true);
}

/**
 * @brief Sets the frame detection strategy.
 */
void DataModel::ProjectModel::setFrameDetection(const SerialStudio::FrameDetection detection)
{
  if (m_frameDetection == detection)
    return;

  const ProjectUndoScope undo_scope{*this, tr("Change Frame Detection")};

  m_frameDetection = detection;

  if (!m_sources.empty())
    m_sources[0].frameDetection = static_cast<int>(detection);

  setModified(true);
  Q_EMIT frameDetectionChanged();
}

/**
 * @brief Sets the frame decoder method and emits frameDetectionChanged.
 */
void DataModel::ProjectModel::setDecoderMethod(const SerialStudio::DecoderMethod method)
{
  if (m_frameDecoder == method)
    return;

  const ProjectUndoScope undo_scope{*this, tr("Change Decoder")};

  m_frameDecoder = method;

  if (!m_sources.empty())
    m_sources[0].decoderMethod = static_cast<int>(method);

  Q_EMIT frameDetectionChanged();
  setModified(true);
}

/**
 * @brief Toggles hexadecimal delimiter mode.
 */
void DataModel::ProjectModel::setHexadecimalDelimiters(const bool hexadecimal)
{
  if (m_hexadecimalDelimiters == hexadecimal)
    return;

  const ProjectUndoScope undo_scope{*this, tr("Toggle Hex Delimiters")};

  m_hexadecimalDelimiters = hexadecimal;

  if (!m_sources.empty())
    m_sources[0].hexadecimalDelimiters = hexadecimal;

  Q_EMIT frameDetectionChanged();
  setModified(true);
}

/**
 * @brief Updates the project's modification flag and emits modifiedChanged; a
 * request to dirty a truly empty project intentionally leaves the flag clean for
 * the dirty-flag UX but still emits contentTouched so the backup layer (whose
 * snapshot hash decides) gets nudged.
 */
void DataModel::ProjectModel::setModified(const bool modified)
{
  if (modified)
    m_history.commitPending();

  m_persistence.trackHeldEdits(modified);

  if (modified && m_groups.empty() && m_actions.empty() && m_tables.list().empty()
      && m_workspaces.list().empty() && !m_workspaces.customizeWorkspaces() && !m_locked
      && m_workspaces.hiddenGroupIds().isEmpty()) {
    Q_EMIT contentTouched();
    return;
  }

  m_modified = modified;
  Q_EMIT modifiedChanged();
}

//--------------------------------------------------------------------------------------------------
// Workspace profiles (spec 0083)
//--------------------------------------------------------------------------------------------------

/**
 * @brief The profile list as QML rows: id, title, folderIds, workspaceIds.
 */
QVariantList DataModel::ProjectModel::workspaceProfiles() const
{
  QVariantList rows;
  for (const auto& p : m_profiles.list()) {
    QVariantList folders;
    for (const int id : p.folderIds)
      folders.append(id);

    QVariantList workspaces;
    for (const int id : p.workspaceIds)
      workspaces.append(id);

    QVariantMap row;
    row[QStringLiteral("id")]           = p.profileId;
    row[QStringLiteral("title")]        = p.title;
    row[QStringLiteral("folderIds")]    = folders;
    row[QStringLiteral("workspaceIds")] = workspaces;
    rows.append(row);
  }

  return rows;
}

/**
 * @brief Every workspace folder as a checkable option: id plus its "/"-joined path.
 */
QVariantList DataModel::ProjectModel::workspaceProfileFolderOptions() const
{
  QVariantList rows;
  const auto& folders = m_folders.workspaceFolders();
  for (const auto& folder : folders) {
    QVariantMap row;
    row[QStringLiteral("id")]    = folder.folderId;
    row[QStringLiteral("title")] = folderDisplayPath(folders, folder.folderId);
    rows.append(row);
  }

  return rows;
}
