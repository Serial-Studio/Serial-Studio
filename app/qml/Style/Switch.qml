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
// Fusion's outer box (padding 6, spacing 6, 40x16 indicator slot) keeps the app's alignment
// margins valid; the 30x16 pill sits at the slot's leading edge beside a label, else trailing.
//
T.Switch {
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
  onPressedChanged: {
    if (!pressed)
      _motion.restart()
  }

  implicitWidth: Math.max(implicitBackgroundWidth + leftInset + rightInset,
                          implicitContentWidth + leftPadding + rightPadding)
  implicitHeight: Math.max(implicitBackgroundHeight + topInset + bottomInset,
                           implicitContentHeight + topPadding + bottomPadding,
                           implicitIndicatorHeight + topPadding + bottomPadding)

  //
  // Motion runs only around a press: a switch a recycled row rebinds snaps to its new state
  //
  Timer {
    id: _motion

    interval: 200
  }

  indicator: Item {
    implicitWidth: 40
    implicitHeight: 16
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
      id: pill

      width: 30
      radius: 8
      height: 16
      border.color: root.palette.windowText
      border.width: root.visualFocus ? 2 : 0
      color: root.checked ? root.palette.highlight : root.palette.mid
      x: (root.text.length > 0) === root.mirrored ? parent.width - width : 0

      Behavior on color {
        enabled: root.down || _motion.running

        ColorAnimation {
          duration: 140
        }
      }

      Rectangle {
        y: 2
        width: 12
        radius: 6
        height: 12
        color: Cpp_ThemeManager.colors["highlighted_text"]
        x: 2 + root.visualPosition * (pill.width - width - 4)

        Behavior on x {
          enabled: (root.down || _motion.running) && !Cpp_Misc_GraphicsBackend.reduceMotion

          NumberAnimation {
            duration: 140
            easing.type: Easing.OutCubic
          }
        }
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

    leftPadding: root.mirrored ? 10 : pill.width + root.spacing
    rightPadding: root.mirrored ? pill.width + root.spacing : 10
  }
}
