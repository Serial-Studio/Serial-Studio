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

//
// Fusion's outer box (padding 9, title row above the frame). The app's panes and dialogs carry
// margins tuned to that padding, so a different value leaves their content short of the frame.
//
T.GroupBox {
  id: root

  padding: 9
  spacing: 6
  topPadding: padding + (implicitLabelWidth > 0 ? Math.max(implicitLabelHeight, Math.ceil(titleMetrics.height)) + spacing : 0)
  implicitWidth: Math.max(implicitBackgroundWidth + leftInset + rightInset,
                          implicitContentWidth + leftPadding + rightPadding,
                          implicitLabelWidth + leftPadding + rightPadding)
  implicitHeight: Math.max(implicitBackgroundHeight + topInset + bottomInset,
                           implicitContentHeight + topPadding + bottomPadding)

  FontMetrics {
    id: titleMetrics

    font: root.font
  }

  label: Text {
    x: 2
    text: root.title
    elide: Text.ElideRight
    width: root.availableWidth
    color: Cpp_ThemeManager.colors["placeholder_text"]
    font: Cpp_Misc_CommonFonts.customUiFont(0.85, true)
  }

  background: Rectangle {
    radius: 8
    border.width: 1
    width: parent.width
    color: Cpp_ThemeManager.colors["groupbox_background"]
    border.color: Cpp_ThemeManager.colors["groupbox_border"]
    y: root.topPadding - root.bottomPadding
    height: parent.height - root.topPadding + root.bottomPadding
  }
}
