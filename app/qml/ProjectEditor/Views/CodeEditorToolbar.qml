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
import QtQuick.Layouts
import QtQuick.Controls
import SerialStudio

import "../../Widgets" as Widgets

Rectangle {
  id: root

  //
  // The code editor the buttons act on, plus the per-view strings
  //
  required property Item codeEditor
  required property string helpPage
  required property string resetTooltip
  required property string importTooltip
  required property string helpTooltip
  required property string validateTooltip

  Layout.fillWidth: true
  Layout.maximumHeight: Layout.minimumHeight
  color: Cpp_ThemeManager.colors["groupbox_background"]
  Layout.topMargin: -1
  Layout.minimumHeight: 48

  RowLayout {
    id: editorToolbar

    spacing: 4

    anchors {
      margins: 8
      left: parent.left
      right: parent.right
      verticalCenter: parent.verticalCenter
    }

    EditorButton {
      flat: true
      text: qsTr("Reset")
      ToolTip.text: root.resetTooltip
      onClicked: root.codeEditor.reload()
      iconName: "reload"
      iconCategory: "code"
    }

    EditorButton {
      flat: true
      text: qsTr("Open")
      ToolTip.text: root.importTooltip
      onClicked: root.codeEditor.importFile()
      iconName: "open"
      iconCategory: "code"
    }

    EditorButton {
      flat: true
      text: qsTr("Undo")
      onClicked: root.codeEditor.undo()
      iconName: "undo"
      iconCategory: "code"
      enabled: root.codeEditor.undoAvailable
      ToolTip.text: qsTr("Undo the last code edit")
    }

    EditorButton {
      flat: true
      text: qsTr("Redo")
      onClicked: root.codeEditor.redo()
      iconName: "redo"
      iconCategory: "code"
      enabled: root.codeEditor.redoAvailable
      ToolTip.text: qsTr("Redo the previously undone edit")
    }

    Rectangle {
      implicitWidth: 1
      Layout.fillHeight: true
      Layout.maximumHeight: 16
      Layout.alignment: Qt.AlignVCenter
      color: Cpp_ThemeManager.colors["groupbox_border"]
    }

    EditorButton {
      flat: true
      text: qsTr("Cut")
      onClicked: root.codeEditor.cut()
      iconName: "cut"
      iconCategory: "code"
      ToolTip.text: qsTr("Cut selected code to clipboard")
    }

    EditorButton {
      flat: true
      text: qsTr("Copy")
      onClicked: root.codeEditor.copy()
      iconName: "copy"
      iconCategory: "code"
      ToolTip.text: qsTr("Copy selected code to clipboard")
    }

    EditorButton {
      flat: true
      text: qsTr("Paste")
      onClicked: root.codeEditor.paste()
      iconName: "paste"
      iconCategory: "code"
      ToolTip.text: qsTr("Paste code from clipboard")
    }

    Rectangle {
      implicitWidth: 1
      Layout.fillHeight: true
      Layout.maximumHeight: 16
      Layout.alignment: Qt.AlignVCenter
      color: Cpp_ThemeManager.colors["groupbox_border"]
    }

    EditorButton {
      flat: true
      iconName: "help"
      text: qsTr("Help")
      iconCategory: "code"
      onClicked: app.showHelpCenter(root.helpPage)
      ToolTip.text: root.helpTooltip
    }

    Item {
      Layout.fillWidth: true
    }

    EditorButton {
      flat: true
      text: qsTr("Validate")
      ToolTip.text: root.validateTooltip
      onClicked: root.codeEditor.evaluate()
      iconName: "test"
      iconCategory: "code"
    }
  }
}
