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

#include "ProjectEditor/Editors/ParameterForm.h"

#include <QJsonArray>
#include <QJsonDocument>
#include <QStandardItem>

#include "Core/IconRegistry.h"
#include "Core/SerialStudio.h"
#include "Core/Services.h"
#include "Core/SSAssert.h"
#include "ProjectEditor/ProjectEditor.h"

/**
 * @brief Builds the section header row of a parameter form, with the form's icon and @p title.
 */
QStandardItem* DataModel::ParameterForm::headerRow(const QString& title)
{
  SS_ASSERT_LOG(!title.isEmpty());

  auto* header = new QStandardItem();
  header->setData(ProjectEditor::SectionHeader, ProjectEditor::WidgetType);
  header->setData(title, ProjectEditor::PlaceholderValue);
  auto& registry = Core::services().iconRegistry;
  header->setData(registry.iconById(QStringLiteral("editor/widget"), 16),
                  ProjectEditor::ParameterIcon);
  return header;
}

/**
 * @brief Builds the editable form row for @p spec showing @p stored, or the spec's default when
 *        nothing is stored: the one mapping from a parameter's type to its editor widget, used
 *        by the Built-In parser pane and the dataset filter dialog (spec 0133).
 */
QStandardItem* DataModel::ParameterForm::parameterRow(const NativeParamSpec& spec,
                                                      const QJsonValue& stored)
{
  SS_ASSERT_LOG(!spec.key.isEmpty());

  auto* item = new QStandardItem();
  item->setEditable(true);
  item->setData(true, ProjectEditor::Active);
  item->setData(spec.key, ProjectEditor::ParameterKey);
  item->setData(spec.label, ProjectEditor::ParameterName);
  item->setData(spec.description, ProjectEditor::ParameterDescription);

  switch (spec.type) {
    case NativeParamType::Enum: {
      item->setData(ProjectEditor::ComboBox, ProjectEditor::WidgetType);
      item->setData(spec.optionLabels, ProjectEditor::ComboBoxData);
      const auto idx = spec.optionValues.indexOf(stored.toString());
      const auto def = spec.optionValues.indexOf(spec.defaultValue.toString());
      item->setData(static_cast<int>(idx >= 0 ? idx : qMax<qsizetype>(0, def)),
                    ProjectEditor::EditableValue);
      break;
    }
    case NativeParamType::Bool:
      item->setData(ProjectEditor::CheckBox, ProjectEditor::WidgetType);
      item->setData(stored.toBool(spec.defaultValue.toBool()), ProjectEditor::EditableValue);
      break;
    case NativeParamType::Int:
      item->setData(ProjectEditor::IntField, ProjectEditor::WidgetType);
      item->setData(stored.toInt(spec.defaultValue.toInt()), ProjectEditor::EditableValue);
      if (spec.minValue < spec.maxValue) {
        item->setData(spec.minValue, ProjectEditor::MinValue);
        item->setData(spec.maxValue, ProjectEditor::MaxValue);
      }
      break;
    case NativeParamType::Float:
      item->setData(ProjectEditor::FloatField, ProjectEditor::WidgetType);
      item->setData(SerialStudio::toDouble(stored, SerialStudio::toDouble(spec.defaultValue)),
                    ProjectEditor::EditableValue);
      if (spec.minValue < spec.maxValue) {
        item->setData(spec.minValue, ProjectEditor::MinValue);
        item->setData(spec.maxValue, ProjectEditor::MaxValue);
      }
      break;
    case NativeParamType::Json: {
      const auto array = stored.isArray() ? stored.toArray() : spec.defaultValue.toArray();
      const auto text  = QString::fromUtf8(QJsonDocument(array).toJson(QJsonDocument::Compact));
      item->setData(ProjectEditor::TextField, ProjectEditor::WidgetType);
      item->setData(text, ProjectEditor::EditableValue);
      break;
    }
    case NativeParamType::Char:
    case NativeParamType::String:
      item->setData(ProjectEditor::TextField, ProjectEditor::WidgetType);
      item->setData(stored.toString(spec.defaultValue.toString()), ProjectEditor::EditableValue);
      item->setData(spec.defaultValue.toString(), ProjectEditor::PlaceholderValue);
      break;
  }

  return item;
}
