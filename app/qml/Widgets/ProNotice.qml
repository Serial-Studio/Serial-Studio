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

Rectangle {
  id: root

  //
  // Custom properties
  //
  property var items: []
  property bool hidden: false
  property string titleText: qsTr("This project uses Pro features.")
  property string subtitleText: qsTr("This build includes the free feature set, so these parts "
                                     + "are shown with simpler fallback widgets. The official "
                                     + "Serial Studio build runs them as designed.")
  property bool activationFlag: false
  property bool closeButtonEnabled: true

  //
  // Geometry & color
  //
  border.width: 1
  implicitWidth: _body.implicitWidth + 40
  implicitHeight: _body.implicitHeight + 24
  color: Cpp_ThemeManager.colors["groupbox_background"]
  border.color: Cpp_ThemeManager.colors["groupbox_border"]

  //
  // Visibility: a Pro-feature project without an entitlement, in both build flavors (spec 0092)
  //
  onActivationFlagChanged: hidden = false
  visible: root.activationFlag && !app.proVersion && !hidden

  //
  // Accent bar
  //
  Rectangle {
    width: 4
    radius: 2
    anchors.margins: 8
    anchors.top: parent.top
    anchors.left: parent.left
    anchors.bottom: parent.bottom
    color: Cpp_ThemeManager.colors["highlight"]
  }

  //
  // Main layout
  //
  RowLayout {
    id: _body

    spacing: 16
    anchors.margins: 12
    anchors.fill: parent
    anchors.leftMargin: 24

    //
    // Title, subtitle and the features that need Pro
    //
    ColumnLayout {
      spacing: 6
      Layout.fillWidth: true
      Layout.alignment: Qt.AlignVCenter

      Label {
        text: root.titleText
        Layout.fillWidth: true
        elide: Text.ElideRight
        color: Cpp_ThemeManager.colors["text"]
        font: Cpp_Misc_CommonFonts.customUiFont(1.08, true)
      }

      Label {
        Layout.fillWidth: true
        text: root.subtitleText
        Layout.preferredWidth: 320
        wrapMode: Label.WrapAtWordBoundaryOrAnywhere
        color: Cpp_ThemeManager.colors["placeholder_text"]
      }

      Flow {
        spacing: 6
        Layout.topMargin: 2
        Layout.fillWidth: true
        visible: root.items.length > 0

        Repeater {
          model: root.items

          Rectangle {
            required property string modelData

            border.width: 1
            color: "transparent"
            radius: height / 2
            implicitHeight: 22
            implicitWidth: _item.implicitWidth + 18
            border.color: Cpp_ThemeManager.colors["groupbox_border"]

            Label {
              id: _item

              text: parent.modelData
              anchors.centerIn: parent
              color: Cpp_ThemeManager.colors["text"]
              font: Cpp_Misc_CommonFonts.customUiFont(0.85, false)
            }
          }
        }
      }
    }

    //
    // Plans first, then the way to unlock this build
    //
    ColumnLayout {
      spacing: 8
      Layout.alignment: Qt.AlignVCenter

      PrimaryButton {
        objectName: "proNotice.plans"

        implicitHeight: 34
        Layout.fillWidth: true
        text: qsTr("See Plans")
        icon.source: "qrc:/icons/buttons/buy.svg"
        onClicked: {
          if (Cpp_CommercialBuild)
            Cpp_Licensing_Polar.buy()
          else
            Qt.openUrlExternally("https://serial-studio.com/buy")
        }
      }

      SecondaryButton {
        objectName: "proNotice.activate"

        Layout.fillWidth: true
        visible: Cpp_CommercialBuild
        text: qsTr("Enter License Key")
        icon.source: "qrc:/icons/buttons/activate.svg"
        onClicked: app.showLicenseDialog()
      }

      SecondaryButton {
        objectName: "proNotice.website"

        Layout.fillWidth: true
        text: qsTr("Visit Website")
        visible: !Cpp_CommercialBuild
        icon.source: "qrc:/icons/buttons/website.svg"
        onClicked: Qt.openUrlExternally("https://serial-studio.com/")
      }
    }

    //
    // Close button
    //
    IconButton {
      objectName: "proNotice.dismiss"
      ToolTip.text: qsTr("Hide this notice")

      iconSize: 24
      opacity: 0.8
      background: Item {}
      onClicked: root.hidden = true
      visible: root.closeButtonEnabled
      icon.source: "qrc:/icons/buttons/cancel.svg"
      Layout.alignment: Qt.AlignRight | Qt.AlignTop
    }
  }
}
