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
// Fusion's outer box (padding 4, 80x24 floor) with 12 px of extra width around a long label.
// A control the call site already fades (opacity < 1) keeps its ink, so it is not dimmed twice.
//
T.Button {
  id: root

  //
  // Dimming for a disabled control fades; fades stay on under Reduce Motion
  //
  Behavior on opacity {
    NumberAnimation {
      duration: 140
    }
  }

  readonly property color styleInk: !enabled && opacity === 1 ? Cpp_ThemeManager.colors["placeholder_text"]
                                  : highlighted ? Cpp_ThemeManager.colors["highlighted_text"]
                                  : Cpp_ThemeManager.colors["text"]

  spacing: 6
  padding: 4
  icon.width: 16
  icon.height: 16
  hoverEnabled: true
  icon.color: styleInk
  implicitWidth: Math.max(implicitBackgroundWidth + leftInset + rightInset,
                          implicitContentWidth + leftPadding + rightPadding + 12)
  implicitHeight: Math.max(implicitBackgroundHeight + topInset + bottomInset,
                           implicitContentHeight + topPadding + bottomPadding)

  contentItem: IconLabel {
    text: root.text
    font: root.font
    icon: root.icon
    color: root.styleInk
    spacing: root.spacing
    display: root.display
    mirrored: root.mirrored
  }

  background: Rectangle {
    radius: 5
    implicitWidth: 80
    implicitHeight: 24
    border.width: root.visualFocus ? 2 : (root.highlighted || (root.flat && !root.checked) ? 0 : 1)
    border.color: {
      if (root.visualFocus)
        return root.highlighted ? Cpp_ThemeManager.colors["text"] : Cpp_ThemeManager.colors["highlight"]

      if (root.checked)
        return Qt.alpha(Cpp_ThemeManager.colors["text"], 0.25)

      return Cpp_ThemeManager.colors["groupbox_border"]
    }
    color: {
      if (root.highlighted) {
        if (!root.enabled)
          return Cpp_ThemeManager.colors["mid"]

        const base = Cpp_ThemeManager.colors["highlight"]
        return root.down ? Qt.darker(base, 1.18) : root.hovered ? Qt.lighter(base, 1.1) : base
      }

      const rest = root.flat ? "transparent" : Cpp_ThemeManager.colors["groupbox_background"]
      if (root.checked) {
        const tint = Qt.alpha(Cpp_ThemeManager.colors["text"], root.down ? 0.2 : 0.12)
        return root.flat ? tint : Qt.tint(rest, tint)
      }

      if (root.down)
        return root.flat ? Qt.alpha(Cpp_ThemeManager.colors["text"], 0.16) : Cpp_ThemeManager.colors["mid"]

      if (root.hovered && root.enabled)
        return root.flat ? Qt.alpha(Cpp_ThemeManager.colors["text"], 0.08)
                         : Cpp_ThemeManager.colors["alternate_base"]

      return rest
    }
  }
}
