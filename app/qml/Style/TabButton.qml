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

//
// Fusion's outer box; the open tab is a grey pill that stops short of the tab's bottom edge,
// because call sites make the tab 3 px taller than the bar to overlap the frame below
//
T.TabButton {
  id: root

  spacing: 6
  topPadding: 2
  icon.width: 16
  icon.height: 16
  bottomPadding: 6
  hoverEnabled: true
  horizontalPadding: 4
  icon.color: Cpp_ThemeManager.colors["text"]
  implicitWidth: Math.max(implicitBackgroundWidth + leftInset + rightInset,
                          implicitContentWidth + leftPadding + rightPadding)
  implicitHeight: Math.max(implicitBackgroundHeight + topInset + bottomInset,
                           implicitContentHeight + topPadding + bottomPadding)

  contentItem: IconLabel {
    text: root.text
    font: root.font
    icon: root.icon
    spacing: root.spacing
    display: root.display
    mirrored: root.mirrored
    color: Cpp_ThemeManager.colors["text"]
    opacity: root.checked ? 1 : (root.enabled ? 0.7 : 0.4)
  }

  background: Rectangle {
    y: 1
    radius: 5
    implicitHeight: 21
    height: root.height - 5
    border.width: root.visualFocus ? 2 : (root.checked ? 1 : 0)
    border.color: root.visualFocus ? Cpp_ThemeManager.colors["highlight"]
                                   : Qt.alpha(Cpp_ThemeManager.colors["text"], 0.2)
    color: {
      if (root.checked)
        return Qt.alpha(Cpp_ThemeManager.colors["text"], 0.12)

      return root.hovered ? Qt.alpha(Cpp_ThemeManager.colors["text"], 0.06) : "transparent"
    }
  }
}
