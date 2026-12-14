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

#include "ProjectEditor/EditorInspection.h"

#include <QItemSelectionModel>

#include "ProjectEditor/ProjectEditor.h"

namespace DataModel {

//--------------------------------------------------------------------------------------------------
// Construction and state
//--------------------------------------------------------------------------------------------------

/**
 * @brief Binds the facade; inspection starts off with nothing held.
 */
EditorInspection::EditorInspection(ProjectEditor& editor)
  : m_editor(editor), m_heldView(ProjectEditor::ProjectView), m_active(false)
{}

/**
 * @brief Whether the overview page asked to hold the view.
 */
bool EditorInspection::active() const noexcept
{
  return m_active;
}

/**
 * @brief The view the selection asked for while held; ProjectView when nothing is inspected.
 */
int EditorInspection::heldView() const noexcept
{
  return m_heldView;
}

/**
 * @brief The view whose form and selection are live: the held one while the overview page
 *        holds the view, @p currentView otherwise. Form refreshes and the selection restore
 *        after a tree rebuild read this, never the bare current view.
 */
int EditorInspection::contentView(const int currentView) const noexcept
{
  if (m_active && currentView == ProjectEditor::ProjectView)
    return m_heldView;

  return currentView;
}

//--------------------------------------------------------------------------------------------------
// Transitions
//--------------------------------------------------------------------------------------------------

/**
 * @brief Whether the overview's inspector has a form for @p view. A view it cannot show (a
 *        script, a table, a sink) must open as a page, or "Edit Frame Parser" on the overview
 *        would do nothing while a block is inspected.
 */
bool EditorInspection::hasForm(const int view) noexcept
{
  return view == ProjectEditor::ProjectView || view == ProjectEditor::GroupView
      || view == ProjectEditor::DatasetView || view == ProjectEditor::ActionView
      || view == ProjectEditor::SourceView || view == ProjectEditor::OutputWidgetView;
}

/**
 * @brief Holds @p requestedView instead of opening it when inspection applies; returns true
 *        when the view change was consumed. A view with no inspector form ends inspection.
 */
bool EditorInspection::divert(const int currentView, const int requestedView)
{
  if (!m_active || currentView != ProjectEditor::ProjectView)
    return false;

  if (!hasForm(requestedView)) {
    m_active   = false;
    m_heldView = ProjectEditor::ProjectView;
    Q_EMIT m_editor.inspectionChanged();
    return false;
  }

  if (m_heldView != requestedView) {
    m_heldView = requestedView;
    Q_EMIT m_editor.inspectionChanged();
  }

  Q_EMIT m_editor.selectedTextChanged();
  return true;
}

/**
 * @brief Forgets the held view without opening it: the overview page deselected its block.
 */
void EditorInspection::clear()
{
  if (m_heldView == ProjectEditor::ProjectView)
    return;

  m_heldView = ProjectEditor::ProjectView;
  Q_EMIT m_editor.inspectionChanged();
  Q_EMIT m_editor.editableOptionsChanged();
}

/**
 * @brief Holds the view of the tree's current item when nothing is held: selecting the item
 *        that is already current raises no selection change, so a block clicked again after
 *        a deselect would otherwise show no form.
 */
void EditorInspection::resync()
{
  if (!m_active || m_heldView != ProjectEditor::ProjectView || !m_editor.m_selectionModel)
    return;

  const auto current = m_editor.m_selectionModel->currentIndex();
  if (current.isValid())
    m_editor.m_selection.onCurrentSelectionChanged(current, QModelIndex());
}

/**
 * @brief Starts or ends inspection. Ending it opens the held view, so a click on the tree row
 *        that is already current still leaves the overview page.
 */
void EditorInspection::setActive(const bool active)
{
  if (m_active == active)
    return;

  const int held = m_heldView;
  m_active       = active;
  m_heldView     = ProjectEditor::ProjectView;
  Q_EMIT m_editor.inspectionChanged();

  if (!active && held != ProjectEditor::ProjectView)
    m_editor.setCurrentView(static_cast<ProjectEditor::CurrentView>(held));
}

}  // namespace DataModel
