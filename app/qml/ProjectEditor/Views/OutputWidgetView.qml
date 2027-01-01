/*
 * Serial Studio - https://serial-studio.com/
 *
 * Copyright (C) 2020-2026 Alex Spataru <https://aspatru.com>
 *
 * SPDX-License-Identifier: LicenseRef-SerialStudio-Commercial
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

  //
  // The transmit editor lives in its own window: the Loader goes inactive on close, so neither
  // the window nor its code editor survives to repaint behind a view nobody is looking at.
  //
  Loader {
    id: transmitCodeDialog

    active: false
    asynchronous: false
    source: "qrc:/serial-studio.com/gui/qml/ProjectEditor/Dialogs/TransmitCodeDialog.qml"

    onLoaded: transmitCodeDialog.item.dismissed.connect(() => transmitCodeDialog.active = false)

    function showDialog() {
      transmitCodeDialog.active = true
      if (transmitCodeDialog.item)
        transmitCodeDialog.item.showDialog()
    }
  }

  Connections {
    target: actionIconPicker

    function onIconSelected(icon) {
      if (Cpp_JSON_ProjectEditor.currentView === ProjectEditor.OutputWidgetView
          && Cpp_JSON_ProjectEditor.outputWidgetType === SerialStudio.OutputButton) {
        Cpp_JSON_ProjectModel.setOutputWidgetIcon(icon)
      }
    }
  }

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
      // Pro notice
      //
      Widgets.ProNotice {
        Layout.margins: -1
        Layout.bottomMargin: 0
        Layout.fillWidth: true
        closeButtonEnabled: false
        titleText: qsTr("Output widgets require a Pro license.")
        activationFlag: Cpp_JSON_ProjectModel.containsCommercialFeatures
        subtitleText: qsTr("You can configure output widgets, but they only appear on the dashboard with a Pro license.")
      }

      //
      // Control editor: headline with its own commands, its form, then the kind of control
      //
      EditorFormPage {
        id: view

        parameterMaximum: 200
        formModel: Cpp_JSON_ProjectEditor.outputWidgetModel
        actions: [
          EditorButton {
            iconName: "edit-code"
            text: qsTr("Edit Code")
            objectName: "outputWidgetView.editCode"
            onClicked: transmitCodeDialog.showDialog()
            ToolTip.text: qsTr("Edit the JavaScript that turns this control into bytes")
          },
          EditorButton {
            iconName: "duplicate"
            text: qsTr("Duplicate")
            objectName: "outputWidgetView.duplicate"
            onClicked: Cpp_JSON_ProjectModel.duplicateCurrentOutputWidget()
            ToolTip.text: qsTr("Duplicate this output widget")
          },
          EditorButton {
            iconName: "delete"
            danger: true
            text: qsTr("Delete")
            objectName: "outputWidgetView.delete"
            onClicked: Cpp_JSON_ProjectModel.deleteCurrentOutputWidget()
            ToolTip.text: qsTr("Delete this output widget")
          }
        ]
        leading: [
          EditorSectionLabel {
            text: qsTr("Control Type")
          },
          GridLayout {
            rowSpacing: 8
            columnSpacing: 8
            Layout.fillWidth: true
            columns: Math.max(2, Math.min(4, Math.floor(view.width / 170)))

            Widgets.OptionTile {
              showState: false
              text: qsTr("Button")
              objectName: "outputWidgetView.typeButton"
              ToolTip.text: qsTr("Send a command on click")
              icon.source: Cpp_Misc_IconRegistry.icon("editor", "output-button", 24)
              checked: Cpp_JSON_ProjectEditor.outputWidgetType === SerialStudio.OutputButton
              onClicked: Cpp_JSON_ProjectModel.setOutputWidgetType(SerialStudio.OutputButton)
            }

              Widgets.OptionTile {
                showState: false
                text: qsTr("Slider")
                objectName: "outputWidgetView.typeSlider"
                ToolTip.text: qsTr("Send scaled numeric values")
                icon.source: Cpp_Misc_IconRegistry.icon("editor", "output-slider", 24)
                checked: Cpp_JSON_ProjectEditor.outputWidgetType === SerialStudio.OutputSlider
                onClicked: Cpp_JSON_ProjectModel.setOutputWidgetType(SerialStudio.OutputSlider)
              }

              Widgets.OptionTile {
                showState: false
                text: qsTr("Toggle")
                objectName: "outputWidgetView.typeToggle"
                ToolTip.text: qsTr("Send on/off commands")
                icon.source: Cpp_Misc_IconRegistry.icon("editor", "output-toggle", 24)
                checked: Cpp_JSON_ProjectEditor.outputWidgetType === SerialStudio.OutputToggle
                onClicked: Cpp_JSON_ProjectModel.setOutputWidgetType(SerialStudio.OutputToggle)
              }

              Widgets.OptionTile {
                showState: false
                text: qsTr("Text Field")
                objectName: "outputWidgetView.typeTextField"
                ToolTip.text: qsTr("Type and send arbitrary commands")
                icon.source: Cpp_Misc_IconRegistry.icon("editor", "output-textfield", 24)
                checked: Cpp_JSON_ProjectEditor.outputWidgetType === SerialStudio.OutputTextField
                onClicked: Cpp_JSON_ProjectModel.setOutputWidgetType(SerialStudio.OutputTextField)
              }

              Widgets.OptionTile {
                showState: false
                text: qsTr("Knob")
                objectName: "outputWidgetView.typeKnob"
                ToolTip.text: qsTr("Rotary input for setpoints")
                icon.source: Cpp_Misc_IconRegistry.icon("editor", "output-knob", 24)
                checked: Cpp_JSON_ProjectEditor.outputWidgetType === SerialStudio.OutputKnob
                onClicked: Cpp_JSON_ProjectModel.setOutputWidgetType(SerialStudio.OutputKnob)
            }
          }
        ]
      }
    }
  }
}
