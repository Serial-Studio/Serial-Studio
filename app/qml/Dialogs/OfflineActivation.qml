/*
 * Serial Studio - https://serial-studio.com/
 *
 * Copyright (C) 2020–2025 Alex Spataru <https://aspatru.com>
 *
 * This file is part of the proprietary feature set of Serial Studio
 * and is licensed under the Serial Studio Commercial License.
 *
 * Redistribution, modification, or use of this file in any form
 * is permitted only under the terms of a valid commercial license
 * obtained from the author.
 *
 * This file may NOT be used in any build distributed under the
 * GNU General Public License (GPL) unless explicitly authorized
 * by a separate commercial agreement.
 *
 * For license terms, see:
 * https://github.com/Serial-Studio/Serial-Studio/blob/master/LICENSE.md
 *
 * SPDX-License-Identifier: LicenseRef-SerialStudio-Commercial
 */

import QtCore
import QtQuick
import QtQuick.Dialogs
import QtQuick.Layouts
import QtQuick.Controls

import "../Widgets" as Widgets

Widgets.SmartDialog {
  id: root

  objectName: "offlineActivation"

  //
  // Window options
  //
  preferredWidth: 500
  title: qsTr("Activate Offline")
  preferredHeight: column.implicitHeight

  //
  // One numbered step: the rail joins it to the next one
  //
  component Step: RowLayout {
    id: _step

    property int number
    property string title
    property string detail
    property bool last: false
    default property alias actions: _actions.data

    spacing: 14
    Layout.fillWidth: true

    ColumnLayout {
      spacing: 0
      Layout.fillHeight: true
      Layout.alignment: Qt.AlignTop

      Rectangle {
        radius: 13
        implicitWidth: 26
        implicitHeight: 26
        color: Cpp_ThemeManager.colors["highlight"]

        Label {
          text: _step.number
          anchors.centerIn: parent
          font: Cpp_Misc_CommonFonts.boldUiFont
          color: Cpp_ThemeManager.colors["highlighted_text"]
        }
      }

      Rectangle {
        implicitWidth: 2
        visible: !_step.last
        Layout.fillHeight: true
        Layout.alignment: Qt.AlignHCenter
        color: Cpp_ThemeManager.colors["groupbox_border"]
      }
    }

    ColumnLayout {
      spacing: 4
      Layout.fillWidth: true
      Layout.bottomMargin: _step.last ? 0 : 22

      Label {
        text: _step.title
        Layout.topMargin: 3
        Layout.fillWidth: true
        wrapMode: Label.WordWrap
        color: Cpp_ThemeManager.colors["text"]
        font: Cpp_Misc_CommonFonts.customUiFont(1.08, true)
      }

      Label {
        text: _step.detail
        Layout.fillWidth: true
        wrapMode: Label.WordWrap
        color: Cpp_ThemeManager.colors["placeholder_text"]
      }

      RowLayout {
        id: _actions

        spacing: 8
        Layout.topMargin: 8
        Layout.fillWidth: true
      }
    }
  }

  //
  // Wizard body: three steps to trade a device file for a license file
  //
  dialogContent: Item {
    implicitWidth: root.preferredWidth
    implicitHeight: column.implicitHeight

    ColumnLayout {
      id: column

      spacing: 0
      anchors.fill: parent

      Label {
        Layout.topMargin: 4
        Layout.fillWidth: true
        wrapMode: Label.WordWrap
        text: qsTr("Activate without internet")
        color: Cpp_ThemeManager.colors["text"]
        font: Cpp_Misc_CommonFonts.customUiFont(1.7, true)
      }

      Label {
        lineHeight: 1.15
        Layout.topMargin: 8
        Layout.fillWidth: true
        Layout.bottomMargin: 24
        wrapMode: Label.WordWrap
        color: Cpp_ThemeManager.colors["placeholder_text"]
        font: Cpp_Misc_CommonFonts.customUiFont(1.08, false)
        text: qsTr("Three steps. This computer never needs a connection or an account.")
      }

      //
      // Step 1: export the device file
      //
      Step {
        number: 1
        title: qsTr("Save your device file")
        detail: qsTr("Save this computer's device file. It identifies this machine and contains no personal information.")

        Widgets.SecondaryButton {
          objectName: "offlineActivation.saveDevice"

          icon.source: "qrc:/icons/buttons/save.svg"
          onClicked: _saveDialog.open()
          text: qsTr("Save Device File…")
        }

        Item {
          Layout.fillWidth: true
        }
      }

      //
      // Step 2: obtain the license file from the portal (URL shown for another machine)
      //
      Step {
        number: 2
        title: qsTr("Get your license file")
        detail: qsTr("On another computer with internet access, go to the address below, upload the device file, and enter your email and license key.")

        Widgets.LineField {
          objectName: "offlineActivation.url"

          readOnly: true
          Layout.fillWidth: true
          onTextChanged: cursorPosition = 0
          text: Cpp_Licensing_OfflineLicense.activationUrl
        }

        Widgets.SecondaryButton {
          objectName: "offlineActivation.copyUrl"

          text: qsTr("Copy")
          icon.source: "qrc:/icons/buttons/copy.svg"
          onClicked: Cpp_Misc_Utilities.copyText(Cpp_Licensing_OfflineLicense.activationUrl)
        }

        Widgets.SecondaryButton {
          objectName: "offlineActivation.openPortal"

          text: qsTr("Open in Browser")
          icon.source: "qrc:/icons/buttons/website.svg"
          onClicked: Cpp_Licensing_OfflineLicense.openActivationPortal()
        }
      }

      //
      // Step 3: import the signed license file
      //
      Step {
        number: 3
        last: true
        title: qsTr("Import your license")
        detail: qsTr("Copy the license file to this computer and import it. Pro features unlock immediately.")

        Widgets.PrimaryButton {
          objectName: "offlineActivation.import"

          implicitHeight: 34
          icon.source: "qrc:/icons/buttons/activate.svg"
          onClicked: _importDialog.open()
          text: qsTr("Import License File…")
        }

        Item {
          Layout.fillWidth: true
        }
      }
    }
  }

  //
  // Step 1 file picker (write the .ssmachine device file)
  //
  FileDialog {
    id: _saveDialog

    defaultSuffix: "ssmachine"
    fileMode: FileDialog.SaveFile
    title: qsTr("Save Device File")
    onAccepted: Cpp_Licensing_OfflineLicense.exportMachineInfo(selectedFile)
    nameFilters: [qsTr("Serial Studio device file (*.ssmachine)")]
  }

  //
  // Step 3 file picker (read the signed .sslic license file)
  //
  FileDialog {
    id: _importDialog

    title: qsTr("Import License File")
    nameFilters: [qsTr("Serial Studio license (*.sslic)"), qsTr("All files (*)")]
    onAccepted: {
      if (Cpp_Licensing_OfflineLicense.activateFromFile(selectedFile))
        root.close()
    }
  }
}
