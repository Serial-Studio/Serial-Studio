/*
 * Serial Studio
 * https://serial-studio.com/
 *
 * Copyright (C) 2020–2025 Alex Spataru
 *
 * SPDX-License-Identifier: LicenseRef-SerialStudio-Commercial
 */

import QtQuick
import QtQuick.Layouts
import QtQuick.Controls

import "../Widgets" as Widgets

Widgets.SmartDialog {
  id: root

  objectName: "reportProgressDialog"

  staysOnTop: true
  title: qsTr("Generating Report")

  //
  // Direct CSD size hints (bypasses Page implicit-size propagation)
  //
  preferredWidth: layout.implicitWidth
  preferredHeight: layout.implicitHeight

  //
  // Auto-open / auto-close follows the busy flag
  //
  Connections {
    target: Cpp_Sessions_Manager
    function onPdfExportBusyChanged() {
      if (Cpp_Sessions_Manager.pdfExportBusy) {
        root.show()
        root.raise()
      } else {
        root.close()
      }
    }
  }

  //
  // Body
  //
  dialogContent: ColumnLayout {
    id: layout

    spacing: 12
    implicitWidth: 400

    Rectangle {
      radius: 8
      border.width: 1
      Layout.fillWidth: true
      implicitHeight: _progressLayout.implicitHeight + 24
      color: Cpp_ThemeManager.colors["groupbox_background"]
      border.color: Cpp_ThemeManager.colors["groupbox_border"]

      ColumnLayout {
        id: _progressLayout

        spacing: 10
        anchors.margins: 12
        anchors.fill: parent

        RowLayout {
          spacing: 12
          Layout.fillWidth: true

          BusyIndicator {
            implicitWidth: 28
            implicitHeight: 28
            running: Cpp_Sessions_Manager.pdfExportBusy
          }

          Label {
            Layout.fillWidth: true
            elide: Text.ElideRight
            font: Cpp_Misc_CommonFonts.uiFont
            color: Cpp_ThemeManager.colors["text"]
            text: Cpp_Sessions_Manager.pdfExportStatus.length > 0
                    ? Cpp_Sessions_Manager.pdfExportStatus
                    : qsTr("Working…")
          }

          Label {
            font: Cpp_Misc_CommonFonts.monoFont
            color: Cpp_ThemeManager.colors["placeholder_text"]
            text: qsTr("%1%").arg(Math.round(Cpp_Sessions_Manager.pdfExportProgress * 100))
          }
        }

        ProgressBar {
          to: 1.0
          from: 0.0
          Layout.fillWidth: true
          value: Cpp_Sessions_Manager.pdfExportProgress
        }
      }
    }

    Label {
      Layout.fillWidth: true
      wrapMode: Text.WordWrap
      font: Cpp_Misc_CommonFonts.uiFont
      color: Cpp_ThemeManager.colors["placeholder_text"]
      text: qsTr("This can take a few seconds for sessions with many "
               + "parameters. The window closes automatically when "
               + "the report is ready.")
    }
  }
}
