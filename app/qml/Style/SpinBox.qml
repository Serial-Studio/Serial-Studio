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
// Fusion's outer box: padding 4 plus the stepper column on the trailing side, 120x24 floor.
//
T.SpinBox {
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
  hoverEnabled: true
  leftPadding: padding + (mirrored ? (up.indicator ? up.indicator.width : 0) : 0)
  rightPadding: padding + (!mirrored ? (up.indicator ? up.indicator.width : 0) : 0)
  implicitWidth: Math.max(implicitBackgroundWidth + leftInset + rightInset,
                          contentItem.implicitWidth + leftPadding + rightPadding)
  implicitHeight: Math.max(implicitBackgroundHeight + topInset + bottomInset,
                           implicitContentHeight + topPadding + bottomPadding)

  validator: IntValidator {
    locale: root.locale.name
    top: Math.max(root.from, root.to)
    bottom: Math.min(root.from, root.to)
  }

  contentItem: TextInput {
    leftPadding: 2
    font: root.font
    clip: width < implicitWidth
    text: root.displayText
    selectByMouse: true
    readOnly: !root.editable
    validator: root.validator
    selectionColor: Cpp_ThemeManager.colors["highlight"]
    verticalAlignment: Text.AlignVCenter
    inputMethodHints: root.inputMethodHints
    selectedTextColor: Cpp_ThemeManager.colors["highlighted_text"]
    color: root.enabled || root.opacity < 1 ? Cpp_ThemeManager.colors["text"]
                                            : Cpp_ThemeManager.colors["placeholder_text"]
  }

  up.indicator: Item {
    y: 1
    width: 18
    height: root.height / 2 - 1
    x: root.mirrored ? 1 : root.width - width - 1

    Rectangle {
      radius: 4
      anchors.fill: parent
      anchors.margins: 1
      color: root.up.pressed ? Cpp_ThemeManager.colors["mid"]
           : root.up.hovered ? Cpp_ThemeManager.colors["alternate_base"] : "transparent"
    }

    Shape {
      width: 7
      height: 4
      anchors.centerIn: parent
      preferredRendererType: Shape.CurveRenderer

      ShapePath {
        startX: 0.5
        startY: 3.5
        strokeWidth: 1.2
        fillColor: "transparent"
        capStyle: ShapePath.RoundCap
        joinStyle: ShapePath.RoundJoin
        strokeColor: Cpp_ThemeManager.colors["placeholder_text"]

        PathLine {
          x: 3.5
          y: 0.5
        }

        PathLine {
          x: 6.5
          y: 3.5
        }
      }
    }
  }

  down.indicator: Item {
    width: 18
    y: root.height / 2
    height: root.height / 2 - 1
    x: root.mirrored ? 1 : root.width - width - 1

    Rectangle {
      radius: 4
      anchors.fill: parent
      anchors.margins: 1
      color: root.down.pressed ? Cpp_ThemeManager.colors["mid"]
           : root.down.hovered ? Cpp_ThemeManager.colors["alternate_base"] : "transparent"
    }

    Shape {
      width: 7
      height: 4
      anchors.centerIn: parent
      preferredRendererType: Shape.CurveRenderer

      ShapePath {
        startX: 0.5
        startY: 0.5
        strokeWidth: 1.2
        fillColor: "transparent"
        capStyle: ShapePath.RoundCap
        joinStyle: ShapePath.RoundJoin
        strokeColor: Cpp_ThemeManager.colors["placeholder_text"]

        PathLine {
          x: 3.5
          y: 3.5
        }

        PathLine {
          x: 6.5
          y: 0.5
        }
      }
    }
  }

  background: Rectangle {
    radius: 5
    implicitWidth: 120
    implicitHeight: 24
    color: Cpp_ThemeManager.colors["base"]
    border.width: root.activeFocus ? 2 : 1
    border.color: root.activeFocus ? Cpp_ThemeManager.colors["highlight"] : Cpp_ThemeManager.colors["groupbox_border"]
  }
}
