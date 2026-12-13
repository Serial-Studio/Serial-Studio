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

#include "DataModel/Filters/FilterRegistry.h"

#include <QCoreApplication>

#include "Core/SSAssert.h"
#include "DataModel/Filters/ControlFilters.h"
#include "DataModel/Filters/EstimationFilters.h"
#include "DataModel/Filters/FrequencyFilters.h"
#include "DataModel/Filters/SmoothingFilters.h"

//--------------------------------------------------------------------------------------------------
// Catalog
//--------------------------------------------------------------------------------------------------

/**
 * @brief Returns every built-in filter in display order, family by family (spec 0133). The
 *        list is empty in a GPL build, which is how that build offers no filter.
 */
const QList<const DataModel::FilterDescriptor*>& DataModel::datasetFilters()
{
  static const QList<const FilterDescriptor*> s_filters = [] {
    QList<const FilterDescriptor*> list;
    list += smoothingFilters();
    list += frequencyFilters();
    list += estimationFilters();
    list += controlFilters();
    return list;
  }();

  return s_filters;
}

/**
 * @brief Returns the catalog entry with the stable id @p id, or nullptr.
 */
const DataModel::FilterDescriptor* DataModel::datasetFilterById(const QString& id)
{
  if (id.isEmpty())
    return nullptr;

  for (const auto* descriptor : datasetFilters()) {
    SS_ASSERT_LOG(descriptor != nullptr);
    if (descriptor && id == QLatin1StringView(descriptor->id))
      return descriptor;
  }

  return nullptr;
}

//--------------------------------------------------------------------------------------------------
// Families
//--------------------------------------------------------------------------------------------------

/**
 * @brief Returns the stable, untranslated key of a family, as the API reports it.
 */
QString DataModel::filterFamilyKey(FilterFamily family)
{
  switch (family) {
    case FilterFamily::Smoothing:
      return QStringLiteral("smoothing");
    case FilterFamily::Frequency:
      return QStringLiteral("frequency");
    case FilterFamily::Estimation:
      return QStringLiteral("estimation");
    case FilterFamily::Control:
      return QStringLiteral("control");
  }

  return QString();
}

/**
 * @brief Returns the translated heading the filter dialog shows above a family.
 */
QString DataModel::filterFamilyName(FilterFamily family)
{
  switch (family) {
    case FilterFamily::Smoothing:
      return QCoreApplication::translate("DatasetFilters", "Smoothing");
    case FilterFamily::Frequency:
      return QCoreApplication::translate("DatasetFilters", "Frequency");
    case FilterFamily::Estimation:
      return QCoreApplication::translate("DatasetFilters", "Estimation");
    case FilterFamily::Control:
      return QCoreApplication::translate("DatasetFilters", "Control");
  }

  return QString();
}

//--------------------------------------------------------------------------------------------------
// Schema export
//--------------------------------------------------------------------------------------------------

/**
 * @brief Serializes one parameter spec; every filter parameter is a number, so each entry
 *        carries its inclusive bounds.
 */
[[nodiscard]] static QJsonObject filterParamToJson(const DataModel::NativeParamSpec& spec)
{
  SS_ASSERT_LOG(!spec.key.isEmpty());

  const bool integer = spec.type == DataModel::NativeParamType::Int;

  QJsonObject entry;
  entry.insert(QStringLiteral("key"), spec.key);
  entry.insert(QStringLiteral("type"), integer ? QStringLiteral("int") : QStringLiteral("float"));
  entry.insert(QStringLiteral("label"), spec.label);
  entry.insert(QStringLiteral("description"), spec.description);
  entry.insert(QStringLiteral("default"), spec.defaultValue);
  entry.insert(QStringLiteral("min"), spec.minValue);
  entry.insert(QStringLiteral("max"), spec.maxValue);
  return entry;
}

/**
 * @brief Returns the catalog as [{id, name, description, family, needsRate}, ...].
 */
QJsonArray DataModel::datasetFilterCatalog()
{
  QJsonArray catalog;
  for (const auto* descriptor : datasetFilters()) {
    SS_ASSERT_LOG(descriptor != nullptr);
    if (!descriptor)
      continue;

    QJsonObject entry;
    entry.insert(QStringLiteral("id"), QString::fromLatin1(descriptor->id));
    entry.insert(QStringLiteral("name"), trFilter(descriptor->name));
    entry.insert(QStringLiteral("description"), trFilter(descriptor->description));
    entry.insert(QStringLiteral("family"), filterFamilyKey(descriptor->family));
    entry.insert(QStringLiteral("needsRate"), descriptor->needsRate);
    catalog.append(entry);
  }

  return catalog;
}

/**
 * @brief Returns one filter's parameter schema, or an empty object for an unknown id.
 */
QJsonObject DataModel::datasetFilterSchema(const QString& id)
{
  const auto* descriptor = datasetFilterById(id);
  if (!descriptor)
    return QJsonObject();

  QJsonArray params;
  const auto specs = descriptor->params();
  for (const auto& spec : specs)
    params.append(filterParamToJson(spec));

  QJsonObject schema;
  schema.insert(QStringLiteral("id"), id);
  schema.insert(QStringLiteral("name"), trFilter(descriptor->name));
  schema.insert(QStringLiteral("description"), trFilter(descriptor->description));
  schema.insert(QStringLiteral("family"), filterFamilyKey(descriptor->family));
  schema.insert(QStringLiteral("params"), params);
  return schema;
}

/**
 * @brief Builds the params object holding every schema default of @p descriptor.
 */
QJsonObject DataModel::datasetFilterDefaults(const FilterDescriptor& descriptor)
{
  SS_ASSERT(descriptor.params != nullptr, return {});

  QJsonObject defaults;
  const auto specs = descriptor.params();
  for (const auto& spec : specs)
    defaults.insert(spec.key, spec.defaultValue);

  SS_ASSERT_LOG(defaults.size() == specs.size());
  return defaults;
}

//--------------------------------------------------------------------------------------------------
// Factory
//--------------------------------------------------------------------------------------------------

/**
 * @brief Builds the per-dataset channel for filter @p id with @p params. Returns nothing with
 *        @p error set for an unknown id or invalid parameters; this is the only place a
 *        filter's buffers are allocated.
 */
std::optional<DataModel::FilterChannel> DataModel::makeFilterChannel(const QString& id,
                                                                     const QJsonObject& params,
                                                                     QString& error)
{
  const auto* descriptor = datasetFilterById(id);
  if (!descriptor) {
    error = QCoreApplication::translate("DatasetFilters",
                                        "This version of Serial Studio has no filter named \"%1\".")
              .arg(id);
    return std::nullopt;
  }

  SS_ASSERT(descriptor->make != nullptr, return std::nullopt);

  auto filter = descriptor->make(params, error);
  if (!filter)
    return std::nullopt;

  return std::optional<FilterChannel>(std::in_place, *descriptor, std::move(filter));
}
