/*
 * Serial Studio
 * https://serial-studio.com/
 *
 * Copyright (C) 2020-2026 Alex Spataru
 *
 * This file is licensed under the Serial Studio Commercial License.
 *
 * For commercial terms, see LICENSES/LicenseRef-SerialStudio-Commercial.txt.
 *
 * SPDX-License-Identifier: LicenseRef-SerialStudio-Commercial
 */

#pragma once

#include <QString>

namespace Sessions {

/**
 * @brief Checks a --session-db argument before the run starts, creating the missing folders. The
 *        file itself is left to the recorder, so a run that records nothing leaves none behind.
 *        On success @p path holds the absolute path; on failure it is untouched and @p error says
 *        why, because the caller ends the process instead of starting a run that is not recorded.
 */
[[nodiscard]] bool prepareSessionDbFile(const QString& argument, QString& path, QString& error);

}  // namespace Sessions
