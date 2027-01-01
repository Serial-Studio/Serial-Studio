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
// Fusion's outer box and sizing rules (120x24 floor, content-sized once a call site swaps the
// background out); colours follow the control's palette so a site can re-tint its field.
//
T.TextField {
  id: root

  //
  // Dimming for a disabled control fades; fades stay on under Reduce Motion
  //
  Behavior on opacity {
    NumberAnimation {
      duration: 140
    }
  }

  padding: 4
  leftPadding: 6
  rightPadding: 6
  selectionColor: palette.highlight
  verticalAlignment: Text.AlignVCenter
  selectedTextColor: palette.highlightedText
  placeholderTextColor: palette.placeholderText
  color: enabled || opacity < 1 ? palette.text : palette.placeholderText
  implicitWidth: implicitBackgroundWidth + leftInset + rightInset
                 || Math.max(contentWidth, placeholder.implicitWidth) + leftPadding + rightPadding
  implicitHeight: Math.max(implicitBackgroundHeight + topInset + bottomInset,
                           contentHeight + topPadding + bottomPadding,
                           placeholder.implicitHeight + topPadding + bottomPadding)

  Text {
    id: placeholder

    font: root.font
    y: root.topPadding
    x: root.leftPadding
    elide: Text.ElideRight
    text: root.placeholderText
    color: root.placeholderTextColor
    verticalAlignment: root.verticalAlignment
    horizontalAlignment: root.horizontalAlignment
    width: root.width - root.leftPadding - root.rightPadding
    height: root.height - root.topPadding - root.bottomPadding
    visible: !root.length && !root.preeditText
             && (!root.activeFocus || root.horizontalAlignment !== Qt.AlignHCenter)
  }

  background: Rectangle {
    radius: 5
    implicitWidth: 120
    implicitHeight: 24
    color: root.palette.base
    border.width: root.activeFocus ? 2 : 1
    border.color: root.activeFocus ? root.palette.highlight : Cpp_ThemeManager.colors["groupbox_border"]
  }
}
