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
// Fusion's outer box (padding 6, 20x20 floor). Unchecked is clear, hover a faint wash of the
// text colour, checked a thin ring over a light grey wash that keeps coloured icons legible.
//
T.ToolButton {
  id: root

  padding: 6
  spacing: 6
  icon.width: 16
  icon.height: 16
  hoverEnabled: true
  icon.color: enabled || opacity < 1 ? Cpp_ThemeManager.colors["text"]
                                     : Cpp_ThemeManager.colors["placeholder_text"]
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
    color: root.enabled || root.opacity < 1 ? Cpp_ThemeManager.colors["text"]
                                            : Cpp_ThemeManager.colors["placeholder_text"]
  }

  background: Rectangle {
    radius: 5
    implicitWidth: 20
    implicitHeight: 20
    border.width: root.visualFocus ? 2 : (root.checked ? 1 : 0)
    border.color: root.visualFocus ? Cpp_ThemeManager.colors["highlight"]
                                   : Qt.alpha(Cpp_ThemeManager.colors["text"], 0.25)
    color: {
      if (root.checked)
        return Qt.alpha(Cpp_ThemeManager.colors["text"], root.down ? 0.2 : 0.12)

      if (root.down)
        return Qt.alpha(Cpp_ThemeManager.colors["text"], 0.16)

      return root.hovered && root.enabled ? Qt.alpha(Cpp_ThemeManager.colors["text"], 0.08)
                                          : "transparent"
    }
  }
}
