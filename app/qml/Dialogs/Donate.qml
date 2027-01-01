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

  objectName: "donate"

  //
  // Window options
  //
  preferredWidth: 560
  preferredHeight: row.implicitHeight
  title: qsTr("Support Serial Studio")

  //
  // One way to help: a check mark, a title and a line of detail
  //
  component Way: RowLayout {
    id: _way

    property string title
    property string detail

    spacing: 12
    Layout.fillWidth: true

    Widgets.StatusMark {
      Layout.alignment: Qt.AlignTop
    }

    ColumnLayout {
      spacing: 1
      Layout.fillWidth: true

      Label {
        text: _way.title
        Layout.fillWidth: true
        wrapMode: Label.WordWrap
        font: Cpp_Misc_CommonFonts.boldUiFont
        color: Cpp_ThemeManager.colors["text"]
      }

      Label {
        text: _way.detail
        Layout.fillWidth: true
        wrapMode: Label.WordWrap
        color: Cpp_ThemeManager.colors["placeholder_text"]
      }
    }
  }

  //
  // Window controls
  //
  dialogContent: Item {
    implicitWidth: root.preferredWidth
    implicitHeight: row.implicitHeight

    RowLayout {
      id: row

      spacing: 26
      anchors.fill: parent

      //
      // The QR code keeps a white card on every theme so it stays scannable
      //

      // code-verify off
      Rectangle {
        radius: 10
        color: "#ffffff"
        border.width: 1
        implicitWidth: 172
        implicitHeight: 172
        Layout.topMargin: 4
        Layout.alignment: Qt.AlignTop
        border.color: Cpp_ThemeManager.colors["groupbox_border"]

        Image {
          width: 144
          height: 144
          anchors.centerIn: parent
          sourceSize: Qt.size(288, 288)
          source: "qrc:/images/buy-qr.svg"
        }
      }
      // code-verify on

      ColumnLayout {
        spacing: 0
        Layout.fillWidth: true

        Label {
          Layout.topMargin: 4
          Layout.fillWidth: true
          wrapMode: Label.WordWrap
          color: Cpp_ThemeManager.colors["text"]
          text: qsTr("Keep Serial Studio moving")
          font: Cpp_Misc_CommonFonts.customUiFont(1.7, true)
        }

        Label {
          lineHeight: 1.15
          Layout.topMargin: 8
          Layout.fillWidth: true
          Layout.bottomMargin: 20
          wrapMode: Label.WordWrap
          color: Cpp_ThemeManager.colors["placeholder_text"]
          font: Cpp_Misc_CommonFonts.customUiFont(1.08, false)
          text: qsTr("Serial Studio is free and open source. These are the ways to help it along.")
        }

        ColumnLayout {
          spacing: 12
          Layout.fillWidth: true

          Way {
            title: qsTr("Get Serial Studio Pro")
            detail: qsTr("Funds development and unlocks every feature.")
          }

          Way {
            title: qsTr("Donate")
            detail: qsTr("Any amount, through PayPal.")
          }

          Way {
            title: qsTr("Spread the word")
            detail: qsTr("Share the project, report bugs and propose features.")
          }
        }

        Widgets.PrimaryButton {
          objectName: "donate.getPro"

          Layout.topMargin: 24
          Layout.fillWidth: true
          Keys.onEnterPressed: clicked()
          Keys.onReturnPressed: clicked()
          text: qsTr("Get Serial Studio Pro")
          icon.source: "qrc:/icons/buttons/buy.svg"
          Component.onCompleted: Qt.callLater(forceActiveFocus)
          onClicked: {
            root.close()
            Qt.openUrlExternally("https://serial-studio.com/buy")
          }
        }

        RowLayout {
          spacing: 8
          Layout.topMargin: 8
          Layout.fillWidth: true

          Widgets.SecondaryButton {
            objectName: "donate.paypal"

            Layout.fillWidth: true
            Layout.preferredWidth: 1
            text: qsTr("Donate with PayPal")
            icon.source: "qrc:/icons/buttons/paypal.svg"
            onClicked: {
              root.close()
              Qt.openUrlExternally("https://www.paypal.com/donate?hosted_button_id=XN68J47QJKYDE")
            }
          }

          Widgets.SecondaryButton {
            objectName: "donate.close"

            text: qsTr("Not Now")
            Layout.fillWidth: true
            icon.source: "qrc:/icons/buttons/close.svg"
            onClicked: root.close()
            Layout.preferredWidth: 1
          }
        }
      }
    }
  }
}
