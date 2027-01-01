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

//
// A round status mark drawn from rectangles: "ok" (check), "off" (dash) or "warn" (bang)
//
Rectangle {
  id: root

  property real size: 22
  property string kind: "ok"

  readonly property real k: size / 22
  readonly property color ink: kind === "off" ? Cpp_ThemeManager.colors["placeholder_text"]
                                              : Cpp_ThemeManager.colors["highlighted_text"]

  radius: size / 2
  implicitWidth: size
  implicitHeight: size
  border.width: kind === "off" ? 1.5 : 0
  border.color: Cpp_ThemeManager.colors["placeholder_text"]
  color: {
    if (kind === "ok")
      return Cpp_ThemeManager.colors["alarm_ok"]

    return kind === "warn" ? Cpp_ThemeManager.colors["alarm_warning"] : "transparent"
  }

  Item {
    rotation: 45
    width: 6 * root.k
    height: 11 * root.k
    anchors.centerIn: parent
    visible: root.kind === "ok"
    anchors.verticalCenterOffset: -root.k

    Rectangle {
      radius: root.k
      color: root.ink
      width: 2 * root.k
      height: parent.height
      anchors.right: parent.right
    }

    Rectangle {
      radius: root.k
      color: root.ink
      height: 2 * root.k
      width: parent.width
      anchors.bottom: parent.bottom
    }
  }

  Rectangle {
    radius: root.k
    color: root.ink
    width: 9 * root.k
    height: 2 * root.k
    anchors.centerIn: parent
    visible: root.kind === "off"
  }

  Column {
    spacing: 2 * root.k
    anchors.centerIn: parent
    visible: root.kind === "warn"

    Rectangle {
      radius: root.k
      color: root.ink
      height: 8 * root.k
      width: 2.4 * root.k
    }

    Rectangle {
      radius: root.k
      color: root.ink
      width: 2.4 * root.k
      height: 2.4 * root.k
    }
  }
}
