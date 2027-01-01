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
// Same outer box and 14 px indicator as Fusion, so stacked radios keep the gaps the app's
// layouts were tuned for; checked and unchecked share one diameter and ring weight.
//
T.RadioButton {
  id: root

  //
  // Dimming for a disabled control fades; fades stay on under Reduce Motion
  //
  Behavior on opacity {
    NumberAnimation {
      duration: 140
    }
  }

  spacing: 6
  padding: 6
  hoverEnabled: true
  implicitWidth: Math.max(implicitBackgroundWidth + leftInset + rightInset,
                          implicitContentWidth + leftPadding + rightPadding)
  implicitHeight: Math.max(implicitBackgroundHeight + topInset + bottomInset,
                           implicitContentHeight + topPadding + bottomPadding,
                           implicitIndicatorHeight + topPadding + bottomPadding)

  indicator: Rectangle {
    radius: 7
    implicitWidth: 14
    implicitHeight: 14
    border.width: root.visualFocus ? 2 : 1
    opacity: root.enabled || root.opacity < 1 ? 1 : 0.5

    Behavior on opacity {
      NumberAnimation {
        duration: 140
      }
    }

    y: root.topPadding + (root.availableHeight - height) / 2
    border.color: {
      if (root.visualFocus)
        return root.palette.highlight

      return root.checked ? root.palette.windowText : Qt.alpha(root.palette.windowText, 0.5)
    }
    color: root.down ? root.palette.mid
         : root.hovered && !root.checked ? root.palette.alternateBase : root.palette.base
    x: root.text ? (root.mirrored ? root.width - width - root.rightPadding : root.leftPadding)
                 : root.leftPadding + (root.availableWidth - width) / 2

    Rectangle {
      width: 6
      height: 6
      radius: 3
      visible: root.checked
      anchors.centerIn: parent
      color: root.palette.windowText
    }
  }

  contentItem: Text {
    text: root.text
    font: root.font
    elide: Text.ElideRight
    color: root.palette.windowText
    verticalAlignment: Text.AlignVCenter
    opacity: root.enabled || root.opacity < 1 ? 1 : 0.5

    Behavior on opacity {
      NumberAnimation {
        duration: 140
      }
    }

    leftPadding: root.indicator && !root.mirrored ? root.indicator.width + root.spacing : 0
    rightPadding: root.indicator && root.mirrored ? root.indicator.width + root.spacing : 0
  }
}
