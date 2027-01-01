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
import QtQuick.Controls

//
// Fusion's outer box (no own padding, 20 px trailing indicator slot, 120x24 floor), so a call
// site's own contentItem, which carries its own text padding, lands its text where it did.
//
T.ComboBox {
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
  implicitContentWidthPolicy: T.ComboBox.WidestTextWhenCompleted
  leftPadding: padding + (!mirrored || !indicator || !indicator.visible ? 0 : indicator.width + spacing)
  rightPadding: padding + (mirrored || !indicator || !indicator.visible ? 0 : indicator.width + spacing)
  implicitWidth: Math.max(implicitBackgroundWidth + leftInset + rightInset,
                          implicitContentWidth + leftPadding + rightPadding)
  implicitHeight: Math.max(implicitBackgroundHeight + topInset + bottomInset,
                           implicitContentHeight + topPadding + bottomPadding,
                           implicitIndicatorHeight + topPadding + bottomPadding)

  delegate: ItemDelegate {
    required property int index
    required property var modelData

    text: modelData
    width: ListView.view.width
    highlighted: root.highlightedIndex === index
  }

  indicator: Item {
    width: 20
    implicitHeight: 16
    y: root.topPadding + (root.availableHeight - height) / 2
    x: root.mirrored ? root.padding : root.width - width - root.padding

    Shape {
      width: 8
      height: 5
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
          x: 4
          y: 4
        }

        PathLine {
          x: 7.5
          y: 0.5
        }
      }
    }
  }

  contentItem: Text {
    leftPadding: 6
    rightPadding: 2
    font: root.font
    elide: Text.ElideRight
    text: root.displayText
    verticalAlignment: Text.AlignVCenter
    color: root.enabled || root.opacity < 1 ? Cpp_ThemeManager.colors["text"]
                                            : Cpp_ThemeManager.colors["placeholder_text"]
  }

  background: Rectangle {
    radius: 5
    implicitWidth: 120
    implicitHeight: 24
    border.width: root.visualFocus ? 2 : (root.flat ? 0 : 1)
    border.color: root.visualFocus ? Cpp_ThemeManager.colors["highlight"]
                                   : Cpp_ThemeManager.colors["groupbox_border"]
    color: {
      if (root.flat)
        return "transparent"

      if (root.down)
        return Cpp_ThemeManager.colors["mid"]

      return root.hovered ? Cpp_ThemeManager.colors["alternate_base"] : root.palette.base
    }
  }

  popup: T.Popup {
    padding: 4
    transformOrigin: T.Popup.Top

    enter: Transition {
      ParallelAnimation {
        NumberAnimation {
          to: 1
          from: 0
          duration: 110
          property: "opacity"
          easing.type: Easing.OutCubic
        }

        NumberAnimation {
          to: 1
          duration: 110
          property: "scale"
          easing.type: Easing.OutCubic
          from: Cpp_Misc_GraphicsBackend.reduceMotion ? 1 : 0.98
        }
      }
    }

    exit: Transition {
      NumberAnimation {
        to: 0
        duration: 80
        property: "opacity"
        easing.type: Easing.OutCubic
      }
    }

    width: root.width
    y: root.height + 4
    implicitHeight: contentItem.implicitHeight + 8

    contentItem: ListView {
      clip: true
      model: root.delegateModel
      implicitHeight: contentHeight
      currentIndex: root.highlightedIndex
    }

    background: Rectangle {
      radius: 6
      border.width: 1
      color: Cpp_ThemeManager.colors["groupbox_background"]
      border.color: Cpp_ThemeManager.colors["groupbox_border"]
    }
  }
}
