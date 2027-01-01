/*
 * Serial Studio - https://serial-studio.com/
 *
 * Copyright (C) 2020-2025 Alex Spataru <https://aspatru.com>
 *
 * This file is part of the proprietary feature set of Serial Studio
 * and is licensed under the Serial Studio Commercial License.
 *
 * SPDX-License-Identifier: LicenseRef-SerialStudio-Commercial
 */

import QtQuick
import QtQuick.Layouts
import QtQuick.Controls

import SerialStudio
import "../Widgets" as Widgets
import "../MainWindow/Panes/SetupPanes" as SetupPanes

Widgets.SmartDialog {
  id: root

  objectName: "runtimeReconfigure"

  //
  // Fixed width; the height follows the layout
  //
  preferredWidth: 480
  preferredHeight: root.pageIndex === 0 ? summaryPage.implicitHeight : pickerPage.implicitHeight

  //
  // dialogMode: "failed" = auto-connect never settled; "lost" = drop mid-session.
  //
  property int pageIndex: 0
  property string dialogMode: "failed"

  readonly property bool isLost: dialogMode === "lost"

  title: isLost
         ? qsTr("Connection Lost")
         : qsTr("Device Unavailable")

  onVisibleChanged: {
    if (visible)
      pageIndex = 0
  }

  //
  // Auto-dismiss when the operator establishes a connection.
  //
  Connections {
    target: Cpp_IO_Manager
    function onConnectedChanged() {
      if (Cpp_IO_Manager.isConnected && root.visible)
        root.close()
    }
  }

  dialogContent: Item {
    implicitWidth: root.preferredWidth
    implicitHeight: root.preferredHeight

    StackLayout {

      anchors.fill: parent
      currentIndex: root.pageIndex

      //
      // Page 0: failure / loss summary
      //
      ColumnLayout {
        id: summaryPage

        spacing: 16

        RowLayout {
          spacing: 14
          Layout.fillWidth: true

          Widgets.StatusMark {
            size: 40
            kind: "warn"
            Layout.alignment: Qt.AlignTop
          }

          ColumnLayout {
            spacing: 8
            Layout.fillWidth: true

            Label {
              wrapMode: Label.Wrap
              Layout.fillWidth: true
              color: Cpp_ThemeManager.colors["text"]
              font: Cpp_Misc_CommonFonts.customUiFont(1.3, true)
              text: root.isLost
                    ? qsTr("The connection to your device was lost.")
                    : qsTr("Serial Studio couldn't reach your device.")
            }

            Label {
              Layout.fillWidth: true
              wrapMode: Text.WordWrap
              color: Cpp_ThemeManager.colors["placeholder_text"]
              text: root.isLost
                    ? qsTr("Check the cable, power, and that no other application "
                         + "has taken over the device. You can try reconnecting, "
                         + "switch to a different device, or quit.")
                    : qsTr("Make sure it's plugged in, powered on, and not already in use "
                         + "by another app. You can try again, pick a different device, "
                         + "or quit.")
            }
          }
        }

        RowLayout {
          spacing: 8
          Layout.topMargin: 4
          Layout.fillWidth: true

          Widgets.IconButton {
            objectName: "runtimeReconfigure.quit"

            text: qsTr("Quit")
            onClicked: app.quitApplication()
            icon.source: "qrc:/icons/buttons/close.svg"
          }

          Item {
            Layout.fillWidth: true
          }

          Widgets.IconButton {
            objectName: "runtimeReconfigure.pickDevice"

            text: qsTr("Pick Different Device")
            onClicked: root.pageIndex = 1
            icon.source: "qrc:/icons/buttons/wrench.svg"
          }

          Widgets.IconButton {
            objectName: "runtimeReconfigure.retry"

            highlighted: true
            enabled: !Cpp_IO_Manager.isConnected
            onClicked: Cpp_IO_Manager.connectDevice()
            icon.source: "qrc:/icons/buttons/refresh.svg"
            text: root.isLost ? qsTr("Reconnect") : qsTr("Try Again")
          }
        }
      }

      //
      // Page 1: driver picker
      //
      ColumnLayout {
        id: pickerPage

        spacing: 12

        Label {
          wrapMode: Label.Wrap
          Layout.fillWidth: true
          color: Cpp_ThemeManager.colors["text"]
          font: Cpp_Misc_CommonFonts.customUiFont(1.3, true)
          text: qsTr("Pick the correct device, then press Connect.")
        }

        Widgets.Combo {
          objectName: "runtimeReconfigure.busType"

          Layout.fillWidth: true
          opacity: enabled ? 1 : 0.5
          enabled: !Cpp_IO_Manager.isConnected
          model: Cpp_IO_Manager.availableBuses
          currentIndex: Cpp_IO_Manager.busType
          displayText: qsTr("Connection: %1").arg(currentText)
          onActivated: (index) => {
            if (Cpp_IO_Manager.busType !== index)
              Cpp_IO_Manager.busType = index
          }
        }

        ScrollView {
          id: hardwareScroll

          clip: true
          Layout.fillWidth: true
          Layout.fillHeight: true
          Layout.preferredHeight: 320
          contentWidth: availableWidth
          contentHeight: availableHeight

          SetupPanes.Hardware {
            width: hardwareScroll.availableWidth
            height: hardwareScroll.availableHeight
          }
        }

        RowLayout {
          spacing: 8
          Layout.topMargin: 8
          Layout.fillWidth: true

          Widgets.IconButton {
            objectName: "runtimeReconfigure.quitFromPicker"

            text: qsTr("Quit")
            onClicked: app.quitApplication()
            icon.source: "qrc:/icons/buttons/close.svg"
          }

          Item {
            Layout.fillWidth: true
          }

          Widgets.IconButton {
            objectName: "runtimeReconfigure.connect"

            highlighted: true
            text: qsTr("Connect")
            onClicked: Cpp_IO_Manager.connectDevice()
            icon.source: "qrc:/icons/buttons/connected.svg"
            enabled: Cpp_IO_Manager.configurationOk && !Cpp_IO_Manager.isConnected
          }
        }
      }
    }
  }
}
