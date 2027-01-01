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

// Notifications page (Pro only): zero implicit height in GPL builds keeps the tab indices aligned.
Item {
  id: root

  Layout.fillWidth: true
  Layout.fillHeight: true
  implicitHeight: Cpp_CommercialBuild ? notificationsLayout.implicitHeight : 0

  ColumnLayout {
    id: notificationsLayout

    spacing: 12
    anchors.fill: parent
    visible: Cpp_CommercialBuild

    GroupBox {
      Layout.fillWidth: true
      title: qsTr("Delivery")

      GridLayout {
        columns: 2
        rowSpacing: 8
        columnSpacing: 12
        anchors.fill: parent

        Label {
          Layout.fillWidth: true
          text: qsTr("System Notifications")
          color: Cpp_ThemeManager.colors["text"]
        } Widgets.Toggle {
          objectName: "settings.notifications.systemNotificationsEnabled"

          Layout.rightMargin: -8
          Layout.alignment: Qt.AlignRight
          checked: Cpp_Notifications.systemNotificationsEnabled
          palette.highlight: Cpp_ThemeManager.colors["switch_highlight"]
          onCheckedChanged: {
            if (checked !== Cpp_Notifications.systemNotificationsEnabled)
              Cpp_Notifications.systemNotificationsEnabled = checked
          }
        }

        Label {
          Layout.columnSpan: 2
          Layout.fillWidth: true
          wrapMode: Text.WordWrap
          color: Cpp_ThemeManager.colors["placeholder_text"]
          font: Cpp_Misc_CommonFonts.customUiFont(0.85, false)
          text: qsTr("Show Warning/Critical events as OS desktop notifications "
                     + "when Serial Studio is not the foreground window.")
        }
      }
    }

    GroupBox {
      Layout.fillWidth: true
      title: qsTr("Application Logs")

      GridLayout {
        columns: 2
        rowSpacing: 8
        columnSpacing: 12
        anchors.fill: parent

        Label {
          Layout.fillWidth: true
          text: qsTr("Route Warnings to Notifications")
          color: Cpp_ThemeManager.colors["text"]
        } Widgets.Toggle {
          objectName: "settings.notifications.routeWarningsToNotifications"

          Layout.rightMargin: -8
          Layout.alignment: Qt.AlignRight
          checked: Cpp_Notifications.routeWarningsToNotifications
          palette.highlight: Cpp_ThemeManager.colors["switch_highlight"]
          onCheckedChanged: {
            if (checked !== Cpp_Notifications.routeWarningsToNotifications)
              Cpp_Notifications.routeWarningsToNotifications = checked
          }
        }

        Label {
          Layout.columnSpan: 2
          Layout.fillWidth: true
          wrapMode: Text.WordWrap
          color: Cpp_ThemeManager.colors["placeholder_text"]
          font: Cpp_Misc_CommonFonts.customUiFont(0.85, false)
          text: qsTr("Off by default, because Serial Studio logs many minor warnings that would bury "
                     + "real alarms. Critical messages are always sent to notifications.")
        }
      }
    }

    Item {
      Layout.fillHeight: true
    }
  }
}
