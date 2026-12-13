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

#include "ProjectEditor/Editors/DatasetFilterModel.h"

#include <QFile>
#include <QStandardItem>

#include "Core/SerialStudio.h"
#include "Core/Services.h"
#include "Core/SSAssert.h"
#include "Core/Translator.h"
#include "DataModel/Filters/FilterRegistry.h"
#include "ProjectEditor/Editors/ParameterForm.h"
#include "ProjectEditor/ProjectEditor.h"

//--------------------------------------------------------------------------------------------------
// Constructor
//--------------------------------------------------------------------------------------------------

/**
 * @brief Builds an empty working copy (no filter selected) and follows language changes.
 */
DataModel::DatasetFilterModel::DatasetFilterModel(QObject* parent)
  : QObject(parent), m_parameterModel(nullptr), m_translator(Core::services().translator)
{
  connect(&m_translator,
          &Misc::Translator::languageChanged,
          this,
          &DatasetFilterModel::onLanguageChanged);

  rebuildParameterModel();
}

//--------------------------------------------------------------------------------------------------
// Property getters
//--------------------------------------------------------------------------------------------------

/**
 * @brief Returns why the current values cannot be applied; empty when they can.
 */
QString DataModel::DatasetFilterModel::error() const
{
  return m_error;
}

/**
 * @brief Returns the selected filter's id; empty means the dataset has no filter.
 */
QString DataModel::DatasetFilterModel::filterId() const
{
  return m_filterId;
}

/**
 * @brief Returns the parameter values as the dataset stores them.
 */
QVariantMap DataModel::DatasetFilterModel::params() const
{
  return m_params.toVariantMap();
}

/**
 * @brief Returns the selected filter's translated name, or empty with no filter selected.
 */
QString DataModel::DatasetFilterModel::filterName() const
{
  const auto* selected = descriptor();
  return selected ? trFilter(selected->name) : QString();
}

/**
 * @brief Lists the catalog in display order, one map per filter: id, name, description, the
 *        family key and its translated name. Empty in a build without the Pro modules.
 */
QVariantList DataModel::DatasetFilterModel::catalog() const
{
  QVariantList list;
  for (const auto* entry : datasetFilters()) {
    QVariantMap row;
    row.insert(QStringLiteral("id"), QString::fromLatin1(entry->id));
    row.insert(QStringLiteral("name"), trFilter(entry->name));
    row.insert(QStringLiteral("description"), trFilter(entry->description));
    row.insert(QStringLiteral("family"), filterFamilyKey(entry->family));
    row.insert(QStringLiteral("familyName"), filterFamilyName(entry->family));
    list.append(row);
  }

  return list;
}

/**
 * @brief Returns the number of parameter rows, the section header excluded.
 */
int DataModel::DatasetFilterModel::parameterCount() const
{
  return m_parameterModel ? qMax(0, m_parameterModel->rowCount() - 1) : 0;
}

/**
 * @brief Returns the Markdown help page bundled for the selected filter, its one-line
 *        description when the page is missing, or nothing with no filter selected.
 */
QString DataModel::DatasetFilterModel::documentation() const
{
  const auto* selected = descriptor();
  if (!selected)
    return QString();

  QFile file(QStringLiteral(":/scripts/filters/%1.md").arg(QString::fromLatin1(selected->id)));
  if (file.open(QFile::ReadOnly | QFile::Text))
    return QString::fromUtf8(file.readAll());

  return trFilter(selected->description);
}

/**
 * @brief Returns the parameter form model of the selected filter.
 */
QAbstractItemModel* DataModel::DatasetFilterModel::parameterModel() const
{
  return m_parameterModel;
}

//--------------------------------------------------------------------------------------------------
// Public slots
//--------------------------------------------------------------------------------------------------

/**
 * @brief Selects filter @p id and starts it from its default parameters; an empty id selects
 *        no filter.
 */
void DataModel::DatasetFilterModel::setFilterId(const QString& id)
{
  if (id == m_filterId)
    return;

  load(id, QVariantMap());
}

/**
 * @brief Loads a dataset's stored filter into the working copy. Parameters the stored map
 *        lacks take their defaults, a fractional value of an integer parameter is rounded so
 *        the form row and the working copy hold one number, and an id this build does not
 *        know is kept and reported, so opening the dialog never drops a newer filter.
 */
void DataModel::DatasetFilterModel::load(const QString& id, const QVariantMap& params)
{
  m_filterId = id.trimmed();
  m_params   = QJsonObject();

  const auto* selected = descriptor();
  if (selected) {
    m_params          = datasetFilterDefaults(*selected);
    const auto stored = QJsonObject::fromVariantMap(params);
    for (auto it = stored.constBegin(); it != stored.constEnd(); ++it)
      if (m_params.contains(it.key()) && it.value().isDouble())
        m_params.insert(it.key(), it.value());

    const auto specs = selected->params();
    for (const auto& spec : specs)
      if (spec.type == NativeParamType::Int)
        m_params.insert(spec.key, qRound(SerialStudio::toDouble(m_params.value(spec.key))));
  }

  rebuildParameterModel();
  validate();
  Q_EMIT filterIdChanged();
  Q_EMIT paramsChanged();
}

//--------------------------------------------------------------------------------------------------
// Private slots
//--------------------------------------------------------------------------------------------------

/**
 * @brief Re-reads every translated string: the catalog, the form labels and the verdict.
 */
void DataModel::DatasetFilterModel::onLanguageChanged()
{
  rebuildParameterModel();
  validate();
  Q_EMIT catalogChanged();
  Q_EMIT filterIdChanged();
}

/**
 * @brief Takes one edited form row into the working copy and re-checks the combination.
 */
void DataModel::DatasetFilterModel::onItemChanged(QStandardItem* item)
{
  SS_ASSERT(item != nullptr, return);

  const auto* selected = descriptor();
  const QString key    = item->data(ProjectEditor::ParameterKey).toString();
  if (!selected || key.isEmpty())
    return;

  const auto specs = selected->params();
  for (const auto& spec : specs) {
    if (spec.key != key)
      continue;

    const auto value = item->data(ProjectEditor::EditableValue);
    if (spec.type == NativeParamType::Int)
      m_params.insert(key, value.toInt());
    else
      m_params.insert(key, SerialStudio::toDouble(value));

    break;
  }

  validate();
  Q_EMIT paramsChanged();
}

//--------------------------------------------------------------------------------------------------
// Private helpers
//--------------------------------------------------------------------------------------------------

/**
 * @brief Returns the catalog entry of the selected filter, or null for none or an unknown id.
 */
const DataModel::FilterDescriptor* DataModel::DatasetFilterModel::descriptor() const
{
  return m_filterId.isEmpty() ? nullptr : datasetFilterById(m_filterId);
}

/**
 * @brief Rebuilds the parameter form from the selected filter's schema and the working copy.
 */
void DataModel::DatasetFilterModel::rebuildParameterModel()
{
  auto* model = new CustomModel(this);
  connect(model, &CustomModel::itemChanged, this, &DatasetFilterModel::onItemChanged);
  model->appendRow(ParameterForm::headerRow(tr("Parameters")));

  const auto* selected = descriptor();
  const auto specs     = selected ? selected->params() : QList<NativeParamSpec>();
  for (const auto& spec : specs)
    model->appendRow(ParameterForm::parameterRow(spec, m_params.value(spec.key)));

  auto* previous   = m_parameterModel;
  m_parameterModel = model;
  Q_EMIT parameterModelChanged();

  if (previous) {
    previous->disconnect(this);
    previous->deleteLater();
  }
}

/**
 * @brief Builds the selected filter from the working copy, exactly as the pipeline will, and
 *        keeps its refusal as the verdict. No filter selected is always valid.
 */
void DataModel::DatasetFilterModel::validate()
{
  QString error;
  if (!m_filterId.isEmpty())
    (void)makeFilterChannel(m_filterId, m_params, error);

  if (error == m_error)
    return;

  m_error = error;
  Q_EMIT errorChanged();
}
