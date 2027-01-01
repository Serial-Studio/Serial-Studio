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

import QtCore
import QtQuick
import QtQuick.Layouts
import QtQuick.Controls

import SerialStudio
import "SetupPanes" as SetupPanes
import "../../Widgets" as Widgets

Widgets.Pane {
  id: root

  title: qsTr("Setup")
  implicitHeight: layout.implicitHeight + 32
  icon: Cpp_Misc_IconRegistry.icon("panes", "setup", 16)

  //
  // Custom properties
  //
  property int userPaneWidth: 340
  readonly property int maxItemWidth: layout.width
  readonly property int displayedWidth: Math.max(kMinPaneWidth, userPaneWidth)
  readonly property int kMinPaneWidth: Math.max(280, Math.ceil(modeBar.labelsWidth) + 24)
  readonly property bool dataExportAllowed:
    Cpp_AppState.operationMode !== SerialStudio.ConsoleOnly

  //
  // Uppercase caption above each block of the pane
  //
  component ModeButton: Widgets.IconButton {
    id: _modeButton

    property string label: ""
    property int mode: SerialStudio.ConsoleOnly
    readonly property bool current: Cpp_AppState.operationMode === mode
    readonly property real fullWidth: _labelMetrics.advanceWidth(label) + iconSize + 6
                                      + leftPadding + rightPadding

    Accessible.name: label
    Accessible.checkable: true
    Accessible.checked: current
    text: modeBar.roomy ? label : ""

    FontMetrics {
      id: _labelMetrics

      font: _modeButton.font
    }

    flat: true
    iconSize: 20
    leftPadding: 8
    rightPadding: 8
    implicitHeight: 32
    Layout.fillWidth: true
    icon.color: "transparent"
    Layout.alignment: Qt.AlignVCenter
    onClicked: {
      if (Cpp_AppState.operationMode !== mode)
        Cpp_AppState.operationMode = mode
    }
  }

  component SectionLabel: Label {
    font: Cpp_Misc_CommonFonts.customUiFont(0.75, true)
    color: Cpp_ThemeManager.colors["pane_section_label"]
    Component.onCompleted: font.capitalization = Font.AllUppercase
  }

  //
  // One recording target: its name on the left, its switch on the right
  //
  component RecordRow: Item {
    id: _record

    property string text
    property bool last: false
    default property alias control: _recordRow.data

    implicitHeight: 34
    Layout.fillWidth: true
    opacity: enabled ? 1 : 0.5

    Behavior on opacity {
      NumberAnimation {
        duration: 140
      }
    }

    RowLayout {
      id: _recordRow

      spacing: 8
      anchors.fill: parent
      anchors.leftMargin: 12
      anchors.rightMargin: 4

      Label {
        text: _record.text
        Layout.fillWidth: true
        elide: Label.ElideRight
      }
    }

    Rectangle {
      height: 1
      visible: !_record.last
      anchors.leftMargin: 12
      anchors.left: parent.left
      anchors.right: parent.right
      anchors.bottom: parent.bottom
      color: Cpp_ThemeManager.colors["groupbox_border"]
    }
  }

  //
  // Save settings
  //
  Settings {
    category: "SetupPanel"
    property alias paneWidth: root.userPaneWidth
  }

  //
  // API server / remote attach status indicator
  //
  actionComponent: Component {
    Widgets.ApiStatusIndicator {}
  }

  //
  // Use page item to set application palette
  //
  Widgets.ThemedPage {
    implicitWidth: 0
    anchors.fill: parent
    anchors.topMargin: -16
    anchors.leftMargin: -9
    anchors.rightMargin: -9
    anchors.bottomMargin: -9

    //
    // Control arrangement
    //
    ColumnLayout {
      id: layout

      anchors {
        fill: parent
        topMargin: 10
        leftMargin: 9
        rightMargin: 9
        bottomMargin: 9
      }

      spacing: 4

      //
      // Operation mode toolbar: the same band, height and button look as the console toolbar
      //
      Rectangle {
        id: modeBar

        readonly property bool roomy: width >= labelsWidth + 24
        readonly property real labelsWidth: _modeConsole.fullWidth + _modeQuickPlot.fullWidth
                                            + _modeProject.fullWidth

        clip: true
        implicitHeight: 48
        Layout.topMargin: -10
        Layout.leftMargin: -9
        Layout.rightMargin: -9
        Layout.fillWidth: true
        Layout.bottomMargin: 6
        enabled: app.ioEnabled
        Accessible.role: Accessible.ToolBar
        Accessible.name: qsTr("Operation Mode")
        color: Cpp_ThemeManager.colors["window_toolbar_background"]

        Rectangle {
          height: 1
          width: parent.width
          anchors.bottom: parent.bottom
          color: Cpp_ThemeManager.colors["window_border"]
        }

        //
        // Selection marker: one wash that slides to the current mode, so the buttons carry no
        // checked fill of their own
        //
        Rectangle {
          id: modeMarker

          property Item previous: target
          readonly property Item target: _modeConsole.current ? _modeConsole
                                       : _modeQuickPlot.current ? _modeQuickPlot : _modeProject

          radius: 5
          border.width: 1
          width: target.width
          height: target.height
          x: modeRow.x + target.x
          y: modeRow.y + target.y
          color: Qt.alpha(Cpp_ThemeManager.colors["text"], 0.12)
          border.color: Qt.alpha(Cpp_ThemeManager.colors["text"], 0.25)

          onTargetChanged: {
            if (previous && target && previous !== target && !Cpp_Misc_GraphicsBackend.reduceMotion) {
              _markerSlide.from = previous.x - target.x
              _markerSlide.restart()
            }

            previous = target
          }

          transform: Translate {
            id: _markerShift
          }

          NumberAnimation {
            id: _markerSlide

            to: 0
            property: "x"
            duration: 180
            target: _markerShift
            easing.type: Easing.OutCubic
          }
        }

        RowLayout {
          id: modeRow

          spacing: 4

          anchors {
            leftMargin: 8
            rightMargin: 8
            left: parent.left
            right: parent.right
            verticalCenter: parent.verticalCenter
          }

          ModeButton {
            id: _modeConsole

            label: qsTr("Console")
            mode: SerialStudio.ConsoleOnly
            objectName: "setup.operationMode.consoleOnly"
            icon.source: Cpp_Misc_IconRegistry.icon("commands", "console", 32)
            ToolTip.text: qsTr("Shows incoming data as text or hex. Nothing is parsed or plotted.")
          }

          ModeButton {
            id: _modeQuickPlot

            label: qsTr("Quick Plot")
            mode: SerialStudio.QuickPlot
            icon.source: Cpp_Misc_IconRegistry.icon("commands", "plotting", 32)
            objectName: "setup.operationMode.quickPlot"
            ToolTip.text: qsTr("Plots every line the device sends. Values separated by commas, "
                               + "tabs, or spaces, name and value pairs, units, and one-line JSON "
                               + "are detected automatically.")
          }

          ModeButton {
            id: _modeProject

            label: qsTr("Project")
            mode: SerialStudio.ProjectFile
            objectName: "setup.operationMode.projectFile"
            icon.source: Cpp_Misc_IconRegistry.icon("commands", "project-setup", 32)
            ToolTip.text: qsTr("Builds the dashboard from a project made in the Project Editor.")
          }
        }
      }

      //
      // Map file selector button
      //
      Widgets.PushButton {
        objectName: "setup.openProject"

        leftPadding: 10
        rightPadding: 10
        ToolTip.delay: 700
        Layout.fillWidth: true
        ToolTip.visible: hovered && enabled
        Layout.maximumWidth: root.maxItemWidth
        ToolTip.text: qsTr("Change Project File")
        icon.source: "qrc:/icons/buttons/open.svg"
        onClicked: Cpp_JSON_ProjectModel.openJsonFile()
        visible: Cpp_AppState.operationMode === SerialStudio.ProjectFile
        text: Cpp_AppState.projectFileName.length ? Cpp_AppState.projectFileName
                                                  : qsTr("Select Project File…")
      }

      //
      // Device declaration offer
      //
      Widgets.PushButton {
        objectName: "setup.declaration.adopt"

        Layout.fillWidth: true
        text: qsTr("Use Device Dashboard")
        Layout.maximumWidth: root.maxItemWidth
        onClicked: Cpp_JSON_DeclarationWatch.adopt()
        visible: Cpp_AppState.operationMode === SerialStudio.ProjectFile
                 && Cpp_JSON_DeclarationWatch.pendingDifference
      } Widgets.PushButton {
        objectName: "setup.declaration.keep"

        Layout.fillWidth: true
        text: qsTr("Keep Project")
        Layout.maximumWidth: root.maxItemWidth
        onClicked: Cpp_JSON_DeclarationWatch.keep()
        visible: Cpp_AppState.operationMode === SerialStudio.ProjectFile
                 && Cpp_JSON_DeclarationWatch.pendingDifference
      }

      //
      // Data export switches
      //
      SectionLabel {
        Layout.topMargin: 8
        text: qsTr("Record")
      }

      Widgets.ActionGroup {
        Layout.maximumWidth: root.maxItemWidth

        RecordRow {
          text: qsTr("CSV Spreadsheet")
          enabled: root.dataExportAllowed

          Widgets.Toggle {
            id: csvLogging

            objectName: "setup.csv.exportEnabled"

            Accessible.name: qsTr("CSV Spreadsheet")
            checked: root.dataExportAllowed && Cpp_CSV_Export.exportEnabled

            onCheckedChanged: {
              if (Cpp_CSV_Export.exportEnabled !== checked)
                Cpp_CSV_Export.exportEnabled = checked
            }
          }
        }

        RecordRow {
          visible: Cpp_CommercialBuild
          enabled: root.dataExportAllowed
          text: qsTr("Historian Database")

          Widgets.Toggle {
            objectName: "setup.sessions.exportEnabled"

            Accessible.name: qsTr("Historian Database")
            checked: Cpp_CommercialBuild
                     && root.dataExportAllowed
                     && Cpp_Sessions_Export.exportEnabled

            onCheckedChanged: {
              if (!Cpp_CommercialBuild)
                return

              if (Cpp_Sessions_Export.exportEnabled !== checked)
                Cpp_Sessions_Export.exportEnabled = checked
            }
          }
        }

        RecordRow {
          text: qsTr("MDF4 Recording")
          enabled: root.dataExportAllowed

          Widgets.Toggle {
            objectName: "setup.mdf4.exportEnabled"

            Accessible.name: qsTr("MDF4 Recording")
            checked: root.dataExportAllowed && Cpp_MDF4_Export.exportEnabled

            onCheckedChanged: {
              if (Cpp_MDF4_Export.exportEnabled !== checked)
                Cpp_MDF4_Export.exportEnabled = checked
            }
          }
        }

        RecordRow {
          last: true
          text: qsTr("Console Log")

          Widgets.Toggle {
            objectName: "setup.console.exportEnabled"

            Accessible.name: qsTr("Console Log")
            checked: Cpp_Console_Export.exportEnabled

            onCheckedChanged: {
              if (Cpp_Console_Export.exportEnabled !== checked)
                Cpp_Console_Export.exportEnabled = checked
            }
          }
        }
      }

      SectionLabel {
        Layout.topMargin: 8
        text: qsTr("Device")
      }

      //
      // Multi-source redirect or driver selection
      //
      StackLayout {
        Layout.fillWidth: true
        Layout.fillHeight: true
        Layout.maximumWidth: root.maxItemWidth

        currentIndex: {
          const isProjectFile = Cpp_AppState.operationMode === SerialStudio.ProjectFile
          const multiSource   = Cpp_JSON_ProjectModel.sourceCount > 1
          return (isProjectFile && multiSource) ? 1 : 0
        }

        //
        // Normal hardware panel with drivers
        //
        ColumnLayout {
          spacing: 4

          Widgets.Combo {
            objectName: "setup.busType"

            palette.base: Cpp_ThemeManager.colors["groupbox_background"]
            Layout.fillWidth: true
            enabled: app.ioEnabled
            opacity: enabled ? 1 : 0.5
            model: Cpp_IO_Manager.availableBuses
            currentIndex: Cpp_IO_Manager.busType
            displayText: qsTr("Connection: %1").arg(currentText)

            onActivated: (index) => {
              if (Cpp_IO_Manager.busType !== index)
                Cpp_IO_Manager.busType = index
            }
          }

          SetupPanes.Hardware {
            id: hardware

            Layout.fillWidth: true
            Layout.fillHeight: true
          }
        }

        //
        // Multi-source redirect panel (loaded only when needed)
        //
        Loader {
          Layout.fillWidth: true
          Layout.fillHeight: true
          active: Cpp_AppState.operationMode === SerialStudio.ProjectFile
                  && Cpp_JSON_ProjectModel.sourceCount > 1

          sourceComponent: ColumnLayout {
            spacing: 0

            Item {
              implicitHeight: 8
            }

            Item {
              Layout.fillWidth: true
              implicitHeight: _panelLayout.implicitHeight + 24

              Rectangle {
                radius: 8
                border.width: 1
                anchors.fill: parent
                border.color: Cpp_ThemeManager.colors["groupbox_border"]
                color: Cpp_ThemeManager.colors["groupbox_background"]
              }

              ColumnLayout {
                id: _panelLayout

                spacing: 0
                anchors {
                  margins: 12
                  fill: parent
                }

                Image {
                  fillMode: Image.PreserveAspectFit
                  Layout.alignment: Qt.AlignHCenter
                  source: Cpp_Misc_IconRegistry.icon("illustrations", "multi-device", 48)
                }

                Item {
                  implicitHeight: 12
                }

                Label {
                  Layout.fillWidth: true
                  wrapMode: Text.WordWrap
                  horizontalAlignment: Text.AlignHCenter
                  color: Cpp_ThemeManager.colors["text"]
                  font: Cpp_Misc_CommonFonts.customUiFont(1.15, true)
                  text: qsTr("Multi-Device Project")
                }

                Item {
                  implicitHeight: 6
                }

                Label {
                  Layout.fillWidth: true
                  wrapMode: Text.WordWrap
                  horizontalAlignment: Text.AlignHCenter
                  color: Cpp_ThemeManager.colors["text"]
                  font: Cpp_Misc_CommonFonts.customUiFont(0.9, false)
                  text: qsTr("This project streams data from %1 independent devices.").arg(Cpp_JSON_ProjectModel.sourceCount)
                }

                Item {
                  implicitHeight: 4
                }

                Label {
                  Layout.fillWidth: true
                  wrapMode: Text.WordWrap
                  horizontalAlignment: Text.AlignHCenter
                  color: Cpp_ThemeManager.colors["pane_section_label"]
                  font: Cpp_Misc_CommonFonts.customUiFont(0.85, false)
                  text: qsTr("Each device has its own connection settings. Configure them in the Project Editor under Devices.")
                }

                Item {
                  implicitHeight: 16
                }

                Rectangle {
                  implicitHeight: 1
                  Layout.fillWidth: true
                  color: Cpp_ThemeManager.colors["groupbox_border"]
                }

                Item {
                  implicitHeight: 12
                }

                Widgets.IconButton {
                  objectName: "setup.openProjectEditor"

                  Layout.alignment: Qt.AlignHCenter
                  text: qsTr("Open Project Editor")
                  onClicked: app.showProjectEditor()
                  icon.source: "qrc:/icons/buttons/wrench.svg"
                }
              }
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
