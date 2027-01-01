/*
 * Serial Studio
 * https://serial-studio.com/
 *
 * Copyright (C) 2020–2025 Alex Spataru
 *
 * This file is dual-licensed:
 *
 * - Under the GNU GPLv3 (or later) for builds that exclude Pro modules.
 * - Under the Serial Studio Commercial License for builds that include
 *   any Pro functionality.
 *
 * You must comply with the terms of one of these licenses, depending
 * on your use case.
 *
 * For GPL terms, see <https://www.gnu.org/licenses/gpl-3.0.html>
 * For commercial terms, see LICENSES/LicenseRef-SerialStudio-Commercial.txt.
 *
 * SPDX-License-Identifier: GPL-3.0-or-later OR LicenseRef-SerialStudio-Commercial
 */

import QtQuick
import QtQuick.Effects
import QtQuick.Layouts
import QtQuick.Controls

Item {
  id: root

  //
  // Constants
  //
  property int maxButtonWidth: horizontalLayout ? 180 : 156

  //
  // Signals
  //
  signal clicked()

  //
  // Display properties
  //
  property alias icon: _icon
  property real iconSize: 32
  property bool clickSound: true
  property alias font: _label.font
  property alias text: _label.text
  property bool toolbarButton: true
  property bool checkBgVisible: true
  property bool horizontalLayout: false
  property alias background: _background

  //
  // State properties
  //
  property bool checked: false
  property bool checkable: false

  //
  // Theme look: "flat" draws a checked non-toolbar button with the toolbar's fill
  //
  readonly property bool flatLook: Cpp_ThemeManager.widgetLooks["toolbutton"] === "flat"

  //
  // Layout properties
  //
  implicitWidth: Math.min(
                   maxButtonWidth,
                   horizontalLayout
                   ? root.iconSize + Math.ceil(Math.max(_metrics.width, _metricsBold.width) + 16)
                   : Math.max(Math.ceil(Math.max(_metrics.width, _metricsBold.width) + 16), icon.width / 32 * 72)
                   )
  implicitHeight: horizontalLayout ?
                    Math.max(root.iconSize, _label.implicitHeight) :
                    Math.max(16, _label.implicitHeight) * 3 + 16
  Layout.minimumWidth: implicitWidth
  Layout.maximumWidth: maxButtonWidth
  Layout.fillHeight: horizontalLayout
  Layout.topMargin: horizontalLayout ? -1 : 0
  Layout.bottomMargin: horizontalLayout ? -1 : 0

  //
  // Enabled/disabled opacity effect
  //
  opacity: enabled ? 1 : 0.5
  Behavior on opacity { NumberAnimation { duration: 160; easing.type: Easing.OutCubic } }

  //
  // Checked toolbar button background; a secondary-strip button fills only when checked
  //
  Rectangle {
    id: _background

    radius: 3
    border.width: 1
    anchors.fill: parent
    visible: root.toolbarButton || (root.flatLook && root.checkBgVisible)
    opacity: {
      const full = Cpp_ThemeManager.colors["toolbar_checked_button_opacity"]
      if (root.checked || (root.toolbarButton && _mouseArea.pressed))
        return full

      return root.toolbarButton && _mouseArea.containsMouse && root.enabled ? full * 0.4 : 0
    }
    color: Cpp_ThemeManager.colors["toolbar_checked_button_background"]
    border.color: Cpp_ThemeManager.colors["toolbar_checked_button_border"]
    Behavior on opacity { NumberAnimation { duration: 120; easing.type: Easing.OutCubic } }
  }

  //
  // Non-toolbar button background
  //
  ToolButton {
    checked: true
    anchors.fill: parent
    opacity: root.checked ? 1 : 0
    visible: !root.toolbarButton && root.checkBgVisible && !root.flatLook
    Behavior on opacity { NumberAnimation { duration: 120; easing.type: Easing.OutCubic } }
  }

  //
  // Icon & text, add in scalable container for button press effect
  //
  Item {
    id: _scaleContainer

    anchors.fill: parent
    transform: Scale {
      id: _pressScale

      origin.x: _scaleContainer.width / 2
      origin.y: _scaleContainer.height / 2
      xScale: _mouseArea.pressed && !Cpp_Misc_GraphicsBackend.reduceMotion ? 0.95 : 1.0
      yScale: _mouseArea.pressed && !Cpp_Misc_GraphicsBackend.reduceMotion ? 0.95 : 1.0
      Behavior on xScale { NumberAnimation { duration: 160; easing.type: Easing.OutBack } }
      Behavior on yScale { NumberAnimation { duration: 160; easing.type: Easing.OutBack } }
    }

    GridLayout {
      id: _layout

      anchors.fill: parent
      flow: GridLayout.LeftToRight
      rows: horizontalLayout ? 1 : 2
      columns: horizontalLayout ? 2 : 1
      rowSpacing: horizontalLayout ? 0 : 4
      columnSpacing: horizontalLayout ? 4 : 0
      anchors.leftMargin: horizontalLayout ? 8 : 0
      Layout.alignment: Qt.AlignHCenter | Qt.AlignVCenter

      Item {
        id: _iconContainer

        Layout.row: 0
        Layout.column: 0
        implicitWidth: root.iconSize
        implicitHeight: root.iconSize
        Layout.alignment: horizontalLayout ? Qt.AlignLeft | Qt.AlignVCenter : Qt.AlignCenter

        Image {
          id: _icon

          anchors.fill: parent
          sourceSize.width: root.iconSize
          sourceSize.height: root.iconSize
          visible: !Cpp_Misc_GraphicsBackend.effectsEnabled
        }

        MultiEffect {
          source: _icon
          anchors.fill: _icon
          brightness: _mouseArea.containsMouse && root.enabled ?
                        (_mouseArea.containsPress ? -0.07 : 0.07) : 0
          saturation: _mouseArea.containsMouse && root.enabled ? 0.07 : 0
          visible: Cpp_Misc_GraphicsBackend.effectsEnabled
          enabled: Cpp_Misc_GraphicsBackend.effectsEnabled

          Behavior on brightness { NumberAnimation { duration: 120; easing.type: Easing.OutCubic } }
          Behavior on saturation { NumberAnimation { duration: 120; easing.type: Easing.OutCubic } }
        }
      }

      Label {
        id: _label

        elide: Qt.ElideRight
        Layout.fillWidth: horizontalLayout
        Layout.row: horizontalLayout ? 0 : 1
        Layout.column: horizontalLayout ? 1 : 0
        Layout.alignment: horizontalLayout ? Qt.AlignLeft : Qt.AlignCenter
        horizontalAlignment: horizontalLayout ? Qt.AlignLeft : Qt.AlignHCenter
        Layout.maximumWidth: root.maxButtonWidth - (horizontalLayout ? root.iconSize + 4 : 0)

        color: root.toolbarButton
               ? Cpp_ThemeManager.colors["toolbar_text"]
               : Cpp_ThemeManager.colors["button_text"]
      }
    }
  }

  //
  // Text metrics for calculating button width
  //
  TextMetrics {
    id: _metrics

    font: _label.font
    text: " " + root.text + " "
  } TextMetrics {
    id: _metricsBold

    font {
      bold: true
      family: _label.font.family
      pixelSize: _label.font.pixelSize
    }
    text: " " + root.text + " "
  }

  //
  // Custom tooltip that follows cursor
  //
  ToolTip {
    id: _tooltip

    delay: 700
    parent: _mouseArea
    text: root.ToolTip.text
    x: _mouseArea.mouseX + 10
    y: _mouseArea.mouseY + 10
    visible: _mouseArea.containsMouse && root.ToolTip.text !== ""
  }

  //
  // Mouse area for detecting clicks
  //
  MouseArea {
    id: _mouseArea

    hoverEnabled: true
    anchors.fill: parent

    onClicked: {
      if (root.checkable)
        root.checked = !root.checked

      if (root.clickSound)
        Cpp_UI_Alarms.playEvent("button")

      root.clicked()
    }
  }
}
