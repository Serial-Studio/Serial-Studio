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

T.Slider {
  id: root

  //
  // Dimming for a disabled control fades; fades stay on under Reduce Motion
  //
  Behavior on opacity {
    NumberAnimation {
      duration: 140
    }
  }

  hoverEnabled: true
  implicitWidth: Math.max(horizontal ? 160 : 5, implicitHandleWidth + leftPadding + rightPadding)
  implicitHeight: Math.max(horizontal ? 5 : 160, implicitHandleHeight + topPadding + bottomPadding)

  handle: Rectangle {
    radius: 7
    implicitWidth: 14
    implicitHeight: 14
    border.width: root.visualFocus ? 2 : 1
    color: root.pressed ? Cpp_ThemeManager.colors["alternate_base"] : Cpp_ThemeManager.colors["highlighted_text"]
    border.color: root.visualFocus ? Cpp_ThemeManager.colors["highlight"] : Cpp_ThemeManager.colors["groupbox_hard_border"]
    x: root.leftPadding + (root.horizontal ? root.visualPosition * (root.availableWidth - width)
                                           : (root.availableWidth - width) / 2)
    y: root.topPadding + (root.horizontal ? (root.availableHeight - height) / 2
                                          : root.visualPosition * (root.availableHeight - height))
  }

  background: Rectangle {
    radius: 2
    color: Cpp_ThemeManager.colors["mid"]
    width: root.horizontal ? root.availableWidth : 4
    height: root.horizontal ? 4 : root.availableHeight
    x: root.leftPadding + (root.horizontal ? 0 : (root.availableWidth - width) / 2)
    y: root.topPadding + (root.horizontal ? (root.availableHeight - height) / 2 : 0)

    Rectangle {
      radius: 2
      color: root.enabled ? Cpp_ThemeManager.colors["highlight"] : Cpp_ThemeManager.colors["placeholder_text"]
      y: root.horizontal ? 0 : root.visualPosition * parent.height
      width: root.horizontal ? root.position * parent.width : 4
      height: root.horizontal ? 4 : root.position * parent.height
    }
  }
}
