/*
 * Serial Studio - https://serial-studio.com/
 *
 * Copyright (C) 2020-2026 Alex Spataru <https://aspatru.com>
 *
 * SPDX-License-Identifier: LicenseRef-SerialStudio-Commercial
 */

import QtQuick
import QtQuick.Window
import QtQuick.Layouts
import QtQuick.Controls

import SerialStudio

import "."
import "../Views" as Views
import "../../Widgets" as Widgets

Widgets.SmartDialog {
  id: root

  closeOnEscape: false

  objectName: "painterCodeDialog"

  //
  // Preferred sizes are content sizes: SmartDialog adds the title bar and the frame inset
  //
  width: 1024
  height: 720
  fixedSize: false
  contentPadding: 0
  preferredWidth: 720
  preferredHeight: 480
  modality: Qt.ApplicationModal
  title: qsTr("Canvas Widget Code Editor")

  function showDialog() {
    show()
    raise()
    requestActivate()
  }

  //
  // Commit pending edits on every close path before the editor is destroyed.
  //
  onClosing: {
    if (editor)
      editor.commit()
  }
  Component.onDestruction: {
    if (editor)
      editor.commit()
  }

  dialogContent: ColumnLayout {
    spacing: -1

    Rectangle {
      Layout.fillWidth: true
      height: header.implicitHeight + 12
      color: Cpp_ThemeManager.colors["table_bg_header_top"]

      RowLayout {
        id: header

        spacing: 4
        anchors.fill: parent
        anchors.leftMargin: 8
        anchors.rightMargin: 8

        Image {
          sourceSize: Qt.size(18, 18)
          Layout.alignment: Qt.AlignVCenter
          source: Cpp_Misc_IconRegistry.icon("editor", "code", 16)
        }

        Label {
          text: qsTr("paint(ctx, w, h)")
          Layout.alignment: Qt.AlignVCenter
          font: Cpp_Misc_CommonFonts.boldUiFont
          color: Cpp_ThemeManager.colors["table_fg_header"]
        }

        Item { Layout.fillWidth: true }

        Widgets.ToolbarButton {
          iconSize: 16
          toolbarButton: false
          text: qsTr("Import…")
          horizontalLayout: true
          onClicked: editor.importFile()
          Layout.alignment: Qt.AlignVCenter
          ToolTip.text: qsTr("Import canvas code from a .js file")
          icon.source: Cpp_Misc_IconRegistry.icon("code", "open", 16)
        }

        Widgets.ToolbarButton {
          iconSize: 16
          toolbarButton: false
          horizontalLayout: true
          text: qsTr("Template")
          Layout.alignment: Qt.AlignVCenter
          onClicked: editor.selectTemplate()
          ToolTip.text: qsTr("Select a built-in canvas template")
          icon.source: Cpp_Misc_IconRegistry.icon("code", "template", 16)
        }

        Widgets.ToolbarButton {
          iconSize: 16
          text: qsTr("Format")
          toolbarButton: false
          horizontalLayout: true
          onClicked: editor.formatDocument()
          Layout.alignment: Qt.AlignVCenter
          ToolTip.text: qsTr("Reformat the canvas code")
          icon.source: Cpp_Misc_IconRegistry.icon("code", "reload", 16)
        }

        Widgets.ToolbarButton {
          iconSize: 16
          text: qsTr("Test")
          toolbarButton: false
          horizontalLayout: true
          Layout.alignment: Qt.AlignVCenter
          icon.source: Cpp_Misc_IconRegistry.icon("code", "test", 16)
          ToolTip.text: qsTr("Open a live preview with simulated dataset values")
          onClicked: {
            const ds = Cpp_JSON_ProjectEditor.currentGroupDatasetsForPreview()
            testDialog.showDialog(editor.text, qsTr("Preview"), ds)
          }
        }
      }
    }

    PainterTestDialog {
      id: testDialog
    }

    Rectangle {
      Layout.fillWidth: true
      height: 1
      color: Cpp_ThemeManager.colors["table_border_header"]
    }

    Item {
      Layout.fillWidth: true
      Layout.fillHeight: true

      PainterCodeEditor {
        id: editor

        anchors.fill: parent
      }

      MouseArea {
        anchors.fill: parent
        cursorShape: Qt.IBeamCursor
        propagateComposedEvents: true
        acceptedButtons: Qt.RightButton

        onClicked: (mouse) => {
          if (mouse.button === Qt.RightButton) {
            contextMenu.popup()
            mouse.accepted = true
          }
        }
      }
    }

    Rectangle {
      Layout.fillWidth: true
      height: 1
      color: Cpp_ThemeManager.colors["groupbox_border"]
    }

    RowLayout {
      spacing: 8
      Layout.margins: 8
      Layout.fillWidth: true

      Item { Layout.fillWidth: true }

      Widgets.IconButton {
        text: qsTr("Close")
        onClicked: root.close()
        icon.source: "qrc:/icons/buttons/close.svg"
      }
    }
  }

  Views.CodeEditorMenu {
    id: contextMenu

    codeEditor: editor
  }
}
