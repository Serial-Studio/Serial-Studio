/*
 * Serial Studio
 * https://serial-studio.com/
 *
 * Copyright (C) 2020–2025 Alex Spataru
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

#include <QJsonObject>
#include <QString>
#include <QVector>

namespace API {

/**
 * @brief One command parameter that names a file-system path, and whether the target may be
 *        missing (a save destination) or has to exist already (an input file).
 */
struct PathParamPolicy {
  QString name;
  bool allowMissing;
};

[[nodiscard]] bool isPathAllowed(const QString& filePath, bool allowNonexistent = false);
[[nodiscard]] QVector<PathParamPolicy> declaredPathParams(const QString& command);
[[nodiscard]] QString disallowedSourceSetting(const QString& command, const QJsonObject& params);

}  // namespace API
