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

import QtQuick
import QtQuick.Controls

//
// A Switch that voices Toggle Changed (spec 0087 R16); sets the roles Windows dark mode tints blue
//
Switch {
  id: root

  palette.base: Cpp_ThemeManager.colors["base"]
  palette.button: Cpp_ThemeManager.colors["button"]
  palette.highlight: Cpp_ThemeManager.colors["switch_highlight"]
  onToggled: Cpp_UI_Alarms.playEvent("toggle")
}
