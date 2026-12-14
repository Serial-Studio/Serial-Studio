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

#include "DataModel/Project/ProjectReparent.h"

#include <algorithm>

#include "DataModel/Project/ProjectEntities.h"
#include "DataModel/Project/ProjectHistory.h"
#include "DataModel/Project/ProjectWorkspaces.h"
#include "DataModel/ProjectModel.h"

//--------------------------------------------------------------------------------------------------
// Construction
//--------------------------------------------------------------------------------------------------

/**
 * @brief Binds the re-parenting operations to @p model.
 */
DataModel::ProjectReparent::ProjectReparent(ProjectModel& model) : m_model(model) {}

//--------------------------------------------------------------------------------------------------
// Shared checks
//--------------------------------------------------------------------------------------------------

/**
 * @brief Returns why no move may run at all, empty when moves are allowed.
 */
QString DataModel::ProjectReparent::refusal() const
{
  if (m_model.m_locked)
    return ProjectModel::tr("The project is locked.");

  return {};
}

/**
 * @brief Whether a device with @p sourceId exists in the project.
 */
bool DataModel::ProjectReparent::sourceExists(const int sourceId) const
{
  const auto& sources = m_model.m_sources;
  return std::any_of(sources.begin(), sources.end(), [sourceId](const DataModel::Source& s) {
    return s.sourceId == sourceId;
  });
}

/**
 * @brief Whether @p groupId indexes a group of the project.
 */
bool DataModel::ProjectReparent::groupExists(const int groupId) const
{
  return groupId >= 0 && static_cast<size_t>(groupId) < m_model.m_groups.size();
}

/**
 * @brief Whether @p group can lose a dataset: a fixed-layout widget keeps its set, and a
 *        widget that cannot be empty keeps its last one (the model deletes such a group).
 */
bool DataModel::ProjectReparent::releasesDatasets(const Group& group)
{
  const bool may_be_empty = group.widget.isEmpty() || group.widget == QLatin1String("painter")
                         || group.widget == QLatin1String("image");
  if (!may_be_empty && !ProjectEntities::acceptsDatasets(group))
    return false;

  return may_be_empty || group.datasets.size() > 1;
}

/**
 * @brief Words a refused move for the editor and the API; empty when the move is allowed.
 */
QString DataModel::ProjectReparent::reasonFor(const ReparentVerdict verdict)
{
  switch (verdict) {
    case ReparentVerdict::Allowed:
      return {};
    case ReparentVerdict::UnknownItem:
      return ProjectModel::tr("The item to move does not exist.");
    case ReparentVerdict::UnknownParent:
      return ProjectModel::tr("The place to move it to does not exist.");
    case ReparentVerdict::SameParent:
      return ProjectModel::tr("The item is already there.");
    case ReparentVerdict::ParentRefuses:
      return ProjectModel::tr("That place does not take this kind of item.");
    case ReparentVerdict::LastControl:
      return ProjectModel::tr("A panel keeps at least one control.");
    case ReparentVerdict::SourceKeeps:
      return ProjectModel::tr("This group needs that dataset.");
  }

  return {};
}

//--------------------------------------------------------------------------------------------------
// Moves to another device
//--------------------------------------------------------------------------------------------------

/**
 * @brief Points a group or output panel at another device, children included.
 */
QString DataModel::ProjectReparent::moveGroupToSource(const int groupId, const int sourceId)
{
  if (const auto reason = refusal(); !reason.isEmpty())
    return reason;

  if (!groupExists(groupId))
    return reasonFor(ReparentVerdict::UnknownItem);

  if (!sourceExists(sourceId))
    return reasonFor(ReparentVerdict::UnknownParent);

  auto& group = m_model.m_groups[static_cast<size_t>(groupId)];
  if (group.sourceId == sourceId)
    return reasonFor(ReparentVerdict::SameParent);

  const ProjectUndoScope undo_scope{m_model, ProjectModel::tr("Move Group to Device")};
  applyGroupSource(group, sourceId);
  if (m_model.m_selectedGroup.groupId == groupId)
    m_model.m_selectedGroup = group;

  Q_EMIT m_model.groupsChanged();
  m_model.setModified(true);
  return {};
}

/**
 * @brief Points an action at another device.
 */
QString DataModel::ProjectReparent::moveActionToSource(const int actionId, const int sourceId)
{
  if (const auto reason = refusal(); !reason.isEmpty())
    return reason;

  auto& actions = m_model.m_actions;
  if (actionId < 0 || static_cast<size_t>(actionId) >= actions.size())
    return reasonFor(ReparentVerdict::UnknownItem);

  if (!sourceExists(sourceId))
    return reasonFor(ReparentVerdict::UnknownParent);

  auto& action = actions[static_cast<size_t>(actionId)];
  if (action.sourceId == sourceId)
    return reasonFor(ReparentVerdict::SameParent);

  const ProjectUndoScope undo_scope{m_model, ProjectModel::tr("Move Action to Device")};
  action.sourceId = sourceId;
  if (m_model.m_selectedAction.actionId == actionId)
    m_model.m_selectedAction = action;

  Q_EMIT m_model.actionsChanged();
  Q_EMIT m_model.actionDataChanged(actionId);
  m_model.setModified(true);
  return {};
}

//--------------------------------------------------------------------------------------------------
// Moves to another parent
//--------------------------------------------------------------------------------------------------

/**
 * @brief Moves a dataset to @p toIndex of another group. Its workspace tiles are pointed at the
 *        new group first, then every tile is re-resolved around the renumbering.
 */
QString DataModel::ProjectReparent::moveDatasetToGroup(const int groupId,
                                                       const int datasetId,
                                                       const int toGroupId,
                                                       const int toIndex)
{
  if (const auto reason = refusal(); !reason.isEmpty())
    return reason;

  auto& groups       = m_model.m_groups;
  const bool accepts = groupExists(toGroupId)
                    && ProjectEntities::acceptsDatasets(groups[static_cast<size_t>(toGroupId)]);
  const auto verdict = checkDatasetMove(groups, groupId, datasetId, toGroupId, accepts);
  if (verdict != ReparentVerdict::Allowed)
    return reasonFor(verdict);

  if (!releasesDatasets(groups[static_cast<size_t>(groupId)]))
    return reasonFor(ReparentVerdict::SourceKeeps);

  const ProjectUndoScope undo_scope{m_model, ProjectModel::tr("Move Dataset to Group")};
  auto& workspaces = m_model.m_workspaces;
  const int moved  = groups[static_cast<size_t>(groupId)].datasets[datasetId].uniqueId;
  const int home   = groups[static_cast<size_t>(toGroupId)].uniqueId;
  const bool tiles = workspaces.customizeWorkspaces();
  ProjectWorkspaces::RefAnchors anchors;
  if (tiles) {
    (void)retargetDatasetRefs(workspaces.mutableList(), moved, home);
    anchors = workspaces.snapshotRefAnchors();
  }

  const int target = applyDatasetMove(groups, groupId, datasetId, toGroupId, toIndex);
  if (tiles) {
    workspaces.resolveRefAnchors(anchors);
    (void)workspaces.rebindWidgetRefs();
  }

  auto& selected = m_model.m_selectedDataset;
  const auto slot =
    slotAfterMove({selected.groupId, selected.datasetId}, groupId, datasetId, toGroupId, target);
  if (groupExists(slot.parent) && slot.index >= 0
      && static_cast<size_t>(slot.index) < groups[static_cast<size_t>(slot.parent)].datasets.size())
    selected = groups[static_cast<size_t>(slot.parent)].datasets[static_cast<size_t>(slot.index)];

  Q_EMIT m_model.datasetReparented(groupId, datasetId, toGroupId, target);
  Q_EMIT m_model.groupsChanged();
  m_model.setModified(true);
  return {};
}

/**
 * @brief Moves an output control to @p toIndex of another panel.
 */
QString DataModel::ProjectReparent::moveOutputWidgetToPanel(const int groupId,
                                                            const int widgetId,
                                                            const int toGroupId,
                                                            const int toIndex)
{
  if (const auto reason = refusal(); !reason.isEmpty())
    return reason;

  auto& groups       = m_model.m_groups;
  const auto verdict = checkOutputWidgetMove(groups, groupId, widgetId, toGroupId);
  if (verdict != ReparentVerdict::Allowed)
    return reasonFor(verdict);

  const ProjectUndoScope undo_scope{m_model, ProjectModel::tr("Move Control to Panel")};
  const int target = applyOutputWidgetMove(groups, groupId, widgetId, toGroupId, toIndex);
  auto& selected   = m_model.m_selectedOutputWidget;
  const auto slot =
    slotAfterMove({selected.groupId, selected.widgetId}, groupId, widgetId, toGroupId, target);
  if (groupExists(slot.parent) && slot.index >= 0
      && static_cast<size_t>(slot.index)
           < groups[static_cast<size_t>(slot.parent)].outputWidgets.size())
    selected =
      groups[static_cast<size_t>(slot.parent)].outputWidgets[static_cast<size_t>(slot.index)];

  Q_EMIT m_model.outputWidgetReparented(groupId, widgetId, toGroupId, target);
  Q_EMIT m_model.groupsChanged();
  m_model.setModified(true);
  return {};
}
