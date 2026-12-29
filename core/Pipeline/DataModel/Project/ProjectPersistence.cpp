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

#include "DataModel/Project/ProjectPersistence.h"

#include <algorithm>
#include <QApplication>
#include <QCryptographicHash>
#include <QDebug>
#include <QFile>
#include <QFileDialog>
#include <QFileInfo>
#include <QFileSystemWatcher>
#include <QJsonArray>
#include <QJsonDocument>
#include <QSaveFile>
#include <QTimer>

#include "AppState.h"
#include "Core/AppInfo.h"
#include "Core/Prompt/UserPrompt.h"
#include "Core/Runtime.h"
#include "Core/SSAssert.h"
#include "DataModel/FrameBuilder.h"
#include "DataModel/NotificationCenter.h"
#include "DataModel/Project/ProjectFolders.h"
#include "DataModel/Project/ProjectLoader.h"
#include "DataModel/Project/ProjectPresentation.h"
#include "DataModel/Project/ProjectTables.h"
#include "DataModel/Project/ProjectWorkspaces.h"
#include "DataModel/ProjectModel.h"

//--------------------------------------------------------------------------------------------------
// Constants
//--------------------------------------------------------------------------------------------------

/**
 * @brief How many times a disk check re-arms itself while the project file stays unreadable.
 */
static constexpr int kDiskCheckRetryLimit = 4;

namespace DataModel {

/**
 * @brief Serializes any entity vector (folders, groups, tables, ...) to a JSON array.
 */
template<typename Folder>
static QJsonArray serializeFolders(const std::vector<Folder>& folders)
{
  QJsonArray arr;
  for (const auto& f : std::as_const(folders))
    arr.append(DataModel::serialize(f));

  return arr;
}

}  // namespace DataModel

//--------------------------------------------------------------------------------------------------
// Construction
//--------------------------------------------------------------------------------------------------

/**
 * @brief Builds the autosave timer and the on-disk watcher for @p model, inside ProjectModel's
 *        ctor closure, so it touches nothing but its own children. The disk check debounces on a
 *        timer RESTARTED per notification: a latch that ignored events while a check was already
 *        scheduled dropped an external edit landing inside a self-save's window.
 */
DataModel::ProjectPersistence::ProjectPersistence(ProjectModel& model)
  : m_model(model)
  , m_autoSaveTimer(new QTimer(this))
  , m_autoSaveSuspended(false)
  , m_autoSaveHeld(false)
  , m_heldEdits(false)
  , m_runtimeDirty(false)
  , m_fileWatcher(new QFileSystemWatcher(this))
  , m_diskCheckTimer(new QTimer(this))
  , m_diskPromptActive(false)
  , m_diskConflict(false)
  , m_diskCheckRetries(0)
{
  m_autoSaveTimer->setSingleShot(true);
  m_autoSaveTimer->setInterval(1500);
  connect(m_autoSaveTimer, &QTimer::timeout, this, &ProjectPersistence::autoSave);

  m_diskCheckTimer->setSingleShot(true);
  m_diskCheckTimer->setInterval(500);
  connect(m_diskCheckTimer, &QTimer::timeout, this, &ProjectPersistence::resolveDiskFileChange);

  connect(
    m_fileWatcher, &QFileSystemWatcher::fileChanged, this, [this] { m_diskCheckTimer->start(); });
}

//--------------------------------------------------------------------------------------------------
// Document serialization
//--------------------------------------------------------------------------------------------------

/**
 * @brief Serializes the complete project state to a QJsonObject.
 */
QJsonObject DataModel::ProjectPersistence::serializeToJson() const
{
  QJsonObject json;
  serializeDocumentScalars(json);
  serializeEntityArrays(json);
  serializeWorkspacesAndTables(json);
  serializePresentationAndSinks(json);
  return json;
}

/**
 * @brief Writes the document-level scalars, the schema/writer stamps, and the two optional
 *        whole-document strings (password hash, control script).
 */
void DataModel::ProjectPersistence::serializeDocumentScalars(QJsonObject& json) const
{
  json.insert(Keys::Title, m_model.m_title);
  json.insert(Keys::PointCount, m_model.m_pointCount);
  json.insert(Keys::PlotTimeRange, m_model.m_plotTimeRange);
  json.insert(Keys::Frozen, m_model.m_frozen);
  json.insert(Keys::ChangeDrivenTransforms, m_model.changeDrivenTransforms());
  json.insert(Keys::LuaFastMode, m_model.m_luaFastMode);
  if (m_model.m_joystickControlOnConnect)
    json.insert(Keys::JoystickControlOnConnect, true);

  json.insert(Keys::HexadecimalDelimiters, m_model.m_hexadecimalDelimiters);

  if (m_model.m_sessionFoldRepeats)
    json.insert(Keys::SessionFoldRepeats, true);

  if (m_model.m_sessionFloat32Samples)
    json.insert(Keys::SessionFloat32Samples, true);

  const QString writer = DataModel::current_writer_version();
  const QString creator =
    m_model.m_writerVersionAtCreation.isEmpty() ? writer : m_model.m_writerVersionAtCreation;
  json.insert(Keys::SchemaVersion, DataModel::kSchemaVersion);
  json.insert(Keys::WriterVersion, writer);
  json.insert(Keys::WriterVersionAtCreation, creator);
  json.insert(Keys::NextUniqueId, m_model.m_nextUniqueId);

  if (!m_model.m_passwordHash.isEmpty())
    json.insert(Keys::PasswordHash, m_model.m_passwordHash);

  if (!m_model.m_controlScriptCode.isEmpty())
    json.insert(Keys::ControlScriptCode, m_model.m_controlScriptCode);

  if (!m_model.m_transformLibrary.isEmpty())
    json.insert(Keys::TransformLibrary, m_model.m_transformLibrary);

  if (!m_model.m_transformLibraryJs.isEmpty())
    json.insert(Keys::TransformLibraryJs, m_model.m_transformLibraryJs);
}

/**
 * @brief Writes the group, group-folder, action and source arrays.
 */
void DataModel::ProjectPersistence::serializeEntityArrays(QJsonObject& json) const
{
  json.insert(Keys::Groups, serializeFolders(m_model.m_groups));

  const auto& groupFolders = m_model.m_folders.groupFolders();
  if (!groupFolders.empty())
    json.insert(Keys::GroupFolders, serializeFolders(groupFolders));

  json.insert(Keys::Actions, serializeFolders(m_model.m_actions));
  json.insert(Keys::Sources, serializeFolders(m_model.m_sources));
}

/**
 * @brief Writes the customised workspace list and its folder tree, the hidden auto-group ids, and
 *        the data tables with their folder tree. Each block is omitted when empty, so a project
 *        that never left the auto layout keeps the smaller file it had.
 */
void DataModel::ProjectPersistence::serializeWorkspacesAndTables(QJsonObject& json) const
{
  if (m_model.m_workspaces.customizeWorkspaces()) {
    json.insert(Keys::CustomizeWorkspaces, true);

    json.insert(Keys::Workspaces, serializeFolders(m_model.m_workspaces.list()));

    const QJsonArray foldersArray = serializeFolders(m_model.m_folders.workspaceFolders());
    if (!foldersArray.isEmpty())
      json.insert(Keys::WorkspaceFolders, foldersArray);

    const QJsonArray profilesArray = serializeFolders(m_model.m_profiles.list());
    if (!profilesArray.isEmpty())
      json.insert(Keys::WorkspaceProfiles, profilesArray);
  }

  const auto& hiddenGroupIds = m_model.m_workspaces.hiddenGroupIds();
  if (!hiddenGroupIds.isEmpty()) {
    QJsonArray hiddenArray;
    for (const int id : std::as_const(hiddenGroupIds))
      hiddenArray.append(id);

    json.insert(Keys::HiddenGroups, hiddenArray);
  }

  const auto& tables = m_model.m_tables.list();
  if (!tables.empty())
    json.insert(Keys::Tables, serializeFolders(tables));

  const auto& tableFolders = m_model.m_folders.tableFolders();
  if (!tableFolders.empty())
    json.insert(Keys::TableFolders, serializeFolders(tableFolders));
}

/**
 * @brief Writes the presentation blobs and the per-project sink configurations, each only when it
 *        carries something.
 */
void DataModel::ProjectPersistence::serializePresentationAndSinks(QJsonObject& json) const
{
  const auto& presentation = m_model.m_presentation;
  if (!presentation.widgetSettingsBlob().isEmpty())
    json.insert(Keys::WidgetSettings, presentation.widgetSettingsBlob());

  if (!presentation.widgetDisplayBlob().isEmpty())
    json.insert(Keys::WidgetDisplay, presentation.widgetDisplayBlob());

  if (!presentation.treeExpansion().isEmpty())
    json.insert(Keys::TreeExpansion, presentation.treeExpansion());

  if (!presentation.diagramCollapse().isEmpty())
    json.insert(Keys::DiagramCollapse, presentation.diagramCollapse());

  if (!m_model.m_mqttPublisher.isEmpty())
    json.insert(Keys::MqttPublisher, m_model.m_mqttPublisher);

  if (!m_model.m_influxSink.isEmpty())
    json.insert(Keys::InfluxSink, m_model.m_influxSink);

  if (!m_model.m_sounds.isEmpty())
    json.insert(Keys::Sounds, m_model.m_sounds);
}

//--------------------------------------------------------------------------------------------------
// Document saving / export
//--------------------------------------------------------------------------------------------------

/**
 * @brief Prompts to save changes, returning false only on cancel.
 */
bool DataModel::ProjectPersistence::askSave()
{
  if (!m_model.modified() || Core::Runtime::sealed())
    return true;

  static auto& appState = AppState::instance();

  const auto opMode = appState.operationMode();
  if (appState.targetOperationMode() != SerialStudio::ProjectFile && m_model.m_filePath.isEmpty())
    return true;

  if (m_model.m_suppressMessageBoxes) {
    qWarning() << "[ProjectModel] Discarding unsaved changes (API mode)";
    if (m_model.jsonFilePath().isEmpty()) {
      m_model.newJsonFile();
      appState.requestOperationMode(opMode);
    } else {
      const auto path        = m_model.m_filePath;
      m_model.m_silentReload = true;
      m_model.m_filePath.clear();
      m_model.openJsonFile(path);
      m_model.m_silentReload = false;
      if (opMode != SerialStudio::ProjectFile)
        appState.requestOperationMode(opMode);
    }

    return true;
  }

  auto ret = Core::Prompt::showMessageBox(
    ProjectModel::tr("Do you want to save your changes?"),
    ProjectModel::tr("You have unsaved modifications in this project!"),
    Core::Prompt::Question,
    APP_NAME,
    Core::Prompt::Save | Core::Prompt::Discard | Core::Prompt::Cancel);

  if (ret == Core::Prompt::Cancel)
    return false;

  if (ret == Core::Prompt::Discard) {
    if (m_model.jsonFilePath().isEmpty()) {
      m_model.newJsonFile();
      appState.requestOperationMode(opMode);
    } else {
      const auto path        = m_model.m_filePath;
      m_model.m_silentReload = true;
      m_model.m_filePath.clear();
      m_model.openJsonFile(path);
      m_model.m_silentReload = false;
      if (opMode != SerialStudio::ProjectFile)
        appState.requestOperationMode(opMode);
    }

    return true;
  }

  return saveJsonFile(false);
}

/**
 * @brief Validates and saves the project, optionally prompting for a path; the
 * path-accepted handler defers via a queued invoke because the macOS NSSavePanel
 * KVO callback must unwind before re-entering the model.
 */
bool DataModel::ProjectPersistence::saveJsonFile(const bool askPath)
{
  if (Core::Runtime::sealed() || !m_model.validateProject(m_model.m_suppressMessageBoxes))
    return false;

  if (m_model.jsonFilePath().isEmpty() || askPath) {
    auto* dialog = new QFileDialog(qApp->activeWindow(),
                                   ProjectModel::tr("Save Serial Studio Project"),
                                   m_model.jsonProjectsPath() + "/" + m_model.title() + ".ssproj",
                                   ProjectModel::tr("Serial Studio Project Files (*.ssproj)"));

    dialog->setAcceptMode(QFileDialog::AcceptSave);
    dialog->setFileMode(QFileDialog::AnyFile);
    dialog->setAttribute(Qt::WA_DeleteOnClose);

    auto accepted = std::make_shared<bool>(false);
    connect(dialog, &QFileDialog::fileSelected, this, [this, accepted](const QString& path) {
      if (path.isEmpty())
        return;

      *accepted = true;

      QMetaObject::invokeMethod(
        this,
        [this, path]() {
          QString finalPath = path;
          if (!finalPath.endsWith(QStringLiteral(".ssproj"), Qt::CaseInsensitive))
            finalPath += QStringLiteral(".ssproj");

          const QString chosenTitle = QFileInfo(finalPath).completeBaseName();
          if (m_model.m_title == ProjectModel::tr("Untitled Project") && !chosenTitle.isEmpty()
              && chosenTitle != m_model.m_title) {
            m_model.m_title = chosenTitle;
            Q_EMIT m_model.titleChanged();
          }

          m_model.m_filePath = finalPath;
          (void)finalizeProjectSave();
        },
        Qt::QueuedConnection);
    });

    connect(dialog, &QFileDialog::finished, this, [this, accepted](int) {
      Q_EMIT m_model.saveDialogCompleted(*accepted);
    });

    dialog->open();
    return false;
  }

  return finalizeProjectSave();
}

/**
 * @brief Headless save to the given path (no file dialog).
 */
bool DataModel::ProjectPersistence::apiSaveJsonFile(const QString& path)
{
  if (path.isEmpty())
    return false;

  if (m_model.m_title.isEmpty()) {
    qWarning() << "[ProjectModel] Project title cannot be empty";
    return false;
  }

  if (m_model.groupCount() <= 0) {
    qWarning() << "[ProjectModel] Project needs at least one group";
    return false;
  }

  const bool hasDatasetlessGroup =
    std::any_of(m_model.m_groups.begin(), m_model.m_groups.end(), [](const Group& g) {
      return g.widget == QLatin1String("image") || g.widget == QLatin1String("painter");
    });

  if (m_model.datasetCount() <= 0 && !hasDatasetlessGroup) {
    qWarning() << "[ProjectModel] Project needs at least one dataset";
    return false;
  }

  QString finalPath = path;
  if (!finalPath.endsWith(QStringLiteral(".ssproj"), Qt::CaseInsensitive))
    finalPath += QStringLiteral(".ssproj");

  m_model.m_filePath = finalPath;
  return finalizeProjectSave();
}

/**
 * @brief Writes the current project to the model's file path and reloads it.
 */
bool DataModel::ProjectPersistence::finalizeProjectSave()
{
  m_model.m_loader.resolveDatasetTransformLanguages();
  m_model.m_loader.resolveDatasetVirtualFlags();

  if (!writeProjectFile(m_model.m_filePath)) {
    if (!m_model.m_suppressMessageBoxes)
      Core::Prompt::showMessageBox(
        ProjectModel::tr("File save error"), m_model.m_filePath, Core::Prompt::Critical);

    return false;
  }

  static auto& appState = AppState::instance();
  appState.requestOperationMode(SerialStudio::ProjectFile);
  m_model.setModified(false);
  m_model.m_history.markSaved();
  Q_EMIT m_model.jsonFileChanged();
  return true;
}

/**
 * @brief Atomically serializes the current project to @p path.
 */
bool DataModel::ProjectPersistence::writeProjectFile(const QString& path)
{
  SS_ASSERT(!path.isEmpty(), return false);

  if (Core::Runtime::sealed()) {
    qWarning() << "[ProjectModel] A sealed session never writes the project to disk";
    return false;
  }

  m_model.flushWorkspaceRegen();
  (void)m_model.m_workspaces.rebindWidgetRefs();

  QSaveFile file(path);
  if (!file.open(QFile::WriteOnly)) {
    qWarning() << "[ProjectModel] File open error:" << file.errorString();
    return false;
  }

  const QByteArray payload = QJsonDocument(serializeToJson()).toJson(QJsonDocument::Indented);
  if (file.write(payload) != payload.size()) {
    qWarning() << "[ProjectModel] Short write:" << file.errorString();
    file.cancelWriting();
    return false;
  }

  if (!file.commit()) {
    qWarning() << "[ProjectModel] Commit failed:" << file.errorString();
    return false;
  }

  watchProjectFile();
  return true;
}

//--------------------------------------------------------------------------------------------------
// Debounced autosave
//--------------------------------------------------------------------------------------------------

/**
 * @brief Silently writes the current project to disk; called from the debounce timer. Never
 *        writes over another program's edit, nor writes an edit made under a hold: both take an
 *        explicit save.
 */
void DataModel::ProjectPersistence::autoSave()
{
  if (m_autoSaveSuspended || m_autoSaveHeld)
    return;

  if (m_model.m_filePath.isEmpty() || m_model.m_locked || !m_model.m_modified)
    return;

  static auto& appState = AppState::instance();
  if (appState.operationMode() != SerialStudio::ProjectFile)
    return;

  if (deferAutoSaveToDisk())
    return;

  if (!writeProjectFile(m_model.m_filePath)) {
    qWarning() << "[ProjectModel] Auto-save failed";
    return;
  }

  m_model.setModified(false);
  m_model.m_history.markSaved();

  if (m_runtimeDirty)
    syncRuntime();
}

/**
 * @brief Returns true when the autosave must leave the file alone: the document carries an edit
 *        made under a hold, or another program changed the file. A change the watcher has not
 *        resolved yet re-arms both timers, so a write that turns out to be identical only delays
 *        the save. The live pipeline still syncs, since the autosave normally carries edits to it.
 */
bool DataModel::ProjectPersistence::deferAutoSaveToDisk()
{
  const bool blocked = m_heldEdits || m_diskConflict;
  if (!blocked && !diskFileDiverged())
    return false;

  if (!blocked) {
    m_diskCheckTimer->start();
    m_autoSaveTimer->start();
  }

  if (m_runtimeDirty)
    syncRuntime();

  return true;
}

/**
 * @brief Rebuilds the live frame pipeline from the current project and clears the runtime-dirty
 *        flag. Resets the dashboard the same way the enable/disable toggle does.
 */
void DataModel::ProjectPersistence::syncRuntime()
{
  m_runtimeDirty            = false;
  static auto& frameBuilder = DataModel::FrameBuilder::instance();
  frameBuilder.syncFromProjectModel();
}

/**
 * @brief Flushes any pending debounced autosave synchronously (called on app quit).
 */
void DataModel::ProjectPersistence::flushAutoSave()
{
  stopAutoSaveTimer();
  autoSave();
}

/**
 * @brief Starts the debounced autosave when saving is currently permitted; the API mutation
 *        path calls this so programmatic edits persist without an explicit save.
 */
void DataModel::ProjectPersistence::scheduleAutoSave()
{
  if (m_autoSaveSuspended || m_autoSaveHeld || m_model.m_filePath.isEmpty() || m_model.m_locked)
    return;

  static auto& appState = AppState::instance();
  if (appState.operationMode() != SerialStudio::ProjectFile)
    return;

  m_autoSaveTimer->start();
}

/**
 * @brief Suspends or resumes the debounced autosave (used by the API batch endpoint).
 */
void DataModel::ProjectPersistence::setAutoSaveSuspended(bool suspend)
{
  if (m_autoSaveSuspended == suspend)
    return;

  m_autoSaveSuspended = suspend;
  if (suspend)
    stopAutoSaveTimer();
}

/**
 * @brief Holds the autosave down outright, flush included: unlike a suspension, which a batch
 *        lifts and flushes at its end, a hold means the document must not reach disk at all.
 *        The assistant sets it for the span of a tool call so an edit lands in a checkpoint,
 *        never in the .ssproj (spec 0075 J2).
 */
void DataModel::ProjectPersistence::setAutoSaveHeld(bool held) noexcept
{
  m_autoSaveHeld = held;
}

/**
 * @brief Remembers that an edit landed under a hold until the document is clean again (a save, a
 *        load, or an undo back to the save point). Without it the edit reached disk once the hold
 *        lifted, through the queued workspace regen, a timer already running, or the autosave of
 *        the user's next edit (spec 0075 J2).
 */
void DataModel::ProjectPersistence::trackHeldEdits(bool modified) noexcept
{
  m_heldEdits = modified && (m_heldEdits || m_autoSaveHeld);
}

/**
 * @brief Returns true while the autosave is held down outright.
 */
bool DataModel::ProjectPersistence::autoSaveHeld() const noexcept
{
  return m_autoSaveHeld;
}

/**
 * @brief Stops a pending debounce without running the save; the load paths use it to hold the
 *        timer down while they suspend autosave around a document swap.
 */
void DataModel::ProjectPersistence::stopAutoSaveTimer()
{
  if (m_autoSaveTimer && m_autoSaveTimer->isActive())
    m_autoSaveTimer->stop();
}

/**
 * @brief Returns true while the debounced autosave is held down.
 */
bool DataModel::ProjectPersistence::autoSaveSuspended() const noexcept
{
  return m_autoSaveSuspended;
}

/**
 * @brief Returns true when the live frame pipeline is behind the document.
 */
bool DataModel::ProjectPersistence::runtimeDirty() const noexcept
{
  return m_runtimeDirty;
}

/**
 * @brief Flags the live frame pipeline as behind (or level with) the document.
 */
void DataModel::ProjectPersistence::setRuntimeDirty(bool dirty) noexcept
{
  m_runtimeDirty = dirty;
}

//--------------------------------------------------------------------------------------------------
// On-disk change detection
//--------------------------------------------------------------------------------------------------

/**
 * @brief Returns the SHA-256 of the file at @p path, or an empty array when unreadable.
 */
QByteArray DataModel::ProjectPersistence::hashProjectFile(const QString& path)
{
  QFile file(path);
  if (!file.open(QFile::ReadOnly))
    return {};

  return QCryptographicHash::hash(file.readAll(), QCryptographicHash::Sha256);
}

/**
 * @brief Returns true from the moment another program's edit is detected until the next explicit
 *        save or load; the autosave stays off and an API open of the same path reloads.
 */
bool DataModel::ProjectPersistence::diskConflict() const noexcept
{
  return m_diskConflict;
}

/**
 * @brief Returns true when the project file no longer holds what was last written or loaded. A
 *        missing or unreadable file does not count.
 */
bool DataModel::ProjectPersistence::diskFileDiverged() const
{
  if (m_diskFileHash.isEmpty())
    return false;

  const auto hash = hashProjectFile(m_model.m_filePath);
  return !hash.isEmpty() && hash != m_diskFileHash;
}

/**
 * @brief Re-arms the filesystem watcher on the project path, caches the on-disk content hash and
 *        ends any disk conflict; called after every successful write or load so self-saves are
 *        recognized as such (QSaveFile's atomic rename drops the previous watch on some platforms).
 */
void DataModel::ProjectPersistence::watchProjectFile()
{
  const auto watched = m_fileWatcher->files();
  if (!watched.isEmpty())
    m_fileWatcher->removePaths(watched);

  m_diskConflict     = false;
  m_diskCheckRetries = 0;
  m_diskFileHash.clear();
  if (m_model.m_filePath.isEmpty() || !QFile::exists(m_model.m_filePath))
    return;

  m_fileWatcher->addPath(m_model.m_filePath);
  m_diskFileHash = hashProjectFile(m_model.m_filePath);
}

/**
 * @brief Debounced watcher handler: ignores self-saves (hash unchanged), flags deletion,
 *        and prompts to reload when another program modified the project file. An unreadable file
 *        is a writer holding it mid-rewrite, not an absent change, so the check re-arms itself a
 *        bounded number of times instead of consuming the one notification that change will get.
 */
void DataModel::ProjectPersistence::resolveDiskFileChange()
{
  if (m_diskPromptActive || m_model.m_filePath.isEmpty())
    return;

  if (!QFile::exists(m_model.m_filePath)) {
    m_diskFileHash.clear();
    m_model.m_modified = true;
    Q_EMIT m_model.modifiedChanged();
    Q_EMIT m_model.projectFileChangedOnDisk();
    static auto& nc = DataModel::NotificationCenter::instance();
    nc.postWarning(QStringLiteral("ProjectModel"),
                   ProjectModel::tr("Project file removed from disk"),
                   ProjectModel::tr("%1 was deleted or renamed by another program. Save the "
                                    "project to recreate it.")
                     .arg(m_model.jsonFileName()));
    return;
  }

  if (!m_fileWatcher->files().contains(m_model.m_filePath))
    m_fileWatcher->addPath(m_model.m_filePath);

  const auto hash = hashProjectFile(m_model.m_filePath);
  if (hash.isEmpty()) {
    if (m_diskCheckRetries < kDiskCheckRetryLimit) {
      ++m_diskCheckRetries;
      m_diskCheckTimer->start();
    }

    return;
  }

  m_diskCheckRetries = 0;
  if (hash == m_diskFileHash)
    return;

  m_diskConflict = true;
  m_diskFileHash = hash;
  Q_EMIT m_model.projectFileChangedOnDisk();

  if (m_model.m_suppressMessageBoxes) {
    qWarning() << "[ProjectModel] Project file changed on disk; keeping in-memory state";
    m_model.m_modified = true;
    Q_EMIT m_model.modifiedChanged();
    static auto& nc = DataModel::NotificationCenter::instance();
    nc.postWarning(
      QStringLiteral("ProjectModel"),
      ProjectModel::tr("Project file changed on disk"),
      ProjectModel::tr("%1 was changed by another program. Serial Studio kept the version it has "
                       "open; reopen the file to load the other program's changes.")
        .arg(m_model.jsonFileName()));
    return;
  }

  promptDiskFileReload();
}

/**
 * @brief Asks whether to reload the externally-modified project file; declining keeps the
 *        in-memory state and marks it modified so the divergence is saveable.
 */
void DataModel::ProjectPersistence::promptDiskFileReload()
{
  m_diskPromptActive = true;
  const auto question =
    m_model.m_modified
      ? ProjectModel::tr("The project file was modified by another program.\n\n"
                         "Reload it and discard your unsaved changes?")
      : ProjectModel::tr("The project file was modified by another program.\n\nReload it?");
  const auto ret = Core::Prompt::showMessageBox(ProjectModel::tr("Project file changed on disk"),
                                                question,
                                                Core::Prompt::Question,
                                                APP_NAME,
                                                Core::Prompt::Yes | Core::Prompt::No);
  m_diskPromptActive = false;

  if (ret != Core::Prompt::Yes) {
    m_model.m_modified = true;
    Q_EMIT m_model.modifiedChanged();
    return;
  }

  const auto path = m_model.m_filePath;
  m_model.m_filePath.clear();
  if (!m_model.openJsonFile(path))
    restoreDetachedDocument(path);
}

/**
 * @brief Re-attaches the document to @p path after a reload attempt failed. The reload clears
 *        the path so the loader cannot short-circuit on "same file"; a loader that then refuses
 *        the document (unreadable or invalid JSON) mutates nothing, so the in-memory project is
 *        intact but path-less: without this it would lose auto-save, the watcher and Save.
 */
void DataModel::ProjectPersistence::restoreDetachedDocument(const QString& path)
{
  qWarning() << "[ProjectModel] Reload after on-disk change failed:" << path;

  m_model.m_filePath = path;
  watchProjectFile();
  m_diskConflict = true;

  const bool wasModified = m_model.m_modified;
  m_model.m_modified     = true;
  if (!wasModified)
    Q_EMIT m_model.modifiedChanged();

  static auto& nc = DataModel::NotificationCenter::instance();
  nc.postWarning(QStringLiteral("ProjectModel"),
                 ProjectModel::tr("Project file could not be reloaded"),
                 ProjectModel::tr("%1 can no longer be read and may be damaged. Serial Studio "
                                  "kept the version it has open. Save the project to write it "
                                  "back to disk.")
                   .arg(m_model.jsonFileName()));
}
