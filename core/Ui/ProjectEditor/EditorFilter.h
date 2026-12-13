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

#include <QString>
#include <QVariantMap>

namespace DataModel {

struct Dataset;
class ProjectModel;
class ProjectEditor;

/**
 * @brief The dataset filter dialog's open and commit path (spec 0133): announces the dataset
 *        to the QML dialog, then writes the dialog's result back to that same dataset, behind
 *        the licence rule a filter shares with transforms.
 */
class EditorFilter {
public:
  explicit EditorFilter(ProjectEditor& editor, ProjectModel& model);
  EditorFilter(EditorFilter&&)                 = delete;
  EditorFilter(const EditorFilter&)            = delete;
  EditorFilter& operator=(EditorFilter&&)      = delete;
  EditorFilter& operator=(const EditorFilter&) = delete;

  void open(const Dataset& dataset);
  void openFor(int groupId, int datasetId);
  [[nodiscard]] bool commit(int groupId,
                            int datasetId,
                            const QString& filter,
                            const QVariantMap& params);

private:
  [[nodiscard]] bool resolveTarget(int& groupId, int& datasetId, Dataset& out) const;

private:
  ProjectEditor& m_editor;
  ProjectModel& m_model;
  int m_dialogUniqueId;
};

}  // namespace DataModel
