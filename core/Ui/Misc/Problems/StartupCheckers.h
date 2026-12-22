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

namespace Misc {
class ProblemCenter;
}  // namespace Misc

namespace Misc::StartupCheckers {

/**
 * @brief Registers the two launch checkers with @p center (spec 0137): a start that took longer
 *        than the startup recorder's threshold, and a workspace folder that could not be used so
 *        the session works from a temporary one. The center is passed in, so this family adds no
 *        singleton reach. Called once from ProblemCenter::setupExternalConnections().
 */
void registerAll(Misc::ProblemCenter& center);

/**
 * @brief Asks the registered center for one run when the start that just finished was slow or
 *        fell back to a temporary workspace; neither fact changes a project, so no other trigger
 *        would surface it. A normal start runs nothing.
 */
void startupFinished();

}  // namespace Misc::StartupCheckers
