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

import QtQuick
import QtQuick.Layouts
import QtQuick.Controls

// Project table row: flat, with a hover wash and a 1-px bottom border.
Rectangle {
  id: row

  //
  // Theme passthroughs that save callers the long `Cpp_ThemeManager.colors[...]`
  // lookups when wiring the cells.
  //
  readonly property color separatorColor: Cpp_ThemeManager.colors["groupbox_border"]
  readonly property color textColor: Cpp_ThemeManager.colors["text"]
  readonly property color highlightColor: Cpp_ThemeManager.colors["highlight"]
  readonly property color headerTopColor: Cpp_ThemeManager.colors["table_bg_header_top"]
  readonly property color headerBottomColor: Cpp_ThemeManager.colors["table_bg_header_bottom"]
  readonly property color headerTextColor: Cpp_ThemeManager.colors["table_fg_header"]

  property int rowHeight: 30

  //
  // Default sizing: picks up the parent ListView's width and the standard
  // 30-px row height.
  //
  width: ListView.view ? ListView.view.width : 0
  implicitHeight: rowHeight
  color: _hover.hovered ? Qt.alpha(Cpp_ThemeManager.colors["text"], 0.06) : "transparent"

  HoverHandler {
    id: _hover
  }

  //
  // 1-px bottom border separating this row from the next.
  //
  Rectangle {
    height: 1
    width: parent.width
    color: row.separatorColor
    anchors.bottom: parent.bottom
  }
}
