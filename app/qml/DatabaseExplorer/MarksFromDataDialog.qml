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

  objectName: "marksFromDataDialog"

  staysOnTop: true
  title: qsTr("Marks from Data")

  //
  // Direct CSD size hints (bypasses Page implicit-size propagation)
  //
  preferredWidth: layout.implicitWidth
  preferredHeight: layout.implicitHeight

  //
  // Dialog state: the session, its datasets and the outcome of the last request
  //
  property var datasets: []
  property int sessionId: -1
  property string status: ""
  property bool failed: false
  property bool waiting: false

  //
  // The value box decides the request: empty means "any change", a number means the dataset
  // entering that number, anything else the dataset entering that text
  //
  readonly property string wanted: _valueField.text.trim()
  readonly property int mode: wanted.length === 0 ? 0 : (numeric ? 1 : 2)
  readonly property bool numeric: wanted.length > 0 && isFinite(Number(wanted))

  //
  // Loads the session's datasets and shows the window
  //
  function openFor(id) {
    root.sessionId = id
    root.datasets = []
    root.status = ""
    root.failed = false
    root.waiting = false
    _valueField.text = ""
    Cpp_Sessions_Manager.requestSessionDatasets(id)
    root.show()
    root.raise()
  }

  //
  // Starts the scan for the picked dataset; the outcome arrives as marksGenerated
  //
  function generate() {
    const dataset = root.datasets[_datasetCombo.currentIndex]
    if (!dataset)
      return

    root.status = ""
    root.failed = false
    root.waiting = Cpp_Sessions_Manager.markValueChanges(
          root.sessionId, dataset.uniqueId, root.mode,
          root.numeric ? Number(root.wanted) : 0, root.wanted)

    if (!root.waiting) {
      root.failed = true
      root.status = qsTr("This session cannot be marked right now.")
    }
  }

  //
  // Dataset list and scan outcome from the Historian worker
  //
  Connections {
    target: Cpp_Sessions_Manager
    function onSessionDatasetsReady(sessionId, datasets) {
      if (sessionId === root.sessionId)
        root.datasets = datasets
    }

    function onMarksGenerated(sessionId, count, error) {
      if (sessionId !== root.sessionId || !root.visible)
        return

      root.waiting = false
      root.failed = error.length > 0
      root.status = root.failed ? error : qsTr("%1 marks added.").arg(count)
    }
  }

  //
  // Body
  //
  dialogContent: ColumnLayout {
    id: layout

    spacing: 12
    implicitWidth: 420

    Label {
      opacity: 0.7
      Layout.fillWidth: true
      wrapMode: Text.WordWrap
      font: Cpp_Misc_CommonFonts.uiFont
      color: Cpp_ThemeManager.colors["text"]
      text: qsTr("Adds one mark at each time the dataset changes to the value below. "
               + "Leave the value empty to mark every change.")
    }

    GridLayout {
      columns: 2
      rowSpacing: 8
      columnSpacing: 12
      Layout.fillWidth: true

      Label {
        text: qsTr("Dataset")
        color: Cpp_ThemeManager.colors["text"]
      } Widgets.Combo {
        id: _datasetCombo

        Layout.fillWidth: true
        objectName: "marksFromData.dataset"
        enabled: root.datasets.length > 0 && !root.waiting
        model: root.datasets.map(d => d.group ? d.group + " / " + d.title : d.title)
      }

      Label {
        text: qsTr("Value")
        color: Cpp_ThemeManager.colors["text"]
      } Widgets.LineField {
        id: _valueField

        maximumLength: 128
        Layout.fillWidth: true
        enabled: !root.waiting
        onAccepted: root.generate()
        font: Cpp_Misc_CommonFonts.uiFont
        objectName: "marksFromData.value"
        placeholderText: qsTr("Any change")
      }
    }

    Label {
      Layout.fillWidth: true
      wrapMode: Text.WordWrap
      visible: root.status.length > 0
      font: Cpp_Misc_CommonFonts.uiFont
      text: root.status
      color: root.failed ? Cpp_ThemeManager.colors["alarm"] : Cpp_ThemeManager.colors["text"]
    }

    RowLayout {
      spacing: 8
      Layout.fillWidth: true

      BusyIndicator {
        implicitWidth: 24
        implicitHeight: 24
        running: root.waiting
        visible: root.waiting
      }

      Item {
        Layout.fillWidth: true
      }

      Widgets.PushButton {
        text: qsTr("Close")
        onClicked: root.close()
        objectName: "marksFromData.close"
      }

      Widgets.PushButton {
        highlighted: true
        text: qsTr("Add Marks")
        onClicked: root.generate()
        objectName: "marksFromData.add"
        enabled: root.datasets.length > 0 && !root.waiting
      }
    }
  }
}
