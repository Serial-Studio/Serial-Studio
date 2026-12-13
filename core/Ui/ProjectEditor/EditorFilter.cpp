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

#include "ProjectEditor/EditorFilter.h"

#include <QJsonObject>

#include "Core/DataModel/FrameSupport.h"
#include "Core/License.h"
#include "Core/SSAssert.h"
#include "DataModel/Filters/FilterRegistry.h"
#include "DataModel/FrameBuilder.h"
#include "DataModel/PipelineModules.h"
#include "DataModel/ProjectModel.h"
#include "ProjectEditor/ProjectEditor.h"

namespace DataModel {

//--------------------------------------------------------------------------------------------------
// Constructor
//--------------------------------------------------------------------------------------------------

/**
 * @brief Binds the facade and the project model; no dialog is open yet.
 */
EditorFilter::EditorFilter(ProjectEditor& editor, ProjectModel& model)
  : m_editor(editor), m_model(model), m_dialogUniqueId(-1)
{}

//--------------------------------------------------------------------------------------------------
// Opening the dialog
//--------------------------------------------------------------------------------------------------

/**
 * @brief Emits openFilterEditor for @p dataset and remembers its stable uniqueId, so the commit
 *        still reaches it after a sibling was reordered or removed. Opening is never gated: the
 *        catalog and its help pages are readable without a licence.
 */
void EditorFilter::open(const Dataset& dataset)
{
  SS_ASSERT_LOG(dataset.groupId >= 0 && dataset.datasetId >= 0);

  m_dialogUniqueId = dataset.uniqueId;
  Q_EMIT m_editor.openFilterEditor(
    dataset.groupId, dataset.datasetId, dataset.title, dataset.filter, dataset.filterParams);
}

/**
 * @brief Opens the dialog for the dataset a menu or a diagram block was opened on.
 */
void EditorFilter::openFor(int groupId, int datasetId)
{
  Dataset dataset;
  if (m_editor.m_forms.datasetFor(groupId, datasetId, dataset))
    open(dataset);
}

//--------------------------------------------------------------------------------------------------
// Committing the dialog
//--------------------------------------------------------------------------------------------------

/**
 * @brief Finds the dataset the dialog was opened for: by the uniqueId captured at open, or by
 *        the positional ids when it had none. False when that dataset no longer exists.
 */
bool EditorFilter::resolveTarget(int& groupId, int& datasetId, Dataset& out) const
{
  for (const auto& group : m_model.groups())
    for (const auto& candidate : group.datasets)
      if (m_dialogUniqueId >= 0 && candidate.uniqueId == m_dialogUniqueId) {
        groupId   = candidate.groupId;
        datasetId = candidate.datasetId;
      }

  if (!m_editor.m_forms.datasetFor(groupId, datasetId, out))
    return false;

  return m_dialogUniqueId < 0 || out.uniqueId == m_dialogUniqueId;
}

/**
 * @brief Writes the dialog's result into the dataset it was opened for. Setting or changing a
 *        filter needs an entitlement and raises the Pro intent without one; clearing never does
 *        (spec 0133 R11). False means nothing was written. The write skips the tree rebuild,
 *        so groupDataChanged is what redraws the overview diagram's filter block.
 */
bool EditorFilter::commit(int groupId,
                          int datasetId,
                          const QString& filter,
                          const QVariantMap& params)
{
  Dataset before;
  if (!resolveTarget(groupId, datasetId, before))
    return false;

  auto updated         = before;
  updated.filter       = filter.trimmed();
  updated.filterParams = updated.filter.isEmpty() ? QVariantMap() : params;
  if (updated.filter == before.filter && updated.filterParams == before.filterParams)
    return true;

  if (SerialStudio::authorsFilter(before, updated) && !Core::License::activated()) {
    Core::License::requestProFeature(QStringLiteral("dataset.filters"));
    return false;
  }

  QString error;
  const auto json = QJsonObject::fromVariantMap(updated.filterParams);
  if (!updated.filter.isEmpty() && !makeFilterChannel(updated.filter, json, error))
    return false;

  m_model.updateDataset(groupId, datasetId, updated, false);

  auto& selected = m_editor.m_selectedDataset;
  if (selected.groupId == groupId && selected.datasetId == datasetId) {
    selected.filter       = updated.filter;
    selected.filterParams = updated.filterParams;
  }

  for (auto it = m_editor.m_datasetItems.begin(); it != m_editor.m_datasetItems.end(); ++it) {
    if (it.value().groupId != groupId || it.value().datasetId != datasetId)
      continue;

    it.value().filter       = updated.filter;
    it.value().filterParams = updated.filterParams;
    break;
  }

  pipelineModules().frameBuilder.syncFromProjectModel();
  Q_EMIT m_model.groupDataChanged();
  return true;
}

}  // namespace DataModel
