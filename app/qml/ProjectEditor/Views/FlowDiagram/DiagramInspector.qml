/*
 * Serial Studio
 * https://serial-studio.com/
 *
 * Copyright (C) 2020-2026 Alex Spataru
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

import ".." as Views

//
// Inspector of the flow diagram (spec 0134): the selected block's form, beside the diagram.
// It is the editor's own form model, so an edit commits as it does on the item's page.
//
Rectangle {
  id: inspector

  implicitWidth: 320
  color: Cpp_ThemeManager.colors["groupbox_background"]
  border.width: 1
  border.color: Cpp_ThemeManager.colors["groupbox_border"]

  //
  // Form model that matches the view the selection asked for; null when that view has no
  // form (a code editor, a table) or nothing is selected.
  //
  readonly property var formModel: {
    switch (Cpp_JSON_ProjectEditor.inspectedView) {
    case ProjectEditor.GroupView:        return Cpp_JSON_ProjectEditor.groupModel
    case ProjectEditor.DatasetView:      return Cpp_JSON_ProjectEditor.datasetModel
    case ProjectEditor.ActionView:       return Cpp_JSON_ProjectEditor.actionModel
    case ProjectEditor.SourceView:       return Cpp_JSON_ProjectEditor.sourceModel
    case ProjectEditor.OutputWidgetView: return Cpp_JSON_ProjectEditor.outputWidgetModel
    }

    return null
  }

  readonly property bool hasSelection:
    Cpp_JSON_ProjectEditor.inspectedView !== ProjectEditor.ProjectView

  Text {
    id: caption

    height: 28
    leftPadding: 10
    rightPadding: 10
    font: Cpp_Misc_CommonFonts.boldUiFont
    elide: Text.ElideRight
    verticalAlignment: Text.AlignVCenter
    color: Cpp_ThemeManager.colors["text"]
    text: inspector.hasSelection ? Cpp_JSON_ProjectEditor.selectedText : qsTr("Inspector")
    anchors { top: parent.top; left: parent.left; right: parent.right }
  }

  Rectangle {
    id: rule

    height: 1
    color: Cpp_ThemeManager.colors["groupbox_border"]
    anchors { top: caption.bottom; left: parent.left; right: parent.right }
  }

  Loader {
    active: inspector.formModel !== null
    anchors { top: rule.bottom; left: parent.left; right: parent.right; bottom: parent.bottom }
    anchors.margins: 1

    sourceComponent: ScrollView {
      id: view

      clip: true
      contentWidth: width
      contentHeight: form.implicitHeight

      Views.TableDelegate {
        id: form

        width: view.width
        headerVisible: false
        modelPointer: inspector.formModel
      }
    }
  }

  Text {
    opacity: 0.7
    padding: 14
    font: Cpp_Misc_CommonFonts.customUiFont(0.9, false)
    wrapMode: Text.WordWrap
    visible: inspector.formModel === null
    horizontalAlignment: Text.AlignHCenter
    color: Cpp_ThemeManager.colors["text"]
    anchors { top: rule.bottom; left: parent.left; right: parent.right }
    text: inspector.hasSelection
          ? qsTr("This block opens in its own page. Double-click it on the diagram.")
          : qsTr("Click a block to edit its settings here. "
                 + "Drag a block from the palette onto the diagram to add it.")
  }
}
