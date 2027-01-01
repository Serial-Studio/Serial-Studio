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
import QtQuick.Layouts
import QtQuick.Controls

import "../../Widgets" as Widgets

//
// A command of one editor page: a compact button that keeps the registry icon's own colours
//
Widgets.PushButton {
  id: root

  property bool danger: false
  property string iconName: ""
  property string iconCategory: "editor"

  icon.color: "transparent"
  Layout.leftMargin: danger ? 8 : 0
  icon.source: iconName.length > 0 ? Cpp_Misc_IconRegistry.icon(iconCategory, iconName, 16) : ""

  ToolTip.delay: 700
  ToolTip.visible: hovered && ToolTip.text !== ""
}
