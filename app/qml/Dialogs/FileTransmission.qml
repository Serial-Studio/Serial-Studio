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
import QtQuick.Layouts
import QtQuick.Controls

import QtCore as Core

import "../Widgets" as Widgets

Widgets.SmartDialog {
  id: root

  objectName: "fileTransmission"

  title: qsTr("File Transmission")

  //
  // Fixed width; the height follows the layout
  //
  preferredWidth: 480
  preferredHeight: column.implicitHeight

  //
  // Stop transmission & clear file when dialog is closed
  //
  onClosing: Cpp_IO_FileTransmission.closeFile()

  //
  // Close window when device is disconnected
  //
  Connections {
    target: Cpp_IO_Manager
    function onConnectedChanged() {
      if (!Cpp_IO_Manager.isConnected)
        root.close()
    }
  }

  //
  // Save settings
  //
  Core.Settings {
    category: "FileTransmission"
    property alias timeout: _timeout.value
    property alias interval: _interval.value
    property alias maxRetries: _retries.value
    property alias blockSize: _blockSize.value
    property alias transferMode: _modeCombo.currentIndex
  }

  //
  // Dialog layout
  //
  dialogContent: Item {
    implicitWidth: root.preferredWidth
    implicitHeight: column.implicitHeight

    ColumnLayout {
      id: column

      spacing: 12
      anchors.fill: parent

      //
      // File & protocol selection group
      //
      GroupBox {
        Layout.fillWidth: true

        GridLayout {
          columns: 2
          rowSpacing: 8
          columnSpacing: 12
          anchors.fill: parent

          //
          // Transfer mode selector
          //
          Label {
            opacity: enabled ? 1 : 0.5
            text: qsTr("Transfer Protocol")
            enabled: !Cpp_IO_FileTransmission.active
          } RowLayout {
            spacing: 8
            Layout.fillWidth: true
            opacity: enabled ? 1 : 0.5
            enabled: !Cpp_IO_FileTransmission.active

            Widgets.Combo {
              id: _modeCombo

              objectName: "fileTransmission.transferMode"

              Layout.fillWidth: true
              model: Cpp_IO_FileTransmission.transferModes
              currentIndex: Cpp_IO_FileTransmission.transferMode
              onActivated: (index) => {
                if (Cpp_IO_FileTransmission.transferMode !== index)
                  Cpp_IO_FileTransmission.transferMode = index
              }
            }
          }

          //
          // File selection
          //
          Label {
            opacity: enabled ? 1 : 0.5
            text: qsTr("File Selection")
            enabled: !Cpp_IO_FileTransmission.active
          } RowLayout {
            spacing: 8
            Layout.fillWidth: true
            opacity: enabled ? 1 : 0.5
            enabled: !Cpp_IO_FileTransmission.active

            Widgets.LineField {
              objectName: "fileTransmission.fileName"

              enabled: false
              Layout.fillWidth: true
              Layout.alignment: Qt.AlignVCenter
              text: Cpp_IO_FileTransmission.fileName
            }

            Widgets.PushButton {
              objectName: "fileTransmission.selectFile"

              text: qsTr("Select File…")
              Layout.alignment: Qt.AlignVCenter
              icon.source: "qrc:/icons/buttons/open.svg"
              icon.color: Cpp_ThemeManager.colors["text"]
              onClicked: Cpp_IO_FileTransmission.openFile()
            }
          }

          //
          // Interval (plain text / raw binary modes)
          //
          Label {
            opacity: enabled ? 1 : 0.5
            text: qsTr("Transmission Interval")
            visible: _modeCombo.currentIndex <= 1
            enabled: !Cpp_IO_FileTransmission.active
          } RowLayout {
            spacing: 8
            Layout.fillWidth: true
            opacity: enabled ? 1 : 0.5
            visible: _modeCombo.currentIndex <= 1
            enabled: !Cpp_IO_FileTransmission.active

            Widgets.SpinBox {
              id: _interval

              objectName: "fileTransmission.interval"

              from: 0
              to: 10000
              editable: true
              Layout.fillWidth: true
              Layout.alignment: Qt.AlignVCenter
              value: Cpp_IO_FileTransmission.lineTransmissionInterval
              onValueChanged: {
                if (value !== Cpp_IO_FileTransmission.lineTransmissionInterval)
                  Cpp_IO_FileTransmission.lineTransmissionInterval = value
              }
            }

            Label {
              text: qsTr("ms")
              Layout.alignment: Qt.AlignVCenter
              color: Cpp_ThemeManager.colors["text"]
            }
          }

          //
          // Block size (raw binary / ZMODEM)
          //
          Label {
            text: qsTr("Block Size")
            opacity: enabled ? 1 : 0.5
            enabled: !Cpp_IO_FileTransmission.active
            visible: _modeCombo.currentIndex === 1 || _modeCombo.currentIndex === 5
          } RowLayout {
            spacing: 8
            Layout.fillWidth: true
            opacity: enabled ? 1 : 0.5
            enabled: !Cpp_IO_FileTransmission.active
            visible: _modeCombo.currentIndex === 1 || _modeCombo.currentIndex === 5

            Widgets.SpinBox {
              id: _blockSize

              objectName: "fileTransmission.blockSize"

              from: 64
              to: 8192
              stepSize: 64
              editable: true
              Layout.fillWidth: true
              Layout.alignment: Qt.AlignVCenter
              value: Cpp_IO_FileTransmission.blockSize
              onValueChanged: {
                if (value !== Cpp_IO_FileTransmission.blockSize)
                  Cpp_IO_FileTransmission.blockSize = value
              }
            }

            Label {
              text: qsTr("bytes")
              Layout.alignment: Qt.AlignVCenter
              color: Cpp_ThemeManager.colors["text"]
            }
          }

          //
          // Timeout (protocol modes only)
          //
          Label {
            text: qsTr("Timeout")
            opacity: enabled ? 1 : 0.5
            visible: _modeCombo.currentIndex >= 2
            enabled: !Cpp_IO_FileTransmission.active
          } RowLayout {
            spacing: 8
            Layout.fillWidth: true
            opacity: enabled ? 1 : 0.5
            visible: _modeCombo.currentIndex >= 2
            enabled: !Cpp_IO_FileTransmission.active

            Widgets.SpinBox {
              id: _timeout

              objectName: "fileTransmission.timeout"

              to: 60000
              from: 1000
              stepSize: 1000
              editable: true
              Layout.fillWidth: true
              Layout.alignment: Qt.AlignVCenter
              value: Cpp_IO_FileTransmission.protocolTimeout
              onValueChanged: {
                if (value !== Cpp_IO_FileTransmission.protocolTimeout)
                  Cpp_IO_FileTransmission.protocolTimeout = value
              }
            }

            Label {
              text: qsTr("ms")
              Layout.alignment: Qt.AlignVCenter
              color: Cpp_ThemeManager.colors["text"]
            }
          }

          //
          // Max retries (protocol modes only)
          //
          Label {
            text: qsTr("Max Retries")
            opacity: enabled ? 1 : 0.5
            visible: _modeCombo.currentIndex >= 2
            enabled: !Cpp_IO_FileTransmission.active
          } RowLayout {
            spacing: 8
            Layout.fillWidth: true
            opacity: enabled ? 1 : 0.5
            visible: _modeCombo.currentIndex >= 2
            enabled: !Cpp_IO_FileTransmission.active

            Widgets.SpinBox {
              id: _retries

              objectName: "fileTransmission.maxRetries"

              from: 1
              to: 100
              editable: true
              Layout.fillWidth: true
              Layout.alignment: Qt.AlignVCenter
              value: Cpp_IO_FileTransmission.maxRetries
              onValueChanged: {
                if (value !== Cpp_IO_FileTransmission.maxRetries)
                  Cpp_IO_FileTransmission.maxRetries = value
              }
            }
          }
        }
      }

      //
      // Activity log group
      //
      GroupBox {
        Layout.fillWidth: true

        ColumnLayout {
          spacing: 8
          anchors.fill: parent

          RowLayout {
            spacing: 8
            Layout.fillWidth: true

            Label {
              Layout.fillWidth: true
              text: qsTr("Activity Log")
              font: Cpp_Misc_CommonFonts.boldUiFont
            }

            Widgets.PushButton {
              objectName: "fileTransmission.clearLog"

              flat: true
              text: qsTr("Clear")
              icon.source: "qrc:/icons/buttons/clear.svg"
              icon.color: Cpp_ThemeManager.colors["text"]
              onClicked: Cpp_IO_FileTransmission.clearLog()
            }
          }

          ScrollView {
            Layout.fillWidth: true
            Layout.preferredHeight: 150

            TextArea {
              id: _logArea

              objectName: "fileTransmission.log"

              readOnly: true
              wrapMode: Text.Wrap
              font: Cpp_Misc_CommonFonts.monoFont
              color: Cpp_ThemeManager.colors["text"]
              text: Cpp_IO_FileTransmission.logEntries.join("\n")

              //
              // Auto-scroll to bottom
              //
              onTextChanged: {
                _logArea.cursorPosition = _logArea.length
              }
            }
          }
        }
      }

      //
      // Progress & status group
      //
      GroupBox {
        Layout.fillWidth: true

        ColumnLayout {
          spacing: 6
          anchors.fill: parent

          //
          // Progress heading with the transfer details beside it
          //
          RowLayout {
            spacing: 16
            Layout.fillWidth: true

            Label {
              Layout.fillWidth: true
              text: qsTr("Progress: %1%").arg(Cpp_IO_FileTransmission.transmissionProgress)
            }

            Label {
              opacity: 0.8
              visible: text.length > 0
              text: Cpp_IO_FileTransmission.transferSpeed
              color: Cpp_ThemeManager.colors["text"]
            }

            Label {
              opacity: 0.8
              visible: text.length > 0
              color: Cpp_ThemeManager.colors["text"]
              text: {
                var sent = Cpp_IO_FileTransmission.bytesSent
                var total = Cpp_IO_FileTransmission.bytesTotal
                if (total <= 0)
                  return ""

                return qsTr("%1 / %2 bytes").arg(sent).arg(total)
              }
            }

            Label {
              visible: Cpp_IO_FileTransmission.errorCount > 0
              text: qsTr("Errors: %1").arg(Cpp_IO_FileTransmission.errorCount)
              color: Cpp_ThemeManager.colors["alarm"]
            }
          }

          ProgressBar {
            from: 0
            to: 100
            Layout.fillWidth: true
            value: Cpp_IO_FileTransmission.transmissionProgress
          }

          //
          // Status text
          //
          Label {
            opacity: 0.7
            Layout.fillWidth: true
            elide: Text.ElideRight
            visible: text.length > 0
            color: Cpp_ThemeManager.colors["text"]
            text: Cpp_IO_FileTransmission.statusText
          }
        }
      }

      //
      // Start / stop button
      //
      Widgets.PrimaryButton {
        objectName: "fileTransmission.toggle"

        Layout.fillWidth: true
        checked: Cpp_IO_FileTransmission.active
        enabled: Cpp_IO_FileTransmission.fileOpen
        icon.source: {
          if (!Cpp_IO_FileTransmission.active)
            return "qrc:/icons/buttons/send.svg"

          var progress = Cpp_IO_FileTransmission.transmissionProgress
          return progress > 0 && progress < 100 ? "qrc:/icons/buttons/media-pause.svg"
                                                : "qrc:/icons/buttons/media-stop.svg"
        }
        text: {
          var progress = Cpp_IO_FileTransmission.transmissionProgress
          if (progress > 0 && progress < 100)
            return Cpp_IO_FileTransmission.active ?
                  qsTr("Pause Transmission") :
                  qsTr("Resume Transmission")

          return Cpp_IO_FileTransmission.active ?
                qsTr("Stop Transmission") :
                qsTr("Begin Transmission")
        }
        onClicked: {
          if (Cpp_IO_FileTransmission.active)
            Cpp_IO_FileTransmission.stopTransmission()
          else
            Cpp_IO_FileTransmission.beginTransmission()
        }
      }
    }
  }
}
