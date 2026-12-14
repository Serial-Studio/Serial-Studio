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

#pragma once

#include <algorithm>
#include <QString>
#include <vector>

#include "Core/DataModel/Frame.h"

namespace DataModel {

class ProjectModel;

/**
 * @brief Outcome of checking a move before anything is changed.
 */
enum class ReparentVerdict : quint8 {
  Allowed = 0,
  UnknownItem,
  UnknownParent,
  SameParent,
  ParentRefuses,
  LastControl,
  SourceKeeps,
};

/**
 * @brief A positional address: the parent group and the index inside it.
 */
struct MovedSlot {
  int parent;
  int index;
};

/**
 * @brief Where the item at @p slot sits after one item moved from (@p fromParent, @p fromIndex)
 *        to (@p toParent, @p toIndex) of another parent: the moved item follows, its old
 *        neighbours close the gap and its new ones make room.
 */
[[nodiscard]] inline MovedSlot slotAfterMove(MovedSlot slot,
                                             const int fromParent,
                                             const int fromIndex,
                                             const int toParent,
                                             const int toIndex) noexcept
{
  if (slot.parent == fromParent && slot.index == fromIndex)
    return {toParent, toIndex};

  if (slot.parent == fromParent && slot.index > fromIndex)
    --slot.index;

  if (slot.parent == toParent && slot.index >= toIndex)
    ++slot.index;

  return slot;
}

/**
 * @brief Points every workspace tile of dataset @p datasetUniqueId at @p groupUniqueId and
 *        returns how many changed: a tile names its dataset by both ids, so a dataset that
 *        changes group would otherwise lose its tiles.
 */
[[nodiscard]] inline int retargetDatasetRefs(std::vector<Workspace>& workspaces,
                                             const int datasetUniqueId,
                                             const int groupUniqueId) noexcept
{
  int changed = 0;
  for (auto& workspace : workspaces)
    for (auto& ref : workspace.widgetRefs) {
      if (ref.datasetUniqueId != datasetUniqueId || ref.groupUniqueId == groupUniqueId)
        continue;

      ref.groupUniqueId = groupUniqueId;
      ++changed;
    }

  return changed;
}

/**
 * @brief Checks a dataset move; @p targetAccepts says whether the target group's widget takes
 *        user-added datasets.
 */
[[nodiscard]] inline ReparentVerdict checkDatasetMove(const std::vector<Group>& groups,
                                                      const int groupId,
                                                      const int datasetId,
                                                      const int toGroupId,
                                                      const bool targetAccepts) noexcept
{
  const auto count = static_cast<int>(groups.size());
  if (groupId < 0 || groupId >= count)
    return ReparentVerdict::UnknownItem;

  const auto& from = groups[static_cast<size_t>(groupId)].datasets;
  if (datasetId < 0 || static_cast<size_t>(datasetId) >= from.size())
    return ReparentVerdict::UnknownItem;

  if (toGroupId < 0 || toGroupId >= count)
    return ReparentVerdict::UnknownParent;

  if (toGroupId == groupId)
    return ReparentVerdict::SameParent;

  return targetAccepts ? ReparentVerdict::Allowed : ReparentVerdict::ParentRefuses;
}

/**
 * @brief Moves a checked dataset to @p toIndex of @p toGroupId and returns where it landed.
 *        Identity, frame index and settings are kept; positional ids are renumbered in both
 *        groups and the dataset takes the new group's device.
 */
[[nodiscard]] inline int applyDatasetMove(std::vector<Group>& groups,
                                          const int groupId,
                                          const int datasetId,
                                          const int toGroupId,
                                          const int toIndex)
{
  auto& from       = groups[static_cast<size_t>(groupId)].datasets;
  auto& to         = groups[static_cast<size_t>(toGroupId)].datasets;
  auto dataset     = from[static_cast<size_t>(datasetId)];
  dataset.groupId  = toGroupId;
  dataset.sourceId = groups[static_cast<size_t>(toGroupId)].sourceId;
  from.erase(from.begin() + datasetId);

  const int target = std::clamp(toIndex, 0, static_cast<int>(to.size()));
  to.insert(to.begin() + target, dataset);

  for (size_t i = 0; i < from.size(); ++i)
    from[i].datasetId = static_cast<int>(i);

  for (size_t i = 0; i < to.size(); ++i)
    to[i].datasetId = static_cast<int>(i);

  return target;
}

/**
 * @brief Checks an output control move; a panel keeps its last control, since the model
 *        deletes a panel that has none.
 */
[[nodiscard]] inline ReparentVerdict checkOutputWidgetMove(const std::vector<Group>& groups,
                                                           const int groupId,
                                                           const int widgetId,
                                                           const int toGroupId) noexcept
{
  const auto count = static_cast<int>(groups.size());
  if (groupId < 0 || groupId >= count)
    return ReparentVerdict::UnknownItem;

  const auto& from = groups[static_cast<size_t>(groupId)].outputWidgets;
  if (widgetId < 0 || static_cast<size_t>(widgetId) >= from.size())
    return ReparentVerdict::UnknownItem;

  if (toGroupId < 0 || toGroupId >= count)
    return ReparentVerdict::UnknownParent;

  if (toGroupId == groupId)
    return ReparentVerdict::SameParent;

  if (groups[static_cast<size_t>(toGroupId)].groupType != GroupType::Output)
    return ReparentVerdict::ParentRefuses;

  return from.size() > 1 ? ReparentVerdict::Allowed : ReparentVerdict::LastControl;
}

/**
 * @brief Moves a checked output control to @p toIndex of @p toGroupId and returns where it
 *        landed; it then writes to that panel's device.
 */
[[nodiscard]] inline int applyOutputWidgetMove(std::vector<Group>& groups,
                                               const int groupId,
                                               const int widgetId,
                                               const int toGroupId,
                                               const int toIndex)
{
  auto& from      = groups[static_cast<size_t>(groupId)].outputWidgets;
  auto& to        = groups[static_cast<size_t>(toGroupId)].outputWidgets;
  auto widget     = from[static_cast<size_t>(widgetId)];
  widget.groupId  = toGroupId;
  widget.sourceId = groups[static_cast<size_t>(toGroupId)].sourceId;
  from.erase(from.begin() + widgetId);

  const int target = std::clamp(toIndex, 0, static_cast<int>(to.size()));
  to.insert(to.begin() + target, widget);

  for (size_t i = 0; i < from.size(); ++i)
    from[i].widgetId = static_cast<int>(i);

  for (size_t i = 0; i < to.size(); ++i)
    to[i].widgetId = static_cast<int>(i);

  return target;
}

/**
 * @brief Points a group at @p sourceId; its datasets and output controls follow, because
 *        routing and transmit read the child's own device id.
 */
inline void applyGroupSource(Group& group, const int sourceId) noexcept
{
  group.sourceId = sourceId;
  for (auto& dataset : group.datasets)
    dataset.sourceId = sourceId;

  for (auto& widget : group.outputWidgets)
    widget.sourceId = sourceId;
}

/**
 * @brief Moves an item to another parent (spec 0134): a dataset to another group, a group or
 *        output panel to another device, an output control to another panel, an action to
 *        another device. Every move validates first and returns the reason it was refused,
 *        empty when it happened; a refused move records no undo step and emits nothing.
 */
class ProjectReparent {
public:
  explicit ProjectReparent(ProjectModel& model);
  ProjectReparent(ProjectReparent&&)                 = delete;
  ProjectReparent(const ProjectReparent&)            = delete;
  ProjectReparent& operator=(ProjectReparent&&)      = delete;
  ProjectReparent& operator=(const ProjectReparent&) = delete;

  [[nodiscard]] QString moveGroupToSource(int groupId, int sourceId);
  [[nodiscard]] QString moveActionToSource(int actionId, int sourceId);
  [[nodiscard]] QString moveDatasetToGroup(int groupId, int datasetId, int toGroupId, int toIndex);
  [[nodiscard]] QString moveOutputWidgetToPanel(int groupId,
                                                int widgetId,
                                                int toGroupId,
                                                int toIndex);

private:
  [[nodiscard]] QString refusal() const;
  [[nodiscard]] bool sourceExists(int sourceId) const;
  [[nodiscard]] bool groupExists(int groupId) const;
  [[nodiscard]] static bool releasesDatasets(const Group& group);
  [[nodiscard]] static QString reasonFor(ReparentVerdict verdict);

private:
  ProjectModel& m_model;
};

}  // namespace DataModel
