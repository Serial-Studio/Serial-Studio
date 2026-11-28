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
  property bool expandSubtitle: true
  property bool activationFlag: false
  property bool closeButtonEnabled: true

  //
  // Geometry & color
  //
  border.width: 1
  implicitWidth: showSomeSupport.implicitWidth + 16
  implicitHeight: showSomeSupport.implicitHeight + 16
  color: Cpp_ThemeManager.colors["groupbox_background"]
  border.color: Cpp_ThemeManager.colors["groupbox_border"]

  //
  // Visibility: a Pro-feature project without an entitlement, in both build flavors (spec 0092)
  //
  onActivationFlagChanged: hidden = false
  visible: root.activationFlag && !app.proVersion && !hidden

  //
  // Main layout
  //
  RowLayout {
    id: showSomeSupport

    spacing: 12
    anchors.margins: 8
    anchors.fill: parent

    //
    // Activate icon
    //
    Item {
      Layout.minimumWidth: 96
      Layout.maximumWidth: 96
      Layout.minimumHeight: 96
      Layout.maximumHeight: 96
      Layout.alignment: Qt.AlignVCenter

      Image {
        sourceSize.width: 72
        anchors.centerIn: parent
        source: Cpp_Misc_IconRegistry.icon("commands", "activate", 48)
      }
    }

    //
    // Title, subtitle and buy/activate buttons
    //
    ColumnLayout {
      spacing: 0
      Layout.fillWidth: true
      Layout.alignment: Qt.AlignVCenter

      Label {
        id: title

        text: root.titleText
        Layout.fillWidth: true
        elide: Text.ElideRight
        font: Cpp_Misc_CommonFonts.customUiFont(1.33, true)
      }

      Item {
        implicitHeight: 4
      }

      Label {
        Layout.fillWidth: true
        text: root.subtitleText
        wrapMode: Label.WrapAtWordBoundaryOrAnywhere
        Layout.maximumWidth: Math.max(expandSubtitle ? root.width - 16 - 96 - 12 : 256,
                                      title.implicitWidth)
      }

      Label {
        Layout.fillWidth: true
        wrapMode: Label.WordWrap
        visible: root.items.length > 0
        font: Cpp_Misc_CommonFonts.customUiFont(1, true)
        text: qsTr("Needs Pro: %1").arg(root.items.join(", "))
      }

      Item {
        implicitHeight: 12
      }

      RowLayout {
        Layout.fillWidth: true

        IconButton {
          horizontalPadding: 8
          text: qsTr("Visit Website")
          visible: !Cpp_CommercialBuild
          icon.source: "qrc:/icons/buttons/website.svg"
          onClicked: Qt.openUrlExternally("https://serial-studio.com/")
        }

        IconButton {
          horizontalPadding: 8
          text: qsTr("Buy License")
          icon.source: "qrc:/icons/buttons/buy.svg"

          onClicked: {
            if (Cpp_CommercialBuild)
              Cpp_Licensing_Polar.buy()
            else
              Qt.openUrlExternally("https://buy.polar.sh/polar_cl_dGRTSq01JI6xPgabcf6RPPyB3KBgxMntQ2tYi3y4bLR")
          }
        }

        IconButton {
          horizontalPadding: 8
          text: qsTr("Activate")
          visible: Cpp_CommercialBuild
          onClicked: app.showLicenseDialog()
          icon.source: "qrc:/icons/buttons/activate.svg"
        }

        Item {
          Layout.fillWidth: true
        }
      }
    }

    //
    // Close button
    //
    IconButton {
      iconSize: 32
      opacity: 0.8
      background: Item {}
      onClicked: root.hidden = true
      visible: root.closeButtonEnabled
      icon.source: "qrc:/icons/buttons/cancel.svg"
      Layout.alignment: Qt.AlignRight | Qt.AlignTop
    }
  }
}
