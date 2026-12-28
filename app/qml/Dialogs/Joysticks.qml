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

import QtQuick
import QtQuick.Layouts
import QtQuick.Controls

import "../Widgets" as Widgets

Widgets.SmartDialog {
  id: root

  objectName: "joysticks"

  fixedSize: false
  title: qsTr("Joysticks")
  preferredWidth: layout.implicitWidth
  preferredHeight: layout.implicitHeight

  //
  // Shared column widths, so the header rows and the delegates line up
  //
  readonly property int colWOn: 44
  readonly property int colSpacing: 8
  readonly property int colWSlot: 130
  readonly property int minWidth: 760

  //
  // The control Learn is waiting on, so its row can say so
  //
  property int learnGroup: -1
  property int learnWidget: -1

  readonly property var hatNames: [qsTr("up"), qsTr("right"), qsTr("down"), qsTr("left")]

  //
  // The joystick library starts when the dialog opens and idles when it closes
  //
  onVisibleChanged: Cpp_Joysticks.setDialogOpen(visible)

  function slotChoices() {
    var list = []
    for (var i = 0; i < Cpp_Joysticks.slotCount; ++i)
      list.push(qsTr("Joystick %1").arg(i + 1))

    return list
  }

  function isWaiting(binding) {
    return Cpp_Joysticks.learning && root.learnGroup === binding.groupId
        && root.learnWidget === binding.widgetId
  }

  function inputText(binding) {
    if (!binding.bound)
      return qsTr("Not bound")

    var where = qsTr("Joystick %1").arg(binding.slot + 1)
    if (binding.input === 1)
      return binding.rate ? qsTr("%1, axis %2 (rate)").arg(where).arg(binding.index)
                          : qsTr("%1, axis %2").arg(where).arg(binding.index)

    if (binding.input === 2)
      return qsTr("%1, button %2").arg(where).arg(binding.index)

    return qsTr("%1, hat %2 %3").arg(where).arg(binding.index).arg(root.hatNames[binding.direction])
  }

  Connections {
    target: Cpp_Joysticks

    function onLearningChanged() {
      if (Cpp_Joysticks.learning)
        return

      root.learnGroup = -1
      root.learnWidget = -1
    }
  }

  //--------------------------------------------------------------------------------------------
  // Layout: section labels live outside their content cards
  //--------------------------------------------------------------------------------------------

  dialogContent: ColumnLayout {
    id: layout

    spacing: 12
    anchors.centerIn: parent
    Layout.minimumWidth: root.minWidth

    Label {
      wrapMode: Text.WordWrap
      Layout.fillWidth: true
      Layout.maximumWidth: root.minWidth
      color: Cpp_ThemeManager.colors["text"]
      text: qsTr("Drive sliders, knobs, buttons and switches on the dashboard with a "
                 + "joystick or gamepad. Give each joystick a number, bind its sticks and "
                 + "buttons to controls, then turn joystick control on.")
    }

    //
    // Section 1: Joystick control on or off
    //
    ColumnLayout {
      spacing: 4
      Layout.fillWidth: true

      Label {
        text: qsTr("Joystick Control")
        font: Cpp_Misc_CommonFonts.customUiFont(0.75, true)
        color: Cpp_ThemeManager.colors["pane_section_label"]
        Component.onCompleted: font.capitalization = Font.AllUppercase
      }

      Rectangle {
        radius: 2
        border.width: 1
        Layout.fillWidth: true
        Layout.minimumWidth: root.minWidth
        implicitHeight: armRow.implicitHeight + 24
        color: Cpp_ThemeManager.colors["groupbox_background"]
        border.color: Cpp_ThemeManager.colors["groupbox_border"]

        RowLayout {
          id: armRow

          spacing: 12
          anchors.margins: 12
          anchors.fill: parent

          ColumnLayout {
            spacing: 2
            Layout.fillWidth: true

            Label {
              Layout.fillWidth: true
              font: Cpp_Misc_CommonFonts.boldUiFont
              color: Cpp_ThemeManager.colors["text"]
              text: Cpp_Joysticks.armed ? qsTr("Joysticks are moving the controls")
                                        : qsTr("Joysticks are not moving anything")
            }

            Label {
              wrapMode: Text.WordWrap
              Layout.fillWidth: true
              font: Cpp_Misc_CommonFonts.uiFont
              color: Cpp_ThemeManager.colors["placeholder_text"]
              text: !Cpp_Joysticks.connected
                    ? qsTr("Connect to a device first. Control always starts off and "
                           + "turns off again when the device disconnects.")
                    : Cpp_Joysticks.armed
                      ? qsTr("Turn it off to take your hands off safely. It also turns "
                             + "off when the device disconnects.")
                      : qsTr("Turn it on when you are ready to drive. A stick that is "
                             + "already pushed does nothing until it moves.")
            }
          }

          Switch {
            id: armSwitch

            padding: 0
            opacity: enabled ? 1 : 0.5
            checked: Cpp_Joysticks.armed
            objectName: "joysticks.armed"
            enabled: Cpp_Joysticks.connected
            Layout.alignment: Qt.AlignVCenter
            onToggled: {
              Cpp_Joysticks.armed = checked
              checked = Qt.binding(() => Cpp_Joysticks.armed)
            }
          }
        }
      }
    }

    //
    // Section 2: Attached joysticks
    //
    ColumnLayout {
      spacing: 4
      Layout.fillWidth: true

      Label {
        text: qsTr("Joysticks")
        font: Cpp_Misc_CommonFonts.customUiFont(0.75, true)
        color: Cpp_ThemeManager.colors["pane_section_label"]
        Component.onCompleted: font.capitalization = Font.AllUppercase
      }

      Rectangle {
        radius: 2
        border.width: 1
        Layout.fillWidth: true
        Layout.minimumWidth: root.minWidth
        implicitHeight: Math.max(64, deviceList.contentHeight + 16)
        color: Cpp_ThemeManager.colors["groupbox_background"]
        border.color: Cpp_ThemeManager.colors["groupbox_border"]

        Label {
          anchors.centerIn: parent
          visible: deviceList.count === 0
          font: Cpp_Misc_CommonFonts.uiFont
          color: Cpp_ThemeManager.colors["placeholder_text"]
          text: Cpp_Joysticks.available
                ? qsTr("No joystick is connected. Plug one in and it appears here.")
                : qsTr("Joystick input is not available on this computer.")
        }

        ListView {
          id: deviceList

          clip: true
          spacing: 4
          interactive: false
          anchors.margins: 8
          anchors.fill: parent
          model: Cpp_Joysticks.devices

          delegate: Rectangle {
            id: deviceRow

            required property var modelData

            radius: 2
            height: 32
            width: deviceList.width
            color: deviceRow.modelData.index === Cpp_Joysticks.selectedDevice
                   ? Cpp_ThemeManager.colors["highlight"]
                   : "transparent"

            MouseArea {
              anchors.fill: parent
              onClicked: Cpp_Joysticks.selectedDevice = deviceRow.modelData.index
            }

            RowLayout {
              anchors.fill: parent
              anchors.leftMargin: 4
              anchors.rightMargin: 4
              spacing: root.colSpacing

              CheckBox {
                ToolTip.delay: 700
                ToolTip.visible: hovered
                Layout.preferredWidth: root.colWOn
                checked: deviceRow.modelData.enabled
                objectName: "joysticks.deviceEnabled"
                ToolTip.text: qsTr("Turn off to ignore this joystick completely.")
                onToggled: Cpp_Joysticks.setDeviceEnabled(deviceRow.modelData.index, checked)
              }

              Label {
                elide: Text.ElideRight
                Layout.fillWidth: true
                text: deviceRow.modelData.name
                font: Cpp_Misc_CommonFonts.uiFont
                color: deviceRow.modelData.index === Cpp_Joysticks.selectedDevice
                       ? Cpp_ThemeManager.colors["highlighted_text"]
                       : Cpp_ThemeManager.colors["text"]
              }

              ComboBox {
                model: root.slotChoices()
                font: Cpp_Misc_CommonFonts.uiFont
                objectName: "joysticks.deviceSlot"
                Layout.preferredWidth: root.colWSlot
                enabled: deviceRow.modelData.enabled
                currentIndex: deviceRow.modelData.slot
                onActivated: (index) => Cpp_Joysticks.setDeviceSlot(deviceRow.modelData.index, index)
              }
            }
          }
        }
      }
    }

    //
    // Section 3: Live readings of the selected joystick
    //
    ColumnLayout {
      spacing: 4
      Layout.fillWidth: true
      visible: Cpp_Joysticks.selectedDevice >= 0

      Label {
        text: qsTr("Live Input")
        font: Cpp_Misc_CommonFonts.customUiFont(0.75, true)
        color: Cpp_ThemeManager.colors["pane_section_label"]
        Component.onCompleted: font.capitalization = Font.AllUppercase
      }

      Rectangle {
        radius: 2
        border.width: 1
        Layout.fillWidth: true
        Layout.minimumWidth: root.minWidth
        implicitHeight: readings.implicitHeight + 16
        color: Cpp_ThemeManager.colors["groupbox_background"]
        border.color: Cpp_ThemeManager.colors["groupbox_border"]

        ColumnLayout {
          id: readings

          spacing: 8
          anchors.margins: 8
          anchors.fill: parent

          Flow {
            spacing: 12
            Layout.fillWidth: true

            Repeater {
              model: Cpp_Joysticks.axes

              delegate: Row {
                id: axisCell

                required property int index
                required property var modelData

                spacing: 6

                Label {
                  width: 52
                  text: qsTr("Axis %1").arg(axisCell.index)
                  font: Cpp_Misc_CommonFonts.uiFont
                  color: Cpp_ThemeManager.colors["placeholder_text"]
                }

                Rectangle {
                  width: 96
                  height: 12
                  radius: 2
                  border.width: 1
                  anchors.verticalCenter: parent.verticalCenter
                  color: Cpp_ThemeManager.colors["window"]
                  border.color: Cpp_ThemeManager.colors["widget_border"]

                  Rectangle {
                    y: 2
                    width: 4
                    radius: 1
                    height: parent.height - 4
                    color: Cpp_ThemeManager.colors["highlight"]
                    x: 2 + (parent.width - 8) * (axisCell.modelData + 1) * 0.5
                  }
                }
              }
            }
          }

          Flow {
            spacing: 6
            Layout.fillWidth: true

            Repeater {
              model: Cpp_Joysticks.buttons

              delegate: Rectangle {
                id: buttonCell

                required property int index
                required property var modelData

                width: 26
                height: 22
                radius: 2
                border.width: 1
                border.color: Cpp_ThemeManager.colors["widget_border"]
                color: buttonCell.modelData ? Cpp_ThemeManager.colors["highlight"]
                                            : Cpp_ThemeManager.colors["window"]

                Label {
                  anchors.centerIn: parent
                  text: buttonCell.index
                  font: Cpp_Misc_CommonFonts.monoFont
                  color: buttonCell.modelData ? Cpp_ThemeManager.colors["highlighted_text"]
                                              : Cpp_ThemeManager.colors["text"]
                }
              }
            }

            Repeater {
              model: Cpp_Joysticks.hats

              delegate: Label {
                id: hatCell

                required property int index
                required property var modelData

                leftPadding: 8
                font: Cpp_Misc_CommonFonts.uiFont
                color: Cpp_ThemeManager.colors["text"]
                text: hatCell.modelData < 0
                      ? qsTr("Hat %1: centered").arg(hatCell.index)
                      : qsTr("Hat %1: %2°").arg(hatCell.index).arg(hatCell.modelData)
              }
            }
          }
        }
      }
    }

    //
    // Section 4: The project's controls and what drives each one
    //
    ColumnLayout {
      spacing: 4
      Layout.fillWidth: true
      Layout.fillHeight: true

      Label {
        text: qsTr("Controls")
        font: Cpp_Misc_CommonFonts.customUiFont(0.75, true)
        color: Cpp_ThemeManager.colors["pane_section_label"]
        Component.onCompleted: font.capitalization = Font.AllUppercase
      }

      Rectangle {
        radius: 2
        border.width: 1
        Layout.fillWidth: true
        Layout.fillHeight: true
        Layout.minimumHeight: 200
        Layout.minimumWidth: root.minWidth
        color: Cpp_ThemeManager.colors["groupbox_background"]
        border.color: Cpp_ThemeManager.colors["groupbox_border"]

        Label {
          width: parent.width - 32
          anchors.centerIn: parent
          wrapMode: Text.WordWrap
          visible: Cpp_Joysticks.bindings.length === 0
          font: Cpp_Misc_CommonFonts.uiFont
          horizontalAlignment: Text.AlignHCenter
          color: Cpp_ThemeManager.colors["placeholder_text"]
          text: qsTr("This project has no sliders, knobs, buttons or switches yet. "
                     + "Add an output panel in the Project Editor first.")
        }

        //
        // One grid for every control, so each column is as wide as its longest entry and the
        // names, inputs, statuses and buttons line up from row to row
        //
        Flickable {
          id: bindingList

          clip: true
          anchors.margins: 8
          contentWidth: width
          anchors.fill: parent
          boundsBehavior: Flickable.StopAtBounds
          contentHeight: bindingGrid.implicitHeight

          ScrollBar.vertical: ScrollBar {
            policy: ScrollBar.AsNeeded
          }

          GridLayout {
            id: bindingGrid

            columns: 5
            rowSpacing: 2
            width: bindingList.width - 12
            columnSpacing: root.colSpacing

            Repeater {
              model: Cpp_Joysticks.bindings

              delegate: Label {
                required property int index
                required property var modelData

                Layout.row: index
                Layout.column: 0
                Layout.fillWidth: true
                elide: Text.ElideRight
                font: Cpp_Misc_CommonFonts.uiFont
                color: Cpp_ThemeManager.colors["text"]
                text: modelData.group + " / " + modelData.control
              }
            }

            Repeater {
              model: Cpp_Joysticks.bindings

              delegate: Label {
                required property int index
                required property var modelData

                Layout.row: index
                Layout.column: 1
                Layout.minimumWidth: implicitWidth
                font: Cpp_Misc_CommonFonts.uiFont
                color: modelData.bound ? Cpp_ThemeManager.colors["text"]
                                       : Cpp_ThemeManager.colors["placeholder_text"]
                text: root.isWaiting(modelData) ? qsTr("Move a stick or press a button…")
                                                : root.inputText(modelData)
              }
            }

            Repeater {
              model: Cpp_Joysticks.bindings

              delegate: Label {
                required property int index
                required property var modelData

                Layout.row: index
                Layout.column: 2
                text: modelData.status
                Layout.minimumWidth: implicitWidth
                font: Cpp_Misc_CommonFonts.uiFont
                color: Cpp_ThemeManager.colors["placeholder_text"]
              }
            }

            Repeater {
              model: Cpp_Joysticks.bindings

              delegate: Button {
                required property int index
                required property var modelData

                Layout.row: index
                Layout.column: 3
                Layout.fillWidth: true
                objectName: "joysticks.learn"
                font: Cpp_Misc_CommonFonts.uiFont
                enabled: deviceList.count > 0 && !app.runtimeMode
                text: root.isWaiting(modelData) ? qsTr("Cancel") : qsTr("Learn")
                ToolTip.delay: 700
                ToolTip.visible: hovered
                ToolTip.text: qsTr("Bind this control to the next stick you move or "
                                   + "button you press.")
                onClicked: {
                  if (root.isWaiting(modelData)) {
                    Cpp_Joysticks.cancelLearn()
                    return
                  }

                  root.learnGroup = modelData.groupId
                  root.learnWidget = modelData.widgetId
                  Cpp_Joysticks.learn(root.learnGroup, root.learnWidget)
                }
              }
            }

            Repeater {
              model: Cpp_Joysticks.bindings

              delegate: Widgets.IconButton {
                required property int index
                required property var modelData

                iconSize: 14
                Layout.column: 4
                Layout.row: index
                ToolTip.delay: 700
                ToolTip.visible: hovered
                objectName: "joysticks.unbind"
                icon.source: "qrc:/icons/buttons/clear.svg"
                enabled: modelData.bound && !app.runtimeMode
                ToolTip.text: qsTr("Remove this control's joystick binding.")
                onClicked: Cpp_Joysticks.unbind(modelData.groupId, modelData.widgetId)
              }
            }
          }
        }
      }

      Label {
        wrapMode: Text.WordWrap
        Layout.fillWidth: true
        Layout.maximumWidth: root.minWidth
        font: Cpp_Misc_CommonFonts.uiFont
        color: Cpp_ThemeManager.colors["placeholder_text"]
        text: qsTr("Dead zone, invert, rate mode and Hold are set on each control's page "
                   + "in the Project Editor.")
      }
    }

    //
    // Footer
    //
    RowLayout {
      spacing: 8
      Layout.topMargin: 4
      Layout.fillWidth: true

      Item {
        Layout.fillWidth: true
      }

      Widgets.IconButton {
        iconSize: 16
        text: qsTr("Close")
        objectName: "joysticks.close"
        icon.source: "qrc:/icons/buttons/close.svg"
        onClicked: root.close()
      }
    }
  }
}
