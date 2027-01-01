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
    // Search band: above the secondary toolbar, aligned with the tree search
    //
    EditorSearchBand {
      id: searchBand

      tableDelegate: view.tableDelegate
      anchors {
        top: parent.top
        left: parent.left
        right: parent.right
      }
    }

    //
    // Action editor: headline with the action's own commands, then its form
    //
    EditorFormPage {
      id: view

      anchors.fill: parent
      anchors.topMargin: searchBand.height
      formModel: Cpp_JSON_ProjectEditor.actionModel
      actions: [
        EditorButton {
          text: qsTr("Change Icon…")
          objectName: "actionView.changeIcon"
          ToolTip.text: qsTr("Change the icon used for this action")
          icon.source: Cpp_Misc_IconEngine.resolveActionIconSource(Cpp_JSON_ProjectEditor.actionIcon)
          onClicked: {
            actionIconPicker.selectedIcon = Cpp_Misc_IconEngine.isInlineSvg(
              Cpp_JSON_ProjectEditor.actionIcon) ? "" : Cpp_JSON_ProjectEditor.actionIcon
            actionIconPicker.showNormal()
          }
        },
        EditorButton {
          iconName: "duplicate"
          text: qsTr("Duplicate")
          objectName: "actionView.duplicate"
          onClicked: Cpp_JSON_ProjectModel.duplicateCurrentAction()
          ToolTip.text: qsTr("Duplicate this action with all its settings")
        },
        EditorButton {
          iconName: "delete"
          danger: true
          text: qsTr("Delete")
          objectName: "actionView.delete"
          onClicked: Cpp_JSON_ProjectModel.deleteCurrentAction()
          ToolTip.text: qsTr("Delete this action from the project")
        }
      ]
    }
  }
}
