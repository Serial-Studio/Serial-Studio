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

namespace DataModel {

class ProjectEditor;

/**
 * @brief Inspection state of the overview page (spec 0134): while active and the overview is
 *        the current view, a selection that would open another view is held instead, so the
 *        page's inspector can show that item's form beside the diagram. Views are carried as
 *        int because the enum is nested in the facade.
 */
class EditorInspection {
public:
  explicit EditorInspection(ProjectEditor& editor);
  EditorInspection(EditorInspection&&)                 = delete;
  EditorInspection(const EditorInspection&)            = delete;
  EditorInspection& operator=(EditorInspection&&)      = delete;
  EditorInspection& operator=(const EditorInspection&) = delete;

  [[nodiscard]] bool active() const noexcept;
  [[nodiscard]] int heldView() const noexcept;
  [[nodiscard]] int contentView(int currentView) const noexcept;
  [[nodiscard]] bool divert(int currentView, int requestedView);

  [[nodiscard]] static bool hasForm(int view) noexcept;

  void clear();
  void resync();
  void setActive(bool active);

private:
  ProjectEditor& m_editor;
  int m_heldView;
  bool m_active;
};

}  // namespace DataModel
