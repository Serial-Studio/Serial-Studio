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
    anchors {
      fill: parent
      leftMargin: -9
      topMargin: -16
      rightMargin: -9
      bottomMargin: -10
    }

    //
    // Lazy-loaded Connection Sequence editor, opened by the UART source form's button row
    //
    Loader {
      id: sequenceDialog

      property int sourceId: -1

      active: false
      asynchronous: false
      source: "qrc:/serial-studio.com/gui/qml/ProjectEditor/Dialogs/ConnectionSequenceEditor.qml"

      onLoaded: {
        sequenceDialog.item.closing.connect(() => sequenceDialog.active = false)
        sequenceDialog.item.applied.connect((json) => {
          Cpp_JSON_ProjectEditor.commitConnectionSequence(sequenceDialog.sourceId, json)
        })
      }

      function show(id, json) {
        sequenceDialog.sourceId = id
        sequenceDialog.active = true
        if (sequenceDialog.item)
          sequenceDialog.item.showDialog(json)
      }
    }

    Connections {
      target: Cpp_JSON_ProjectEditor
      function onOpenConnectionSequenceEditor(sourceId, json) {
        sequenceDialog.show(sourceId, json)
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
      // Device editor: headline with the device's own commands (commercial builds), then its form
      //
      EditorFormPage {
        id: view

        formModel: Cpp_JSON_ProjectEditor.sourceModel
        actions: [
          EditorButton {
            iconName: "duplicate"
            text: qsTr("Duplicate")
            visible: Cpp_CommercialBuild
            objectName: "sourceView.duplicate"
            ToolTip.text: qsTr("Create a copy of this device")
            onClicked: Cpp_JSON_ProjectModel.duplicateSource(
                         Cpp_JSON_ProjectEditor.selectedSourceId)
          },
          EditorButton {
            iconName: "delete"
            danger: true
            text: qsTr("Delete")
            visible: Cpp_CommercialBuild
            objectName: "sourceView.delete"
            enabled: Cpp_JSON_ProjectEditor.selectedSourceId > 0
            ToolTip.text: Cpp_JSON_ProjectEditor.selectedSourceId > 0
                          ? qsTr("Remove this device")
                          : qsTr("The primary device cannot be removed")
            onClicked: Cpp_JSON_ProjectModel.deleteSource(
                         Cpp_JSON_ProjectEditor.selectedSourceId)
          }
        ]
      }
    }
  }
}
