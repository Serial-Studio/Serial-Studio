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
  icon: Cpp_Misc_IconRegistry.icon("editor", "dataset", 16)
  title: qsTr("%1 items selected").arg(Cpp_JSON_ProjectEditor.multiSelectionCount)

  actionComponent: EditorNavActions {}

  readonly property bool datasets:
    Cpp_JSON_ProjectEditor.multiSelectionKind === ProjectEditor.KindDataset

  function toggleOption(option) {
    const value = Cpp_JSON_ProjectEditor.datasetOptions & option
    Cpp_JSON_ProjectEditor.changeDatasetOptionForSelection(option, !value)
  }

  //
  // Picks the aggregate form model for the current multi-selection kind.
  //
  function batchModel() {
    switch (Cpp_JSON_ProjectEditor.multiSelectionKind) {
    case ProjectEditor.KindDataset:
      return Cpp_JSON_ProjectEditor.datasetModel
    case ProjectEditor.KindGroup:
      return Cpp_JSON_ProjectEditor.groupModel
    case ProjectEditor.KindAction:
      return Cpp_JSON_ProjectEditor.actionModel
    case ProjectEditor.KindSource:
      return Cpp_JSON_ProjectEditor.sourceModel
    case ProjectEditor.KindOutputWidget:
      return Cpp_JSON_ProjectEditor.outputWidgetModel
    }

    return null
  }

  //
  // User interface elements
  //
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
      // Search band: above the secondary toolbar, aligned with the tree search
      //
      EditorSearchBand {
        tableDelegate: view.tableDelegate
      }

      //
      // Aggregate editor: shared fields fan out to the selection, per-item fields are locked.
      // The widget tiles and alarm bands apply to datasets only.
      //
      EditorFormPage {
        id: view

        parameterFraction: 0.5
        parameterMaximum: 420
        formModel: root.batchModel()
        actions: [
          EditorButton {
            iconName: "duplicate"
            text: qsTr("Duplicate")
            visible: root.datasets
            objectName: "multiSelectionView.duplicate"
            ToolTip.text: qsTr("Duplicate every selected dataset")
            onClicked: Cpp_JSON_ProjectModel.duplicateSelectedItems(
                         Cpp_JSON_ProjectEditor.selectedTreeItems())
          },
          EditorButton {
            iconName: "delete"
            danger: true
            text: qsTr("Delete")
            visible: root.datasets
            objectName: "multiSelectionView.delete"
            ToolTip.text: qsTr("Delete every selected dataset")
            onClicked: Cpp_JSON_ProjectModel.confirmDeleteSelectedItems(
                         Cpp_JSON_ProjectEditor.selectedTreeItems())
          }
        ]
        banner: [
          Label {
            Layout.fillWidth: true
            wrapMode: Label.WordWrap
            color: Cpp_ThemeManager.colors["placeholder_text"]
            text: qsTr("Editing %1 items. Shared fields apply to all; per-item fields are locked.")
                    .arg(Cpp_JSON_ProjectEditor.multiSelectionCount)
          }
        ]
        leading: [
          EditorSectionLabel {
            visible: root.datasets
            text: qsTr("Show on the Dashboard As")
          },
          GridLayout {
            rowSpacing: 8
            columnSpacing: 8
            visible: root.datasets
            Layout.fillWidth: true
            columns: Math.max(2, Math.min(4, Math.floor(view.width / 170)))

            Widgets.OptionTile {
              text: qsTr("Plot")
              objectName: "multiSelectionView.plot"
              icon.source: Cpp_Misc_IconRegistry.icon("editor", "plot", 24)
              ToolTip.text: qsTr("Toggle 2D plot for every selected dataset")
              checked: Cpp_JSON_ProjectEditor.datasetOptions & SerialStudio.DatasetPlot
              onClicked: root.toggleOption(SerialStudio.DatasetPlot)
            }

            Widgets.OptionTile {
              text: qsTr("FFT Plot")
              objectName: "multiSelectionView.fft"
              icon.source: Cpp_Misc_IconRegistry.icon("editor", "fft", 24)
              ToolTip.text: qsTr("Toggle FFT plot for every selected dataset")
              checked: Cpp_JSON_ProjectEditor.datasetOptions & SerialStudio.DatasetFFT
              onClicked: root.toggleOption(SerialStudio.DatasetFFT)
            }

            Widgets.OptionTile {
              text: qsTr("Waterfall")
              objectName: "multiSelectionView.waterfall"
              ToolTip.text: qsTr("Toggle waterfall for every selected dataset")
              icon.source: Cpp_Misc_IconRegistry.icon("editor", "waterfall", 24)
              checked: Cpp_JSON_ProjectEditor.datasetOptions & SerialStudio.DatasetWaterfall
              onClicked: root.toggleOption(SerialStudio.DatasetWaterfall)
            }

            Widgets.OptionTile {
              text: qsTr("Bar")
              objectName: "multiSelectionView.bar"
              icon.source: Cpp_Misc_IconRegistry.icon("editor", "bar", 24)
              ToolTip.text: qsTr("Set bar/level for every selected dataset")
              checked: Cpp_JSON_ProjectEditor.datasetOptions & SerialStudio.DatasetBar
              onClicked: root.toggleOption(SerialStudio.DatasetBar)
            }

            Widgets.OptionTile {
              text: qsTr("Gauge")
              objectName: "multiSelectionView.gauge"
              ToolTip.text: qsTr("Set gauge for every selected dataset")
              icon.source: Cpp_Misc_IconRegistry.icon("widgets", "gauge", 24)
              checked: Cpp_JSON_ProjectEditor.datasetOptions & SerialStudio.DatasetGauge
              onClicked: root.toggleOption(SerialStudio.DatasetGauge)
            }

            Widgets.OptionTile {
              text: qsTr("Compass")
              objectName: "multiSelectionView.compass"
              ToolTip.text: qsTr("Set compass for every selected dataset")
              icon.source: Cpp_Misc_IconRegistry.icon("editor", "compass", 24)
              checked: Cpp_JSON_ProjectEditor.datasetOptions & SerialStudio.DatasetCompass
              onClicked: root.toggleOption(SerialStudio.DatasetCompass)
            }

            Widgets.OptionTile {
              text: qsTr("Meter")
              objectName: "multiSelectionView.meter"
              ToolTip.text: qsTr("Set meter for every selected dataset")
              icon.source: Cpp_Misc_IconRegistry.icon("editor", "meter", 24)
              checked: Cpp_JSON_ProjectEditor.datasetOptions & SerialStudio.DatasetMeter
              onClicked: root.toggleOption(SerialStudio.DatasetMeter)
            }
          }
        ]

        EditorSectionLabel {
          visible: root.datasets
          text: qsTr("Behavior")
        }

        Widgets.ActionGroup {
          visible: root.datasets

          Widgets.ActionRow {
            last: true
            nativeIconColors: true
            text: qsTr("Alarm Bands")
            objectName: "multiSelectionView.alarmBands"
            enabled: Cpp_JSON_ProjectEditor.alarmBandsApplicable
            onClicked: Cpp_JSON_ProjectEditor.openAlarmBandsEditorForSelection()
            icon.source: Cpp_Misc_IconRegistry.icon("editor", "alarm-bands", 24)
            detail: qsTr("Define colored value ranges and apply them to the selected Bar, Gauge, "
                         + "Meter, LED, and Bar Panel datasets.")
          }
        }
      }
    }
  }
}
