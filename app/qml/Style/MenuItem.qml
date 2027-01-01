/*
 * Serial Studio
 * https://serial-studio.com/
 *
 * Copyright (C) 2020-2026 Alex Spataru
 *
 * SPDX-License-Identifier: GPL-3.0-or-later OR LicenseRef-SerialStudio-Commercial
 */

import QtQuick
import QtQuick.Templates as T
import QtQuick.Controls.impl

T.MenuItem {
  id: root

  readonly property color styleInk: !enabled ? Cpp_ThemeManager.colors["placeholder_text"]
                               : highlighted ? Cpp_ThemeManager.colors["highlighted_text"] : Cpp_ThemeManager.colors["text"]

  spacing: 8
  padding: 3
  icon.width: 16
  leftPadding: 10
  icon.height: 16
  rightPadding: 10
  icon.color: styleInk
  implicitHeight: Math.max(24, implicitContentHeight + topPadding + bottomPadding)
  implicitWidth: implicitContentWidth + leftPadding + rightPadding + (subMenu ? 16 : 0)

  contentItem: IconLabel {
    text: root.text
    font: root.font
    icon: root.icon
    color: root.styleInk
    spacing: root.spacing
    display: root.display
    mirrored: root.mirrored
    alignment: Qt.AlignLeft
    leftPadding: root.checkable ? 20 : 0
  }

  indicator: Text {
    text: "\u2713"
    x: root.leftPadding
    color: root.styleInk
    visible: root.checked
    y: (root.height - height) / 2
  }

  arrow: Text {
    text: "\u203A"
    color: root.styleInk
    visible: root.subMenu
    y: (root.height - height) / 2
    x: root.width - width - root.rightPadding
  }

  background: Rectangle {
    radius: 5
    color: root.highlighted && root.enabled ? Cpp_ThemeManager.colors["highlight"] : "transparent"
  }
}
