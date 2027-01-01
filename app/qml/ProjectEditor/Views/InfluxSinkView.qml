/*
 * Serial Studio - https://serial-studio.com/
 *
 * Copyright (C) 2020–2026 Alex Spataru <https://aspatru.com>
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

import QtQuick
import QtQuick.Layouts
import QtQuick.Controls

import SerialStudio
import "../../Widgets" as Widgets

Widgets.Pane {
  implicitWidth: 0
  implicitHeight: 0
  title: qsTr("InfluxDB Sink")
  icon: Cpp_Misc_IconRegistry.icon("editor", "influx", 16)

  actionComponent: EditorNavActions {}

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

      //
      // Action header: endpoint status + session counters
      //
      // Sink editor: write state and counters, then the form
      //
      EditorFormPage {
        formModel: Cpp_JSON_ProjectEditor.influxSinkModel
        banner: [
          Widgets.LedIndicator {
            diameter: 12
            Layout.leftMargin: 3
            on: Cpp_InfluxDB_Export.isOpen
            Layout.alignment: Qt.AlignVCenter
            offColor: Cpp_ThemeManager.colors["alarm"]
            onColor: Cpp_ThemeManager.colors["alarm_ok"]
          },
          Label {
            Layout.fillWidth: true
            elide: Label.ElideRight
            Layout.alignment: Qt.AlignVCenter
            color: Cpp_ThemeManager.colors["placeholder_text"]
            text: Cpp_InfluxDB_Export.isOpen
                  ? qsTr("Writing to InfluxDB")
                  : (Cpp_InfluxDB_Export.lastError.length > 0
                     ? Cpp_InfluxDB_Export.lastError
                     : qsTr("Not writing"))
          },
          Label {
            Layout.alignment: Qt.AlignVCenter
            color: Cpp_ThemeManager.colors["placeholder_text"]
            text: qsTr("%1 written, %2 dropped, %3 errors")
                  .arg(Cpp_InfluxDB_Export.pointsWritten)
                  .arg(Cpp_InfluxDB_Export.pointsDropped)
                  .arg(Cpp_InfluxDB_Export.httpErrors)
          }
        ]
      }
    }
  }
}
