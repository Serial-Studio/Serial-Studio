/*
 * Serial Studio
 * https://serial-studio.com/
 *
 * Copyright (C) 2020-2025 Alex Spataru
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
import QtQuick.Layouts
import QtQuick.Controls

import "../../Widgets" as Widgets
import "." as Views

Widgets.Pane {
  id: root

  implicitWidth: 0
  implicitHeight: 0
  title: qsTr("Project Summary")
  icon: Cpp_JSON_ProjectEditor.selectedIcon

  actionComponent: EditorNavActions {}
  Component.onCompleted: Cpp_JSON_ProjectEditor.buildProjectModel()

  //
  // User interface elements
  //
  Widgets.ThemedPage {
    anchors {
      fill: parent
      leftMargin: -9
      topMargin: -16
      rightMargin: -9
      bottomMargin: -10
    }

    ColumnLayout {
      spacing: 0
      anchors.fill: parent

      Widgets.ProNotice {
        Layout.margins: -1
        Layout.bottomMargin: 0
        Layout.fillWidth: true
        closeButtonEnabled: false
        items: Cpp_JSON_ProjectModel.commercialFeatureSummary
        activationFlag: Cpp_JSON_ProjectModel.containsCommercialFeatures
      }

      Rectangle {
        id: titleBar

        implicitHeight: 48
        Layout.topMargin: -1
        Layout.fillWidth: true
        color: Cpp_ThemeManager.colors["groupbox_background"]

        Rectangle {
          height: 1
          width: parent.width
          anchors.top: parent.top
          color: Cpp_ThemeManager.colors["groupbox_border"]
        }

        Rectangle {
          height: 1
          width: parent.width
          anchors.bottom: parent.bottom
          color: Cpp_ThemeManager.colors["groupbox_border"]
        }

        RowLayout {
          anchors {
            leftMargin: 8
            rightMargin: 8
            left: parent.left
            right: parent.right
            verticalCenter: parent.verticalCenter
          }

          Label {
            text: qsTr("Project Title")
            Layout.alignment: Qt.AlignVCenter
          }

          Widgets.LineField {
            id: titleField

            Layout.fillWidth: true
            Layout.alignment: Qt.AlignVCenter
            font: Cpp_Misc_CommonFonts.uiFont
            text: Cpp_JSON_ProjectModel.title
            placeholderText: qsTr("Untitled Project")
            onTextEdited: Cpp_JSON_ProjectModel.setTitle(text)

            Connections {
              target: Cpp_JSON_ProjectModel
              function onTitleChanged() {
                if (!titleField.activeFocus)
                  titleField.text = Cpp_JSON_ProjectModel.title
              }
            }
          }

          Widgets.IconButton {
            id: settingsButton

            flat: true
            leftPadding: 8
            rightPadding: 8
            implicitHeight: 32
            text: qsTr("Settings")
            icon.color: "transparent"
            Layout.alignment: Qt.AlignVCenter
            ToolTip.text: qsTr("Project settings")
            icon.source: Cpp_Misc_IconRegistry.icon("console", "settings", 32)
            Layout.preferredWidth: implicitContentWidth + leftPadding + rightPadding
            onClicked: settingsPopup.visible ? settingsPopup.close() : settingsPopup.open()

            Popup {
              id: settingsPopup

              transformOrigin: Popup.Top
              enter: Widgets.PopupEnter {}
              exit: Widgets.PopupExit {}

              margins: 8
              padding: 12
              y: settingsButton.height + 4
              closePolicy: Popup.CloseOnEscape | Popup.CloseOnPressOutsideParent

              background: Rectangle {
                radius: 8
                opacity: 0.95
                color: Cpp_ThemeManager.colors["window"]
                border.color: Cpp_ThemeManager.colors["groupbox_border"]
              }

              contentItem: GridLayout {
                columns: 2
                rowSpacing: 10
                columnSpacing: 12

                Label {
                  text: qsTr("Time Range")
                  Layout.alignment: Qt.AlignVCenter
                }

                Widgets.SpinBox {
                  id: timeRangeField

                  readonly property var presets: [0.001, 0.002, 0.005, 0.01, 0.02, 0.05,
                                                  0.1, 0.2, 0.5, 1, 2, 5, 10, 20, 30, 60, 120, 300]

                  function nearestIndex(seconds) {
                    var best = 0
                    for (var i = 0; i < presets.length; ++i)
                      if (Math.abs(presets[i] - seconds) < Math.abs(presets[best] - seconds))
                        best = i

                    return best
                  }

                  function formatSeconds(s) {
                    return s < 1 ? (Math.round(s * 1000) + " ms") : (parseFloat(s.toFixed(3)) + " s")
                  }

                  from: 0
                  editable: true
                  to: presets.length - 1
                  Layout.fillWidth: true
                  Layout.alignment: Qt.AlignVCenter | Qt.AlignLeft
                  value: nearestIndex(Cpp_JSON_ProjectModel.plotTimeRange)

                  textFromValue: function(value, locale) {
                    return timeRangeField.formatSeconds(presets[value])
                  }

                  valueFromText: function(text, locale) {
                    var t = String(text).toLowerCase()
                    var num = parseFloat(t.replace(/[^0-9.]/g, ""))
                    if (isNaN(num))
                      return timeRangeField.value

                    var secs = (t.indexOf("ms") >= 0) ? num / 1000 : num
                    return timeRangeField.nearestIndex(secs)
                  }

                  onValueModified: Cpp_JSON_ProjectModel.setPlotTimeRange(presets[value])
                }

                Label {
                  text: qsTr("Point Count")
                  Layout.alignment: Qt.AlignVCenter
                }

                Widgets.SpinBox {
                  id: pointCountField

                  from: 10
                  to: 100000
                  stepSize: 10
                  editable: true
                  Layout.fillWidth: true
                  value: Cpp_JSON_ProjectModel.pointCount
                  Layout.alignment: Qt.AlignVCenter | Qt.AlignLeft
                  onValueModified: Cpp_JSON_ProjectModel.setPointCount(value)
                }

                Label {
                  Layout.alignment: Qt.AlignVCenter
                  text: qsTr("Change-Driven Transforms")
                }

                Widgets.Toggle {
                  Layout.leftMargin: -19
                  Layout.alignment: Qt.AlignVCenter | Qt.AlignLeft
                  checked: Cpp_JSON_ProjectModel.changeDrivenTransforms

                  ToolTip.delay: 700
                  ToolTip.visible: hovered
                  ToolTip.text: qsTr("Runs a dataset's transform only when one of its inputs "
                                     + "changes. Speeds up large projects that use Variables. Off "
                                     + "by default.")

                  onToggled: Cpp_JSON_ProjectModel.changeDrivenTransforms = checked
                }

                Label {
                  text: qsTr("Fast Lua Execution")
                  Layout.alignment: Qt.AlignVCenter
                }

                Widgets.Toggle {
                  id: fastLuaSwitch

                  Layout.leftMargin: -19
                  checked: Cpp_JSON_ProjectModel.luaFastMode
                  Layout.alignment: Qt.AlignVCenter | Qt.AlignLeft

                  ToolTip.delay: 700
                  ToolTip.visible: hovered
                  ToolTip.text: qsTr("Runs Lua scripts faster. A script stuck in an endless loop "
                                     + "can no longer be stopped, which can freeze Serial Studio. "
                                     + "Off by default.")

                  onToggled: {
                    Cpp_JSON_ProjectModel.requestLuaFastMode(checked)
                    checked = Qt.binding(function() {
                      return Cpp_JSON_ProjectModel.luaFastMode
                    })
                  }
                }

                //
                // Joystick Control on connect (spec 0149): the project asks, a hand confirms
                //
                Label {
                  visible: Cpp_CommercialBuild
                  Layout.alignment: Qt.AlignVCenter
                  text: qsTr("Joystick Control on Connect")
                }

                Widgets.Toggle {
                  Layout.leftMargin: -19
                  visible: Cpp_CommercialBuild
                  objectName: "project.joystickControlOnConnect"
                  Layout.alignment: Qt.AlignVCenter | Qt.AlignLeft
                  checked: Cpp_JSON_ProjectModel.joystickControlOnConnect

                  ToolTip.delay: 700
                  ToolTip.visible: hovered
                  ToolTip.text: qsTr("Turns Joystick Control on each time this project connects, "
                                     + "so you do not have to. The first time, and whenever a "
                                     + "different joystick is plugged in, you turn it on once "
                                     + "yourself. Off by default.")

                  onToggled: Cpp_JSON_ProjectModel.joystickControlOnConnect = checked
                }

                //
                // Historian storage (spec 0138): both apply to the next recorded session
                //
                Label {
                  visible: Cpp_CommercialBuild
                  Layout.alignment: Qt.AlignVCenter
                  text: qsTr("Compact Session Storage")
                }

                Widgets.Toggle {
                  Layout.leftMargin: -19
                  visible: Cpp_CommercialBuild
                  Layout.alignment: Qt.AlignVCenter | Qt.AlignLeft
                  checked: Cpp_JSON_ProjectModel.sessionFoldRepeats

                  ToolTip.delay: 700
                  ToolTip.visible: hovered
                  ToolTip.text: qsTr("Stores a value that repeats once per block of samples in the "
                                     + "Historian. Much smaller recordings for projects with many "
                                     + "slow datasets. Applies to the next session. Off by default.")

                  onToggled: Cpp_JSON_ProjectModel.sessionFoldRepeats = checked
                }

                Label {
                  visible: Cpp_CommercialBuild
                  Layout.alignment: Qt.AlignVCenter
                  text: qsTr("32-Bit Session Samples")
                }

                Widgets.Toggle {
                  Layout.leftMargin: -19
                  visible: Cpp_CommercialBuild
                  Layout.alignment: Qt.AlignVCenter | Qt.AlignLeft
                  checked: Cpp_JSON_ProjectModel.sessionFloat32Samples

                  ToolTip.delay: 700
                  ToolTip.visible: hovered
                  ToolTip.text: qsTr("Stores audio and other dense samples as 32-bit numbers in the "
                                     + "Historian, halving their size. Keeps about seven significant "
                                     + "digits. Applies to the next session. Off by default.")

                  onToggled: Cpp_JSON_ProjectModel.sessionFloat32Samples = checked
                }

                //
                // Aural alerts (spec 0087): the ISA-18.1 sequence override and the channel map
                //
                Label {
                  text: qsTr("Alarm Sequence")
                  Layout.alignment: Qt.AlignVCenter
                }

                Widgets.Combo {
                  id: sequenceCombo

                  readonly property var codes: ["", "A-4", "A", "M-4", "M", "R-4", "R"]
                  readonly property string letter: String(Cpp_JSON_ProjectModel.sounds.sequence ?? "")

                  Layout.fillWidth: true
                  model: [qsTr("App preference"),
                          qsTr("Automatic reset, no lock-in (A-4)"),
                          qsTr("Automatic reset, lock-in until acknowledged (A)"),
                          qsTr("Manual reset, no lock-in (M-4)"),
                          qsTr("Manual reset, lock-in until acknowledged (M)"),
                          qsTr("Ringback, no lock-in (R-4)"),
                          qsTr("Ringback, lock-in until acknowledged (R)")]
                  currentIndex: Math.max(0, codes.indexOf(letter))
                  onActivated: Cpp_JSON_ProjectEditor.setProjectSoundSequence(codes[currentIndex])

                  ToolTip.delay: 700
                  ToolTip.visible: hovered
                  ToolTip.text: qsTr("What an alarm does after it clears. Automatic reset ends it "
                                     + "by itself, manual reset waits for someone to reset it, "
                                     + "and ringback sounds a short tone when it clears. Lock-in "
                                     + "keeps it showing until it is acknowledged.")
                }

                Label {
                  text: qsTr("Channel Sounds")
                  Layout.alignment: Qt.AlignVCenter
                }

                Widgets.IconButton {
                  iconSize: 16
                  text: qsTr("Edit…")
                  Layout.alignment: Qt.AlignLeft
                  icon.source: "qrc:/icons/buttons/utilities.svg"
                  onClicked: Cpp_JSON_ProjectEditor.openChannelSoundsEditorForProject()
                }
              }
            }
          }
        }
      }

      //
      // Lazy-loaded channel sound map dialog. Activated via Cpp_JSON_ProjectEditor signal.
      //
      Loader {
        id: channelSoundsDialog

        active: false
        asynchronous: false
        source: "qrc:/serial-studio.com/gui/qml/ProjectEditor/Dialogs/ChannelSoundsEditor.qml"

        onLoaded: channelSoundsDialog.item.closing.connect(() => channelSoundsDialog.active = false)

        function show(rows) {
          channelSoundsDialog.active = true
          if (channelSoundsDialog.item)
            channelSoundsDialog.item.showDialog(rows)
        }
      }

      Connections {
        target: Cpp_JSON_ProjectEditor
        function onOpenChannelSoundsEditor(rows) {
          channelSoundsDialog.show(rows)
        }
      }

      //
      // Stacked above the diagram, whose dock area is lifted 1 px over this bar's bottom rule:
      // without it a block scrolled to the top edge paints over the rule.
      //
      Rectangle {
        id: statsBar

        z: 1
        implicitHeight: 64
        Layout.fillWidth: true
        color: Cpp_ThemeManager.colors["groupbox_background"]

        Rectangle {
          height: 1
          width: parent.width
          anchors.bottom: parent.bottom
          color: Cpp_ThemeManager.colors["groupbox_border"]
        }

        property int actionCount: 0

        Connections {
          target: Cpp_JSON_ProjectModel
          function onActionsChanged() {
            statsBar.actionCount = Cpp_JSON_ProjectModel.actionsForDiagram().length
          }
        }

        Component.onCompleted: {
          statsBar.actionCount = Cpp_JSON_ProjectModel.actionsForDiagram().length
        }

        Row {
          spacing: 0
          anchors.fill: parent

          Repeater {
            model: [
              {
                icon:     Cpp_Misc_IconRegistry.icon("editor", "device", 48),
                value:    Cpp_JSON_ProjectModel.sourceCount,
                singular: qsTr("Device"),
                plural:   qsTr("Devices")
              },
              {
                icon:     Cpp_Misc_IconRegistry.icon("editor", "group", 48),
                value:    Cpp_JSON_ProjectModel.groupCount,
                singular: qsTr("Group"),
                plural:   qsTr("Groups")
              },
              {
                icon:     Cpp_Misc_IconRegistry.icon("editor", "dataset", 48),
                value:    Cpp_JSON_ProjectModel.datasetCount,
                singular: qsTr("Dataset"),
                plural:   qsTr("Datasets")
              },
              {
                icon:     Cpp_Misc_IconRegistry.icon("editor", "action", 48),
                value:    statsBar.actionCount,
                singular: qsTr("Action"),
                plural:   qsTr("Actions")
              }
            ]

            delegate: Item {
              height: statsBar.height
              width:  statsBar.width / 4

              Rectangle {
                width: 1
                height: parent.height * 0.6
                visible: index > 0
                anchors.left: parent.left
                anchors.verticalCenter: parent.verticalCenter
                color: Cpp_ThemeManager.colors["groupbox_border"]
              }

              RowLayout {
                spacing: 8
                anchors.centerIn: parent

                Image {
                  source: modelData.icon
                  sourceSize: Qt.size(42, 42)
                  Layout.alignment: Qt.AlignVCenter
                }

                ColumnLayout {
                  spacing: 2
                  Layout.alignment: Qt.AlignVCenter

                  Item {
                    Layout.fillHeight: true
                  }

                  Label {
                    text: modelData.value
                    color: Cpp_ThemeManager.colors["text"]
                    font: Cpp_Misc_CommonFonts.customUiFont(1.2)
                  }

                  Label {
                    opacity: 0.55
                    color: Cpp_ThemeManager.colors["text"]
                    text: modelData.value === 1 ? modelData.singular : modelData.plural
                  }

                  Item {
                    Layout.fillHeight: true
                  }
                }
              }
            }
          }
        }
      }

      Views.FlowDiagram {
        id: diagram

        Layout.fillWidth: true
        Layout.fillHeight: true
        Layout.minimumHeight: 280
      }

      Rectangle {
        id: diagramToolbar

        implicitHeight: 36
        Layout.topMargin: -1
        Layout.fillWidth: true
        color: Cpp_ThemeManager.colors["groupbox_background"]

        Rectangle {
          height: 1
          width: parent.width
          anchors.top: parent.top
          color: Cpp_ThemeManager.colors["groupbox_border"]
        }

        //
        // Always-visible discovery hint (LEFT side, Apple HIG sentence case)
        //
        Label {
          opacity: 0.65
          elide: Label.ElideRight
          color: Cpp_ThemeManager.colors["text"]
          font: Cpp_Misc_CommonFonts.uiFont
          text: qsTr("Drag a block from the palette onto the diagram, or right-click "
                     + "to add one. Click a block to edit it; double-click opens its page.")

          anchors {
            leftMargin: 12
            rightMargin: 12
            left: parent.left
            right: zoomRow.left
            verticalCenter: parent.verticalCenter
          }
        }

        Row {
          id: zoomRow

          spacing: 2
          anchors {
            rightMargin: 8
            right: parent.right
            verticalCenter: parent.verticalCenter
          }

          //
          // Builder chrome switches (spec 0134): palette, links, inspector
          //
          Repeater {
            model: [
              { "name": "palette", "text": qsTr("Palette"), "on": diagram.paletteVisible,
                "tip": qsTr("Show or hide the block palette") },
              { "name": "links", "text": qsTr("Links"), "on": diagram.linksVisible,
                "tip": qsTr("Show or hide table and computed dataset links") },
              { "name": "inspector", "text": qsTr("Inspector"), "on": diagram.inspectorVisible,
                "tip": qsTr("Show or hide the settings of the selected block") }
            ]

            delegate: Rectangle {
              id: chromeSwitch

              required property var modelData

              radius: 5
              height: 26
              border.width: 1
              width: chromeLabel.implicitWidth + 16
              objectName: "diagram.toggle." + modelData.name
              border.color: Cpp_ThemeManager.colors["groupbox_border"]
              color: modelData.on ? Cpp_ThemeManager.colors["highlight"]
                                  : Cpp_ThemeManager.colors["groupbox_background"]

              Text {
                id: chromeLabel

                anchors.centerIn: parent
                text: chromeSwitch.modelData.text
                font: Cpp_Misc_CommonFonts.customUiFont(Cpp_Misc_CommonFonts.kScaleSmall)
                color: chromeSwitch.modelData.on ? Cpp_ThemeManager.colors["highlighted_text"]
                                                 : Cpp_ThemeManager.colors["text"]
              }

              MouseArea {
                hoverEnabled: true
                anchors.fill: parent
                cursorShape: Qt.PointingHandCursor
                onClicked: diagram.toggleChrome(chromeSwitch.modelData.name)

                ToolTip.delay: 700
                ToolTip.visible: containsMouse
                ToolTip.text: chromeSwitch.modelData.tip
              }
            }
          }

          Item {
            width: 8
            height: 1
          }

          Rectangle {
            radius: 5
            width: 26
            height: 26
            border.width: 1
            border.color: Cpp_ThemeManager.colors["groupbox_border"]
            color: zoomOutArea.pressed
                   ? Cpp_ThemeManager.colors["highlight"]
                   : Cpp_ThemeManager.colors["groupbox_background"]

            Text {
              // code-verify off
              text: "−"
              // code-verify on
              anchors.centerIn: parent
              font: Cpp_Misc_CommonFonts.customUiFont(Cpp_Misc_CommonFonts.kScaleLarge)
              color: zoomOutArea.pressed
                     ? Cpp_ThemeManager.colors["highlighted_text"]
                     : Cpp_ThemeManager.colors["text"]
            }

            MouseArea {
              id: zoomOutArea

              hoverEnabled: true
              anchors.fill: parent
              cursorShape: Qt.PointingHandCursor
              onClicked: diagram.zoom = Math.max(diagram.minZoom, diagram.zoom - 0.15)
            }
          }

          Rectangle {
            radius: 5
            width: 44
            height: 26
            border.width: 1
            border.color: Cpp_ThemeManager.colors["groupbox_border"]
            color: resetArea.pressed
                   ? Cpp_ThemeManager.colors["highlight"]
                   : Cpp_ThemeManager.colors["groupbox_background"]

            Text {
              anchors.centerIn: parent
              text: Math.round(diagram.zoom * 100) + "%"
              font: Cpp_Misc_CommonFonts.customUiFont(Cpp_Misc_CommonFonts.kScaleSmall)
              color: resetArea.pressed
                     ? Cpp_ThemeManager.colors["highlighted_text"]
                     : Cpp_ThemeManager.colors["text"]
            }

            MouseArea {
              id: resetArea

              hoverEnabled: true
              anchors.fill: parent
              cursorShape: Qt.PointingHandCursor
              onClicked: diagram.resetZoom()
            }
          }

          Rectangle {
            radius: 5
            width: 26
            height: 26
            border.width: 1
            border.color: Cpp_ThemeManager.colors["groupbox_border"]
            color: zoomInArea.pressed
                   ? Cpp_ThemeManager.colors["highlight"]
                   : Cpp_ThemeManager.colors["groupbox_background"]

            Text {
              text: "+"
              anchors.centerIn: parent
              font: Cpp_Misc_CommonFonts.customUiFont(Cpp_Misc_CommonFonts.kScaleLarge)
              color: zoomInArea.pressed
                     ? Cpp_ThemeManager.colors["highlighted_text"]
                     : Cpp_ThemeManager.colors["text"]
            }

            MouseArea {
              id: zoomInArea

              hoverEnabled: true
              anchors.fill: parent
              cursorShape: Qt.PointingHandCursor
              onClicked: diagram.zoom = Math.min(diagram.maxZoom, diagram.zoom + 0.15)
            }
          }
        }
      }
    }
  }
}
