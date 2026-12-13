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

#pragma once

#include <optional>
#include <QJsonArray>
#include <QJsonObject>
#include <QList>
#include <QString>

#include "DataModel/Filters/DatasetFilter.h"

namespace DataModel {

[[nodiscard]] const QList<const FilterDescriptor*>& datasetFilters();
[[nodiscard]] const FilterDescriptor* datasetFilterById(const QString& id);

[[nodiscard]] QString filterFamilyKey(FilterFamily family);
[[nodiscard]] QString filterFamilyName(FilterFamily family);

[[nodiscard]] QJsonArray datasetFilterCatalog();
[[nodiscard]] QJsonObject datasetFilterSchema(const QString& id);
[[nodiscard]] QJsonObject datasetFilterDefaults(const FilterDescriptor& descriptor);

[[nodiscard]] std::optional<FilterChannel> makeFilterChannel(const QString& id,
                                                             const QJsonObject& params,
                                                             QString& error);

}  // namespace DataModel
