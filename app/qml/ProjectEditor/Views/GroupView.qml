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
  implicitWidth: 0
  implicitHeight: 0
  icon: Cpp_JSON_ProjectEditor.selectedIcon
  title: Cpp_JSON_ProjectEditor.selectedText

  actionComponent: EditorNavActions {}

  //
  // User interface elements
  //
  Widgets.ThemedPage {
    enabled: Cpp_JSON_ProjectEditor.selectedGroupEnabled
    opacity: Cpp_JSON_ProjectEditor.selectedGroupEnabled ? 1 : 0.5

    anchors {
      fill: parent
      leftMargin: -9
      topMargin: -16
      rightMargin: -9
      bottomMargin: -10
    }

    Loader {
      id: painterCodeDialog

      active: false
      asynchronous: false
      source: "qrc:/serial-studio.com/gui/qml/ProjectEditor/Dialogs/PainterCodeDialog.qml"

      onLoaded: painterCodeDialog.item.closing.connect(() => painterCodeDialog.active = false)

      function showDialog() {
        painterCodeDialog.active = true
        if (painterCodeDialog.item)
          painterCodeDialog.item.showDialog()
      }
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
      // Group widget requirement (spec 0100 R15): warned, with the rule, while unmet
      //
      Rectangle {
        Layout.fillWidth: true
        Layout.margins: -1
        Layout.bottomMargin: 0
        border.width: 1
        implicitHeight: requirementNote.implicitHeight + 16
        visible: Cpp_JSON_ProjectEditor.selectedGroupRequirementText.length > 0
                 && !Cpp_JSON_ProjectEditor.selectedGroupRequirementMet
        color: Cpp_ThemeManager.colors["notebox_background"]
        border.color: Cpp_ThemeManager.colors["alarm"]

        RowLayout {
          id: requirementNote

          spacing: 12
          anchors.margins: 8
          anchors.fill: parent

          Image {
            sourceSize.width: 32
            Layout.alignment: Qt.AlignVCenter
            source: Cpp_Misc_IconRegistry.icon("editor", "dashboard-widgets", 32)
          }

          Label {
            Layout.fillWidth: true
            wrapMode: Label.WordWrap
            Layout.alignment: Qt.AlignVCenter
            font: Cpp_Misc_CommonFonts.customUiFont(1, true)
            color: Cpp_ThemeManager.colors["alarm"]
            text: qsTr("This widget shows nothing yet. %1").arg(
                    Cpp_JSON_ProjectEditor.selectedGroupRequirementText)
          }
        }
      }

      //
      // Group editor: the form, then what can be added to the group
      //
      EditorFormPage {
        id: view

        formModel: Cpp_JSON_ProjectEditor.groupModel
        actions: [
          EditorButton {
            iconName: "edit-code"
            text: qsTr("Edit Code")
            objectName: "groupView.editCode"
            onClicked: painterCodeDialog.showDialog()
            visible: Cpp_JSON_ProjectEditor.currentGroupIsPainter
            ToolTip.text: qsTr("Edit the JavaScript that draws this canvas widget")
          },
          EditorButton {
            iconName: "duplicate"
            text: qsTr("Duplicate")
            objectName: "groupView.duplicate"
            onClicked: Cpp_JSON_ProjectModel.duplicateCurrentGroup()
            ToolTip.text: qsTr("Duplicate the current group and its contents")
          },
          EditorButton {
            iconName: "delete"
            danger: true
            text: qsTr("Delete")
            objectName: "groupView.delete"
            onClicked: Cpp_JSON_ProjectModel.deleteCurrentGroup()
            ToolTip.text: qsTr("Delete the current group and all contained datasets")
          }
        ]

        //
        // Datasets that can be added (every group but an output panel)
        //
        EditorSectionLabel {
          text: qsTr("Add a Dataset")
          visible: !Cpp_JSON_ProjectEditor.currentGroupIsOutputPanel
        }

        GridLayout {
          rowSpacing: 8
          columnSpacing: 8
          Layout.fillWidth: true
          visible: !Cpp_JSON_ProjectEditor.currentGroupIsOutputPanel
          columns: Math.max(2, Math.min(4, Math.floor(view.width / 170)))

          Widgets.OptionTile {
            showState: false
            text: qsTr("Dataset")
            objectName: "groupView.addDataset"
            ToolTip.text: qsTr("Add a generic dataset to the current group")
            onClicked: Cpp_JSON_ProjectModel.addDataset(SerialStudio.DatasetGeneric)
            enabled: Cpp_JSON_ProjectEditor.currentGroupIsEditable
            icon.source: Cpp_Misc_IconRegistry.icon("editor", "add-dataset", 24)
          }

          Widgets.OptionTile {
            showState: false
            text: qsTr("Plot")
            objectName: "groupView.addPlot"
            ToolTip.text: qsTr("Add a 2D plot to visualize numeric data")
            onClicked: Cpp_JSON_ProjectModel.addDataset(SerialStudio.DatasetPlot)
            enabled: Cpp_JSON_ProjectEditor.currentGroupIsEditable
            icon.source: Cpp_Misc_IconRegistry.icon("editor", "add-plot", 24)
          }

          Widgets.OptionTile {
            showState: false
            text: qsTr("FFT Plot")
            objectName: "groupView.addFft"
            ToolTip.text: qsTr("Add an FFT plot for frequency domain visualization")
            onClicked: Cpp_JSON_ProjectModel.addDataset(SerialStudio.DatasetFFT)
            enabled: Cpp_JSON_ProjectEditor.currentGroupIsEditable
            icon.source: Cpp_Misc_IconRegistry.icon("editor", "add-fft", 24)
          }

          Widgets.OptionTile {
            showState: false
            text: qsTr("Waterfall")
            objectName: "groupView.addWaterfall"
            ToolTip.text: qsTr("Add a waterfall (spectrogram) plot \u2014 uses the FFT settings")
            onClicked: Cpp_JSON_ProjectModel.addDataset(SerialStudio.DatasetWaterfall)
            enabled: Cpp_JSON_ProjectEditor.currentGroupIsEditable
            icon.source: Cpp_Misc_IconRegistry.icon("editor", "add-waterfall", 24)
          }

          Widgets.OptionTile {
            showState: false
            text: qsTr("Bar")
            objectName: "groupView.addBar"
            ToolTip.text: qsTr("Add a bar for scaled values")
            onClicked: Cpp_JSON_ProjectModel.addDataset(SerialStudio.DatasetBar)
            enabled: Cpp_JSON_ProjectEditor.currentGroupIsEditable
            icon.source: Cpp_Misc_IconRegistry.icon("editor", "add-bar", 24)
          }

          Widgets.OptionTile {
            showState: false
            text: qsTr("Gauge")
            objectName: "groupView.addGauge"
            ToolTip.text: qsTr("Add a gauge widget for analog-style visualization")
            onClicked: Cpp_JSON_ProjectModel.addDataset(SerialStudio.DatasetGauge)
            enabled: Cpp_JSON_ProjectEditor.currentGroupIsEditable
            icon.source: Cpp_Misc_IconRegistry.icon("editor", "add-gauge", 24)
          }

          Widgets.OptionTile {
            showState: false
            text: qsTr("Compass")
            objectName: "groupView.addCompass"
            ToolTip.text: qsTr("Add a compass to display directional or angular data")
            onClicked: Cpp_JSON_ProjectModel.addDataset(SerialStudio.DatasetCompass)
            enabled: Cpp_JSON_ProjectEditor.currentGroupIsEditable
            icon.source: Cpp_Misc_IconRegistry.icon("editor", "add-compass", 24)
          }

          Widgets.OptionTile {
            showState: false
            text: qsTr("Meter")
            objectName: "groupView.addMeter"
            ToolTip.text: qsTr("Add an analog meter (half-arc) widget")
            onClicked: Cpp_JSON_ProjectModel.addDataset(SerialStudio.DatasetMeter)
            enabled: Cpp_JSON_ProjectEditor.currentGroupIsEditable
            icon.source: Cpp_Misc_IconRegistry.icon("editor", "add-meter", 24)
          }
        }

        //
        // Controls that can be added (output panels only)
        //
        EditorSectionLabel {
          text: qsTr("Add a Control")
          visible: Cpp_JSON_ProjectEditor.currentGroupIsOutputPanel
        }

        GridLayout {
          rowSpacing: 8
          columnSpacing: 8
          Layout.fillWidth: true
          visible: Cpp_JSON_ProjectEditor.currentGroupIsOutputPanel
          columns: Math.max(2, Math.min(4, Math.floor(view.width / 170)))

          Widgets.OptionTile {
            showState: false
            text: qsTr("Button")
            objectName: "groupView.addButton"
            ToolTip.text: qsTr("Add a button that sends a command on click")
            onClicked: Cpp_JSON_ProjectModel.addOutputControl(SerialStudio.OutputButton)
            icon.source: Cpp_Misc_IconRegistry.icon("editor", "add-output-button", 24)
          }

          Widgets.OptionTile {
            showState: false
            text: qsTr("Slider")
            objectName: "groupView.addSlider"
            ToolTip.text: qsTr("Add a slider for sending scaled numeric values")
            onClicked: Cpp_JSON_ProjectModel.addOutputControl(SerialStudio.OutputSlider)
            icon.source: Cpp_Misc_IconRegistry.icon("editor", "add-output-slider", 24)
          }

          Widgets.OptionTile {
            showState: false
            text: qsTr("Toggle")
            objectName: "groupView.addToggle"
            ToolTip.text: qsTr("Add a toggle switch for on/off commands")
            onClicked: Cpp_JSON_ProjectModel.addOutputControl(SerialStudio.OutputToggle)
            icon.source: Cpp_Misc_IconRegistry.icon("editor", "add-output-toggle", 24)
          }

          Widgets.OptionTile {
            showState: false
            text: qsTr("Text Field")
            objectName: "groupView.addTextField"
            ToolTip.text: qsTr("Add a text field for typing and sending commands")
            onClicked: Cpp_JSON_ProjectModel.addOutputControl(SerialStudio.OutputTextField)
            icon.source: Cpp_Misc_IconRegistry.icon("editor", "add-output-textfield", 24)
          }

          Widgets.OptionTile {
            showState: false
            text: qsTr("Knob")
            objectName: "groupView.addKnob"
            ToolTip.text: qsTr("Add a rotary knob for setpoint control")
            onClicked: Cpp_JSON_ProjectModel.addOutputControl(SerialStudio.OutputKnob)
            icon.source: Cpp_Misc_IconRegistry.icon("editor", "add-output-knob", 24)
          }
        }
      }
    }
  }
}
