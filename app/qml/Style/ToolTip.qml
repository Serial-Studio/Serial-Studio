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

T.ToolTip {
  id: root

  padding: 6
  margins: 6
  leftPadding: 10
  rightPadding: 10
  y: -implicitHeight - 6
  x: parent ? (parent.width - implicitWidth) / 2 : 0
  implicitWidth: implicitContentWidth + leftPadding + rightPadding
  implicitHeight: implicitContentHeight + topPadding + bottomPadding
  closePolicy: T.Popup.CloseOnEscape | T.Popup.CloseOnPressOutsideParent

  contentItem: Text {
    text: root.text
    font: root.font
    wrapMode: Text.Wrap
    color: Cpp_ThemeManager.colors["tooltip_text"]
  }

  background: Rectangle {
    radius: 6
    border.width: 1
    color: Cpp_ThemeManager.colors["tooltip_base"]
    border.color: Cpp_ThemeManager.colors["groupbox_border"]
  }
}
