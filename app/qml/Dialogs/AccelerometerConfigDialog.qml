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

import "../Widgets" as Widgets

Widgets.SmartDialog {
  id: root

  objectName: "accelerometerConfigDialog"

  //
  // Window properties
  //
  staysOnTop: true
  title: qsTr("Accelerometer Configuration")

  //
  // Fixed width; the height follows the layout
  //
  preferredWidth: 340
  preferredHeight: layout.implicitHeight

  //
  // Accelerometer data model pointer
  //
  property var accelModel: null

  //
  // Parse and format decimals the way the locale-aware validator reads them; NaN on bad input
  //
  function parseDecimal(text) {
    try {
      return Number.fromLocaleString(Qt.locale(), text)
    } catch (e) {
      return NaN
    }
  }

  function formatDecimal(text) {
    return text.replace(".", Qt.locale().decimalPoint)
  }

  //
  // Display the dialog & load data model properties into the UI
  //
  function openDialog(model) {
    root.accelModel = model

    if (model) {
      maxGField.text = root.formatDecimal(model.maxG.toFixed(1))
      inputInGSwitch.checked = model.inputInG
    }

    root.show()
    root.raise()
  }

  //
  // Modify the accelerometer g-force range
  //
  function applyMaxG() {
    if (!accelModel)
      return

    const val = root.parseDecimal(maxGField.text)
    if (!isNaN(val) && val >= 0.5)
      accelModel.maxG = val
    else
      maxGField.text = root.formatDecimal(accelModel.maxG.toFixed(1))
  }

  //
  // Dialog controls
  //
  dialogContent: Item {
    implicitWidth: root.preferredWidth
    implicitHeight: layout.implicitHeight

    ColumnLayout {
      id: layout

      spacing: 12
      anchors.fill: parent

      //
      // Help text
      //
      Label {
        Layout.fillWidth: true
        wrapMode: Text.WordWrap
        color: Cpp_ThemeManager.colors["placeholder_text"]
        text: qsTr("Configure the accelerometer display range and input units.")
      }

      //
      // Display range configuration
      //
      GroupBox {
        Layout.fillWidth: true
        title: qsTr("Display Range")

        GridLayout {
          columns: 2
          rowSpacing: 8
          columnSpacing: 12
          anchors.fill: parent

          Label {
            text: qsTr("Max G")
            color: Cpp_ThemeManager.colors["text"]
          }

          Widgets.LineField {
            id: maxGField

            objectName: "accelerometerConfigDialog.maxG"

            selectByMouse: true
            Layout.fillWidth: true
            validator: DoubleValidator {
              bottom: 0.5
            }
            font: Cpp_Misc_CommonFonts.monoFont
            placeholderText: qsTr("Enter max G value")
            onTextChanged: {
              if (activeFocus && acceptableInput)
                Qt.callLater(root.applyMaxG)
            }
          }
        }
      }

      //
      // Input Configuration
      //
      GroupBox {
        Layout.fillWidth: true
        title: qsTr("Input Configuration")

        RowLayout {
          spacing: 8
          anchors.fill: parent

          Label {
            Layout.fillWidth: true
            text: qsTr("Input already in G")
            color: Cpp_ThemeManager.colors["text"]
          }

          Widgets.Toggle {
            id: inputInGSwitch

            objectName: "accelerometerConfigDialog.inputInG"

            onToggled: {
              if (root.accelModel)
                root.accelModel.inputInG = checked
            }
          }
        }
      }

      //
      // Dialog buttons
      //
      RowLayout {
        spacing: 8
        Layout.topMargin: 8
        Layout.fillWidth: true

        Item {
          Layout.fillWidth: true
        }

        Widgets.IconButton {
          objectName: "accelerometerConfigDialog.close"

          text: qsTr("Close")
          onClicked: root.close()
          icon.source: "qrc:/icons/buttons/close.svg"
        }
      }
    }
  }
}
