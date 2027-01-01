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

T.TextArea {
  id: root

  //
  // Dimming for a disabled control fades; fades stay on under Reduce Motion
  //
  Behavior on opacity {
    NumberAnimation {
      duration: 140
    }
  }

  padding: 8
  selectionColor: Cpp_ThemeManager.colors["highlight"]
  selectedTextColor: Cpp_ThemeManager.colors["highlighted_text"]
  placeholderTextColor: Cpp_ThemeManager.colors["placeholder_text"]
  color: enabled ? Cpp_ThemeManager.colors["text"] : Cpp_ThemeManager.colors["placeholder_text"]
  implicitWidth: Math.max(180, contentWidth + leftPadding + rightPadding)
  implicitHeight: Math.max(60, contentHeight + topPadding + bottomPadding)

  Text {
    font: root.font
    y: root.topPadding
    x: root.leftPadding
    wrapMode: Text.WordWrap
    text: root.placeholderText
    color: root.placeholderTextColor
    visible: !root.length && !root.preeditText
    width: root.width - root.leftPadding - root.rightPadding
  }

  background: Rectangle {
    radius: 5
    color: Cpp_ThemeManager.colors["base"]
    border.width: root.activeFocus ? 2 : 1
    border.color: root.activeFocus ? Cpp_ThemeManager.colors["highlight"] : Cpp_ThemeManager.colors["groupbox_border"]
  }
}
