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

pragma ComponentBehavior: Bound

import QtQuick

//
// Drop targets of a DockArea drag (spec 0135): one rectangle per edge, in the area's own
// coordinates, with the one under the pointer marked.
//
Item {
  id: root

  property var targets: []
  property string hoverEdge: ""

  Repeater {
    model: root.targets

    delegate: Rectangle {
      id: zone

      required property var modelData
      readonly property bool hovered: modelData.edge === root.hoverEdge

      radius: 3
      x: modelData.x + 3
      y: modelData.y + 3
      border.width: hovered ? 2 : 1
      width: Math.max(0, modelData.width - 6)
      height: Math.max(0, modelData.height - 6)
      border.color: Cpp_ThemeManager.colors["highlight"]
      color: Qt.alpha(Cpp_ThemeManager.colors["highlight"], hovered ? 0.35 : 0.12)
    }
  }
}
