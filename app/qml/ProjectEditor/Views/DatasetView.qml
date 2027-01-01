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

import SerialStudio
import "../../Widgets" as Widgets

Widgets.Pane {
  id: root

  implicitWidth: 0
  implicitHeight: 0
  icon: Cpp_JSON_ProjectEditor.selectedIcon
  title: Cpp_JSON_ProjectEditor.selectedText

  actionComponent: EditorNavActions {}

  function toggleOption(option) {
    const value = Cpp_JSON_ProjectEditor.datasetOptions & option
    Cpp_JSON_ProjectModel.changeDatasetOption(option, !value)
  }

  //
  // User interface elements
  //
  Widgets.ThemedPage {
    enabled: Cpp_JSON_ProjectEditor.selectedDatasetEnabled
    opacity: Cpp_JSON_ProjectEditor.selectedDatasetEnabled ? 1 : 0.5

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
      // Search band: above the secondary toolbar, aligned with the tree search
      //
      EditorSearchBand {
        tableDelegate: view.tableDelegate
      }

      //
      // Pro notice
      //
      Widgets.ProNotice {
        Layout.margins: -1
        Layout.bottomMargin: 0
        Layout.fillWidth: true
        closeButtonEnabled: false
        items: Cpp_JSON_ProjectModel.commercialFeatureSummary
        activationFlag: Cpp_JSON_ProjectModel.containsCommercialFeatures
      }

      //
      // Computed dataset explanation (spec 0100 R14), next to the greyed frame index
      //
      Rectangle {
        Layout.fillWidth: true
        Layout.margins: -1
        Layout.bottomMargin: 0
        border.width: 1
        implicitHeight: computedNote.implicitHeight + 16
        visible: Cpp_JSON_ProjectEditor.selectedDatasetComputed
        color: Cpp_ThemeManager.colors["notebox_background"]
        border.color: Cpp_ThemeManager.colors["notebox_border"]

        RowLayout {
          id: computedNote

          spacing: 12
          anchors.margins: 8
          anchors.fill: parent

          Image {
            sourceSize.width: 32
            Layout.alignment: Qt.AlignVCenter
            source: Cpp_Misc_IconRegistry.icon("editor", "transform", 32)
          }

          Label {
            Layout.fillWidth: true
            wrapMode: Label.WordWrap
            Layout.alignment: Qt.AlignVCenter
            color: Cpp_ThemeManager.colors["notebox_text"]
            text: qsTr("This is a computed dataset: its transform calculates the value, so it does "
                       + "not read a position in the frame. A dataset becomes computed when its "
                       + "transform does not use the incoming value.")
          }
        }
      }

      //
      // Dataset editor: the form, the dashboard widgets as tiles, then the behaviour editors
      //
      EditorFormPage {
        id: view

        formModel: Cpp_JSON_ProjectEditor.datasetModel
        parameterFraction: 0.5
        parameterMaximum: 420
        actions: [
          EditorButton {
            iconName: "duplicate"
            text: qsTr("Duplicate")
            objectName: "datasetView.duplicate"
            enabled: Cpp_JSON_ProjectEditor.currentDatasetIsEditable
            onClicked: Cpp_JSON_ProjectModel.duplicateCurrentDataset()
            ToolTip.text: qsTr("Make a copy of this dataset with the same settings.")
          },
          EditorButton {
            iconName: "delete"
            danger: true
            text: qsTr("Delete")
            objectName: "datasetView.delete"
            ToolTip.text: qsTr("Remove this dataset from the group.")
            onClicked: Cpp_JSON_ProjectModel.deleteCurrentDataset()
            enabled: Cpp_JSON_ProjectEditor.currentDatasetIsEditable
          }
        ]
        leading: [
          EditorSectionLabel {
            text: qsTr("Show on the Dashboard As")
          },
          GridLayout {
            rowSpacing: 8
            columnSpacing: 8
            Layout.fillWidth: true
            columns: Math.max(2, Math.min(4, Math.floor(view.width / 170)))

            Widgets.OptionTile {
              text: qsTr("Plot")
              objectName: "datasetView.plot"
              ToolTip.text: qsTr("Show or hide a plot of this value over time.")
              onClicked: root.toggleOption(SerialStudio.DatasetPlot)
              icon.source: Cpp_Misc_IconRegistry.icon("editor", "plot", 24)
              checked: Cpp_JSON_ProjectEditor.datasetOptions & SerialStudio.DatasetPlot
            }

            Widgets.OptionTile {
              text: qsTr("FFT Plot")
              objectName: "datasetView.fft"
              ToolTip.text: qsTr("Show or hide a plot of the signal's frequencies.")
              onClicked: root.toggleOption(SerialStudio.DatasetFFT)
              icon.source: Cpp_Misc_IconRegistry.icon("editor", "fft", 24)
              checked: Cpp_JSON_ProjectEditor.datasetOptions & SerialStudio.DatasetFFT
            }

            Widgets.OptionTile {
              text: qsTr("Waterfall")
              objectName: "datasetView.waterfall"
              ToolTip.text: qsTr("Show or hide a scrolling picture of the frequencies over time. Uses the FFT settings.")
              onClicked: root.toggleOption(SerialStudio.DatasetWaterfall)
              icon.source: Cpp_Misc_IconRegistry.icon("editor", "waterfall", 24)
              checked: Cpp_JSON_ProjectEditor.datasetOptions & SerialStudio.DatasetWaterfall
            }

            Widgets.OptionTile {
              text: qsTr("Bar")
              objectName: "datasetView.bar"
              ToolTip.text: qsTr("Show or hide a bar for this value.")
              onClicked: root.toggleOption(SerialStudio.DatasetBar)
              enabled: Cpp_JSON_ProjectEditor.currentDatasetIsEditable
              icon.source: Cpp_Misc_IconRegistry.icon("editor", "bar", 24)
              checked: Cpp_JSON_ProjectEditor.datasetOptions & SerialStudio.DatasetBar
            }

            Widgets.OptionTile {
              text: qsTr("Gauge")
              objectName: "datasetView.gauge"
              ToolTip.text: qsTr("Show or hide a round gauge for this value.")
              onClicked: root.toggleOption(SerialStudio.DatasetGauge)
              enabled: Cpp_JSON_ProjectEditor.currentDatasetIsEditable
              icon.source: Cpp_Misc_IconRegistry.icon("widgets", "gauge", 24)
              checked: Cpp_JSON_ProjectEditor.datasetOptions & SerialStudio.DatasetGauge
            }

            Widgets.OptionTile {
              text: qsTr("Compass")
              objectName: "datasetView.compass"
              ToolTip.text: qsTr("Show or hide a compass for a direction value.")
              onClicked: root.toggleOption(SerialStudio.DatasetCompass)
              enabled: Cpp_JSON_ProjectEditor.currentDatasetIsEditable
              icon.source: Cpp_Misc_IconRegistry.icon("editor", "compass", 24)
              checked: Cpp_JSON_ProjectEditor.datasetOptions & SerialStudio.DatasetCompass
            }

            Widgets.OptionTile {
              text: qsTr("Meter")
              objectName: "datasetView.meter"
              ToolTip.text: qsTr("Show or hide a half-circle meter for this value.")
              onClicked: root.toggleOption(SerialStudio.DatasetMeter)
              enabled: Cpp_JSON_ProjectEditor.currentDatasetIsEditable
              icon.source: Cpp_Misc_IconRegistry.icon("editor", "meter", 24)
              checked: Cpp_JSON_ProjectEditor.datasetOptions & SerialStudio.DatasetMeter
            }
          }
        ]

        //
        // Behaviour: alarm thresholds, labels and value transforms
        //
        EditorSectionLabel {
          text: qsTr("Behavior")
        }

        Widgets.ActionGroup {
          Widgets.ActionRow {
            nativeIconColors: true
            text: qsTr("Alarm Bands")
            objectName: "datasetView.alarmBands"
            onClicked: Cpp_JSON_ProjectEditor.openAlarmBandsEditorForSelection()
            enabled: Cpp_JSON_ProjectEditor.alarmBandsApplicable
            icon.source: Cpp_Misc_IconRegistry.icon("editor", "alarm-bands", 24)
            detail: qsTr("Color ranges of the value, such as normal, warning and critical, and choose which ones raise alarms. Available for Bar, Gauge, Meter, LED, and Bar Panel datasets.")
          }

          Widgets.ActionRow {
            nativeIconColors: true
            text: qsTr("Frequency Markers")
            objectName: "datasetView.frequencyMarkers"
            onClicked: Cpp_JSON_ProjectEditor.openFrequencyMarkersEditorForSelection()
            enabled: Cpp_JSON_ProjectEditor.frequencyMarkersApplicable
            icon.source: Cpp_Misc_IconRegistry.icon("editor", "frequency-markers", 24)
            detail: qsTr("Mark named frequencies or ranges on the FFT plot and waterfall, with optional warning and alarm levels.")
          }

          Widgets.ActionRow {
            text: qsTr("Labels")
            nativeIconColors: true
            objectName: "datasetView.labels"
            onClicked: Cpp_JSON_ProjectEditor.openValueLabelsEditorForSelection()
            icon.source: Cpp_Misc_IconRegistry.icon("editor", "dataset-values", 24)
            detail: qsTr("Show words instead of numbers, such as Running for 1. Plots and alarms keep the number.")
          }

          Widgets.ActionRow {
            nativeIconColors: true
            text: qsTr("Transform")
            objectName: "datasetView.transform"
            onClicked: Cpp_JSON_ProjectEditor.openTransformEditor()
            icon.source: Cpp_Misc_IconRegistry.icon("editor", "transform", 24)
            detail: qsTr("Calibrate, filter, or convert the value with a short formula or script.")
          }

          Widgets.ActionRow {
            text: qsTr("Filter")
            nativeIconColors: true
            objectName: "datasetView.filter"
            onClicked: Cpp_JSON_ProjectEditor.openFilterEditorForSelection()
            last: true
            enabled: Cpp_CommercialBuild
            icon.source: Cpp_Misc_IconRegistry.icon("editor", "filter", 24)
            detail: qsTr("Smooth the value or remove noise with a built-in filter, such as a low-pass, a median or a Kalman filter. Runs after the transform.")
          }
        }
      }
    }
  }
}
