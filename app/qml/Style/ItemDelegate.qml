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

T.ItemDelegate {
  id: root

  readonly property color styleInk: enabled ? Cpp_ThemeManager.colors["text"]
                                            : Cpp_ThemeManager.colors["placeholder_text"]

  spacing: 8
  padding: 3
  icon.width: 16
  leftPadding: 10
  icon.height: 16
  rightPadding: 10
  hoverEnabled: true
  icon.color: styleInk
  implicitWidth: implicitContentWidth + leftPadding + rightPadding
  implicitHeight: Math.max(24, implicitContentHeight + topPadding + bottomPadding)

  contentItem: IconLabel {
    text: root.text
    font: root.font
    icon: root.icon
    color: root.styleInk
    spacing: root.spacing
    display: root.display
    alignment: Qt.AlignLeft
  }

  background: Rectangle {
    radius: 5
    color: {
      if (root.highlighted || root.down)
        return Qt.alpha(Cpp_ThemeManager.colors["text"], root.down ? 0.2 : 0.12)

      return root.hovered ? Qt.alpha(Cpp_ThemeManager.colors["text"], 0.06) : "transparent"
    }
  }
}
