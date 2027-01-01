/*
 * Serial Studio - https://serial-studio.com/
 *
 * Copyright (C) 2020-2026 Alex Spataru <https://aspatru.com>
 *
 * This file is part of the proprietary feature set of Serial Studio
 * and is licensed under the Serial Studio Commercial License.
 *
 * SPDX-License-Identifier: LicenseRef-SerialStudio-Commercial
 */

pragma ComponentBehavior: Bound

import QtQuick
import QtQuick.Layouts
import QtQuick.Controls
import "../Widgets" as Widgets

ColumnLayout {
  id: root

  spacing: 12

  //
  // What the device is changes only when it does; the three reading lists change on every
  // refresh, and the tiles below read their value out of them by position
  //
  readonly property var axes: Cpp_Joysticks.axes
  readonly property var hats: Cpp_Joysticks.hats
  readonly property var device: Cpp_Joysticks.device
  readonly property var buttons: Cpp_Joysticks.buttons

  readonly property int plotSize: 88
  readonly property int tileWidth: 106
  readonly property real deadZone: 0.1
  readonly property bool standard: root.device.standard === true
  readonly property var hatNames: [qsTr("Up"), qsTr("Right"), qsTr("Down"), qsTr("Left")]

  function axisValue(index) {
    return index < root.axes.length ? root.axes[index] : 0
  }

  function pressed(index) {
    return index < root.buttons.length && root.buttons[index] === true
  }

  function hatText(index) {
    var angle = index < root.hats.length ? root.hats[index] : -1
    if (angle < 0)
      return qsTr("Centered")

    if (angle % 90 === 0)
      return root.hatNames[(angle / 90) % 4]

    return qsTr("%1°").arg(angle)
  }

  //
  // One input: a bar that fills with the value, the input's name, and the value in digits
  //
  component Tile: Rectangle {
    id: tile

    property real fill: 0
    property bool lit: false
    property string label: ""
    property string valueText: ""

    radius: 5
    border.width: 1
    implicitHeight: 38
    implicitWidth: root.tileWidth
    color: Cpp_ThemeManager.colors["window"]
    border.color: tile.lit ? Cpp_ThemeManager.colors["highlight"]
                           : Cpp_ThemeManager.colors["widget_border"]

    Rectangle {
      id: track

      x: 5
      y: 5
      width: 4
      radius: 2
      height: parent.height - 10
      color: Cpp_ThemeManager.colors["groupbox_border"]

      Rectangle {
        radius: 2
        width: parent.width
        anchors.bottom: parent.bottom
        color: Cpp_ThemeManager.colors["highlight"]
        height: parent.height * Math.max(0, Math.min(1, tile.fill))
      }
    }

    Column {
      spacing: 1
      anchors.leftMargin: 6
      anchors.rightMargin: 4
      anchors.left: track.right
      anchors.right: parent.right
      anchors.verticalCenter: parent.verticalCenter

      Label {
        width: parent.width
        text: tile.label
        elide: Text.ElideRight
        font: Cpp_Misc_CommonFonts.customUiFont(0.75, false)
        color: Cpp_ThemeManager.colors["placeholder_text"]
        Component.onCompleted: font.capitalization = Font.AllUppercase
      }

      Label {
        width: parent.width
        text: tile.valueText
        elide: Text.ElideRight
        font: Cpp_Misc_CommonFonts.monoFont
        color: Cpp_ThemeManager.colors["text"]
      }
    }
  }

  //
  // Where a stick stands: the circle is its full travel, the ring the default dead zone
  //
  component StickPlot: Item {
    id: plot

    property real valueX: 0
    property real valueY: 0

    implicitWidth: root.plotSize
    implicitHeight: root.plotSize

    Rectangle {
      border.width: 1
      anchors.fill: parent
      radius: width / 2
      color: Cpp_ThemeManager.colors["window"]
      border.color: Cpp_ThemeManager.colors["widget_border"]
    }

    Rectangle {
      width: 1
      height: parent.height
      anchors.centerIn: parent
      color: Cpp_ThemeManager.colors["groupbox_border"]
    }

    Rectangle {
      height: 1
      width: parent.width
      anchors.centerIn: parent
      color: Cpp_ThemeManager.colors["groupbox_border"]
    }

    Rectangle {
      border.width: 1
      radius: width / 2
      color: "transparent"
      anchors.centerIn: parent
      width: parent.width * root.deadZone
      height: parent.height * root.deadZone
      border.color: Cpp_ThemeManager.colors["placeholder_text"]
    }

    Rectangle {
      width: 10
      height: 10
      radius: 5
      color: Cpp_ThemeManager.colors["highlight"]
      x: (plot.width - width) / 2 + plot.valueX * (plot.width - width) / 2
      y: (plot.height - height) / 2 + plot.valueY * (plot.height - height) / 2
    }
  }

  //
  // One stick: its name, its two axes in digits, and the plot
  //
  component StickPanel: Row {
    id: panel

    property int axisX: 0
    property int axisY: 1
    property string title: ""
    property string labelX: ""
    property string labelY: ""

    spacing: 8

    Column {
      spacing: 4

      Label {
        text: panel.title
        font: Cpp_Misc_CommonFonts.customUiFont(0.75, true)
        color: Cpp_ThemeManager.colors["pane_section_label"]
        Component.onCompleted: font.capitalization = Font.AllUppercase
      }

      Tile {
        label: panel.labelX
        fill: Math.abs(root.axisValue(panel.axisX))
        valueText: root.axisValue(panel.axisX).toFixed(2)
      }

      Tile {
        label: panel.labelY
        fill: Math.abs(root.axisValue(panel.axisY))
        valueText: root.axisValue(panel.axisY).toFixed(2)
      }
    }

    StickPlot {
      valueX: root.axisValue(panel.axisX)
      valueY: root.axisValue(panel.axisY)
      anchors.verticalCenter: parent.verticalCenter
    }
  }

  //
  // Header: what the device is
  //
  ColumnLayout {
    spacing: 2
    Layout.fillWidth: true

    Label {
      Layout.fillWidth: true
      elide: Text.ElideRight
      text: root.device.name ?? ""
      color: Cpp_ThemeManager.colors["text"]
      font: Cpp_Misc_CommonFonts.customUiFont(1.25, true)
    }

    Label {
      Layout.fillWidth: true
      elide: Text.ElideRight
      font: Cpp_Misc_CommonFonts.uiFont
      color: Cpp_ThemeManager.colors["placeholder_text"]
      text: root.device.vendor
            ? qsTr("%1 · Vendor %2 · Product %3").arg(root.device.kind)
                                                 .arg(root.device.vendor)
                                                 .arg(root.device.product)
            : (root.device.kind ?? "")
    }
  }

  //
  // Facts: which joystick number it is, and what its input numbers mean
  //
  RowLayout {
    spacing: 24
    Layout.fillWidth: true

    Column {
      spacing: 1

      Label {
        text: qsTr("Number")
        font: Cpp_Misc_CommonFonts.customUiFont(0.75, false)
        color: Cpp_ThemeManager.colors["placeholder_text"]
        Component.onCompleted: font.capitalization = Font.AllUppercase
      }

      Label {
        font: Cpp_Misc_CommonFonts.uiFont
        color: Cpp_ThemeManager.colors["text"]
        text: qsTr("Joystick %1").arg((root.device.slot ?? 0) + 1)
      }
    }

    Column {
      spacing: 1

      Label {
        text: qsTr("Layout")
        font: Cpp_Misc_CommonFonts.customUiFont(0.75, false)
        color: Cpp_ThemeManager.colors["placeholder_text"]
        Component.onCompleted: font.capitalization = Font.AllUppercase
      }

      Label {
        font: Cpp_Misc_CommonFonts.uiFont
        color: Cpp_ThemeManager.colors["text"]
        text: root.standard ? qsTr("Standard gamepad") : qsTr("This joystick only")
      }
    }

    Label {
      wrapMode: Text.WordWrap
      Layout.fillWidth: true
      font: Cpp_Misc_CommonFonts.uiFont
      color: Cpp_ThemeManager.colors["placeholder_text"]
      text: root.standard
            ? qsTr("Sticks and buttons are known by name, so a control bound here works "
                   + "with any standard gamepad on any computer.")
            : qsTr("This joystick has no standard layout, so its inputs are numbered. A "
                   + "control bound here works with this joystick on this computer.")
    }

    Widgets.PushButton {
      ToolTip.delay: 700
      ToolTip.visible: hovered
      text: qsTr("Test Rumble")
      Layout.alignment: Qt.AlignVCenter
      font: Cpp_Misc_CommonFonts.uiFont
      objectName: "joysticks.testRumble"
      onClicked: Cpp_Joysticks.testRumble()
      ToolTip.text: qsTr("Shakes this joystick for a moment. Nothing happens on a joystick "
                         + "that has no rumble motor.")
    }
  }

  //
  // Buttons, and for a standard gamepad its two triggers
  //
  Flow {
    spacing: 6
    Layout.fillWidth: true

    Repeater {
      model: root.device.buttons ?? []

      delegate: Tile {
        id: buttonTile

        required property var modelData

        fill: buttonTile.lit ? 1 : 0
        label: buttonTile.modelData.label
        valueText: buttonTile.lit ? "1.00" : "0.00"
        lit: root.pressed(buttonTile.modelData.index)
      }
    }

    Tile {
      visible: root.standard
      fill: root.axisValue(4)
      label: qsTr("Left Trigger")
      valueText: root.axisValue(4).toFixed(2)
    }

    Tile {
      visible: root.standard
      fill: root.axisValue(5)
      label: qsTr("Right Trigger")
      valueText: root.axisValue(5).toFixed(2)
    }
  }

  //
  // Sticks of a standard gamepad
  //
  Flow {
    spacing: 24
    visible: root.standard
    Layout.fillWidth: true

    StickPanel {
      axisX: 0
      axisY: 1
      title: qsTr("Left Stick")
      labelX: qsTr("Left Stick X")
      labelY: qsTr("Left Stick Y")
    }

    StickPanel {
      axisX: 2
      axisY: 3
      title: qsTr("Right Stick")
      labelX: qsTr("Right Stick X")
      labelY: qsTr("Right Stick Y")
    }
  }

  //
  // Axes and hats of any other joystick, by number; its first two axes as a stick
  //
  Flow {
    spacing: 6
    Layout.fillWidth: true
    visible: !root.standard

    Repeater {
      model: root.standard ? 0 : (root.device.axes ?? 0)

      delegate: Tile {
        id: axisTile

        required property int index

        label: qsTr("Axis %1").arg(axisTile.index)
        fill: (root.axisValue(axisTile.index) + 1) / 2
        valueText: root.axisValue(axisTile.index).toFixed(2)
      }
    }

    Repeater {
      model: root.standard ? 0 : (root.device.hats ?? 0)

      delegate: Tile {
        id: hatTile

        required property int index

        fill: hatTile.lit ? 1 : 0
        valueText: root.hatText(hatTile.index)
        label: qsTr("Hat %1").arg(hatTile.index)
        lit: hatTile.index < root.hats.length && root.hats[hatTile.index] >= 0
      }
    }
  }

  StickPlot {
    valueX: root.axisValue(0)
    valueY: root.axisValue(1)
    visible: !root.standard && (root.device.axes ?? 0) >= 2
  }
}
