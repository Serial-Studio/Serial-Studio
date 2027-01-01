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

Item {
  id: root

  Layout.fillWidth: true
  Layout.fillHeight: true
  implicitHeight: exportLayout.implicitHeight

  ColumnLayout {
    id: exportLayout

    spacing: 12
    anchors.fill: parent

    //
    // CSV export
    //
    GroupBox {
      Layout.fillWidth: true
      title: qsTr("CSV Export")

      GridLayout {
        columns: 2
        rowSpacing: 8
        columnSpacing: 12
        anchors.fill: parent

        Label {
          Layout.fillWidth: true
          text: qsTr("Row Interval (ms)")
          color: Cpp_ThemeManager.colors["text"]
        } ComboBox {
          id: _csvIntervalCombo

          objectName: "settings.export.exportInterval"

          editable: true
          Layout.preferredWidth: 200

          property bool initializing: true

          validator: IntValidator { bottom: 0 }

          model: ["0", "10", "100", "1000"]

          function syncFromBackend() {
            const current = String(Cpp_CSV_Export.exportInterval)
            const idx = model.indexOf(current)
            if (idx !== -1)
              _csvIntervalCombo.currentIndex = idx
            else {
              _csvIntervalCombo.currentIndex = -1
              _csvIntervalCombo.editText = current
            }
          }

          function commit(text) {
            if (initializing)
              return

            const value = parseInt(text)
            if (!isNaN(value) && value >= 0
                && Cpp_CSV_Export.exportInterval !== value)
              Cpp_CSV_Export.exportInterval = value
          }

          Component.onCompleted: {
            Qt.callLater(() => {
              syncFromBackend()
              initializing = false
            })
          }

          Connections {
            target: Cpp_CSV_Export
            function onIntervalChanged() {
              if (!_csvIntervalCombo.initializing)
                _csvIntervalCombo.syncFromBackend()
            }
          }

          onAccepted: commit(editText)
          onActivated: (index) => commit(model[index])
        }

        Label {
          Layout.columnSpan: 2
          Layout.fillWidth: true
          wrapMode: Text.WordWrap
          color: Cpp_ThemeManager.colors["placeholder_text"]
          font: Cpp_Misc_CommonFonts.customUiFont(0.85, false)
          text: qsTr("Set to 0 to write a row for every frame received. Any other value writes one "
                     + "row with every channel at that interval, which keeps files small for fast or "
                     + "multi-device projects.")
        }
      }
    }

    //
    // Video export
    //
    GroupBox {
      Layout.fillWidth: true
      title: qsTr("Video Export")
      visible: Cpp_CommercialBuild

      RowLayout {
        spacing: 12
        anchors.fill: parent

        Label {
          Layout.fillWidth: true
          text: qsTr("Save Videos by Default")
          color: Cpp_ThemeManager.colors["text"]
        } Widgets.Toggle {
          id: _saveImages

          objectName: "settings.export.exportEnabled"

          Layout.rightMargin: -8
          Layout.alignment: Qt.AlignRight
          palette.highlight: Cpp_ThemeManager.colors["switch_highlight"]
          checked: Cpp_CommercialBuild && Cpp_Image_Export.exportEnabled
          onCheckedChanged: {
            if (Cpp_CommercialBuild && checked !== Cpp_Image_Export.exportEnabled)
              Cpp_Image_Export.exportEnabled = checked
          }
        }
      }
    }

    Item {
      Layout.fillHeight: true
    }
  }
}
