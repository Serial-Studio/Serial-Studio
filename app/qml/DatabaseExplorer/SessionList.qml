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

Widgets.Pane {
  id: root

  title: qsTr("Sessions")
  icon: Cpp_Misc_IconRegistry.icon("panes", "sessions", 16)
  headerVisible: typeof app === "undefined" || !app.runtimeMode

  //
  // Custom properties
  //
  property string searchText: ""

  //
  // Formats a session's recorded payload size. Frame count was a misleading metric for stream
  // sources, which write blocks rather than reading rows and so always reported one frame.
  //
  function formatSize(bytes) {
    const value = bytes || 0
    if (value <= 0)
      return "--"

    if (value < 1024)
      return qsTr("%1 B").arg(value)

    if (value < 1024 * 1024)
      return qsTr("%1 KB").arg((value / 1024).toFixed(1))

    if (value < 1024 * 1024 * 1024)
      return qsTr("%1 MB").arg((value / (1024 * 1024)).toFixed(1))

    return qsTr("%1 GB").arg((value / (1024 * 1024 * 1024)).toFixed(2))
  }

  readonly property real totalBytes: {
    let total = 0
    const sessions = Cpp_Sessions_Manager.sessionList
    for (let i = 0; i < sessions.length; ++i)
      total += sessions[i].size_bytes || 0

    return total
  }

  readonly property var filteredSessions: {
    const q = searchText.toLowerCase().trim()
    if (!q)
      return Cpp_Sessions_Manager.sessionList

    return Cpp_Sessions_Manager.sessionList.filter(function(s) {
      return (s.project_title || "").toLowerCase().indexOf(q) >= 0
             || (s.started_at || "").toLowerCase().indexOf(q) >= 0
             || (s.tag_labels || "").toLowerCase().indexOf(q) >= 0
             || (s.notes || "").toLowerCase().indexOf(q) >= 0
    })
  }

  //
  // Main layout
  //
  ColumnLayout {
    spacing: 0
    anchors {
      fill: parent
      leftMargin: -9
      topMargin: -16
      rightMargin: -9
      bottomMargin: -9
    }

    //
    // Search field
    //
    Rectangle {
      implicitHeight: 48
      Layout.topMargin: -1
      Layout.fillWidth: true
      color: Cpp_ThemeManager.colors["groupbox_background"]

      Rectangle {
        height: 1
        width: parent.width
        anchors.bottom: parent.bottom
        color: Cpp_ThemeManager.colors["groupbox_border"]
      }

      Widgets.SearchField {
        implicitHeight: 32
        placeholderText: qsTr("Search…")
        color: Cpp_ThemeManager.colors["base"]
        onTextChanged: root.searchText = text

        anchors {
          leftMargin: 6
          rightMargin: 6
          left: parent.left
          right: parent.right
          verticalCenter: parent.verticalCenter
        }
      }
    }

    //
    // Session list: one two-line row per session, newest first
    //
    ListView {
      id: sessionListView

      clip: true
      spacing: 2
      Layout.topMargin: 6
      Layout.leftMargin: 6
      Layout.rightMargin: 6
      Layout.fillWidth: true
      Layout.fillHeight: true
      model: root.filteredSessions
      boundsBehavior: Flickable.StopAtBounds

      ScrollBar.vertical: ScrollBar {
        policy: ScrollBar.AsNeeded
      }

      delegate: Rectangle {
        id: sessionRow

        required property var modelData
        readonly property string tags: modelData.tag_labels || ""
        readonly property bool isCurrent:
          modelData.session_id === Cpp_Sessions_Manager.selectedSessionId

        radius: 6
        implicitHeight: 46
        width: ListView.view.width
        color: isCurrent ? Qt.alpha(Cpp_ThemeManager.colors["text"], 0.12)
                         : _rowArea.containsMouse ? Qt.alpha(Cpp_ThemeManager.colors["text"], 0.06)
                                                  : "transparent"

        MouseArea {
          id: _rowArea

          hoverEnabled: true
          anchors.fill: parent
          cursorShape: Qt.PointingHandCursor
          onClicked: {
            sessionListView.forceActiveFocus()
            Cpp_Sessions_Manager.selectedSessionId = sessionRow.modelData.session_id
          }
        }

        ColumnLayout {
          spacing: 2
          anchors {
            leftMargin: 10
            rightMargin: 10
            left: parent.left
            right: parent.right
            verticalCenter: parent.verticalCenter
          }

          Label {
            Layout.fillWidth: true
            elide: Text.ElideRight
            font: Cpp_Misc_CommonFonts.boldUiFont
            color: Cpp_ThemeManager.colors["text"]
            text: sessionRow.modelData.started_at || ""
          }

          RowLayout {
            spacing: 8
            Layout.fillWidth: true

            Label {
              color: Cpp_ThemeManager.colors["placeholder_text"]
              text: root.formatSize(sessionRow.modelData.size_bytes)
              font: Cpp_Misc_CommonFonts.customUiFont(0.9, false)
            }

            Label {
              Layout.fillWidth: true
              text: sessionRow.tags
              elide: Text.ElideRight
              horizontalAlignment: Text.AlignRight
              color: Cpp_ThemeManager.colors["placeholder_text"]
              font: Cpp_Misc_CommonFonts.customUiFont(0.9, false)
            }
          }
        }
      }

      Label {
        opacity: 0.5
        anchors.centerIn: parent
        visible: sessionListView.count === 0
        color: Cpp_ThemeManager.colors["text"]
        horizontalAlignment: Text.AlignHCenter
        text: Cpp_Sessions_Manager.isOpen
              ? qsTr("No sessions found.")
              : qsTr("No session file open.")
      }
    }

    //
    // Footer: how much the open file holds
    //
    Label {
      Layout.margins: 8
      Layout.leftMargin: 16
      Layout.fillWidth: true
      elide: Text.ElideRight
      visible: Cpp_Sessions_Manager.sessionList.length > 0
      color: Cpp_ThemeManager.colors["placeholder_text"]
      font: Cpp_Misc_CommonFonts.customUiFont(0.9, false)
      text: qsTr("%1 sessions  \u00b7  %2").arg(Cpp_Sessions_Manager.sessionList.length)
                                           .arg(root.formatSize(root.totalBytes))
    }
  }
}
