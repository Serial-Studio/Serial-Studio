/*
 * Serial Studio
 * https://serial-studio.com/
 *
 * Copyright (C) 2020-2026 Alex Spataru
 *
 * SPDX-License-Identifier: GPL-3.0-or-later OR LicenseRef-SerialStudio-Commercial
 */

import QtQuick
import QtQuick.Shapes
import QtQuick.Templates as T

//
// Same outer box as Fusion (padding 6, spacing 6, 14 px indicator slot) so the app's alignment
// margins keep working; the 16 px box is painted centred on that slot.
//
T.CheckBox {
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

  indicator: Item {
    implicitWidth: 14
    implicitHeight: 14
    opacity: root.enabled || root.opacity < 1 ? 1 : 0.5
    y: root.topPadding + (root.availableHeight - height) / 2

    Behavior on opacity {
      NumberAnimation {
        duration: 140
      }
    }

    x: root.text ? (root.mirrored ? root.width - width - root.rightPadding : root.leftPadding)
                 : root.leftPadding + (root.availableWidth - width) / 2

    Rectangle {
      id: box

      width: 16
      height: 16
      radius: 4
      anchors.centerIn: parent
      border.width: root.checkState !== Qt.Unchecked ? 0 : (root.visualFocus ? 2 : 1)
      border.color: root.visualFocus ? root.palette.highlight : Qt.alpha(root.palette.windowText, 0.5)
      color: root.checkState !== Qt.Unchecked ? root.palette.highlight
           : root.down ? root.palette.mid
           : root.hovered ? root.palette.alternateBase : root.palette.base

      Shape {
        anchors.fill: parent
        visible: root.checkState === Qt.Checked
        preferredRendererType: Shape.CurveRenderer

        ShapePath {
          startX: 4
          startY: 8.5
          strokeWidth: 1.8
          fillColor: "transparent"
          capStyle: ShapePath.RoundCap
          joinStyle: ShapePath.RoundJoin
          strokeColor: Cpp_ThemeManager.colors["highlighted_text"]

          PathLine {
            x: 7
            y: 11.5
          }

          PathLine {
            y: 5
            x: 12
          }
        }
      }

      Rectangle {
        width: 8
        height: 2
        radius: 1
        anchors.centerIn: parent
        color: Cpp_ThemeManager.colors["highlighted_text"]
        visible: root.checkState === Qt.PartiallyChecked
      }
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
