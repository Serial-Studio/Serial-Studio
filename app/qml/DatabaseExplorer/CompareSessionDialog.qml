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

//
// Picks the session laid over the one being explored and how the two are aligned (spec 0147):
// by their starts, by one mark chosen in each, or by an offset in seconds.
//
Widgets.SmartDialog {
  id: root

  title: qsTr("Compare With")

  //
  // Direct CSD size hints (bypasses Page implicit-size propagation)
  //
  preferredWidth: layout.implicitWidth
  preferredHeight: layout.implicitHeight

  property var model: null
  readonly property var marks: model ? model.marks : []
  readonly property bool comparing: model ? model.comparing : false
  readonly property var otherMarks: model ? model.comparisonMarks : []
  readonly property var sessions: Cpp_Sessions_Manager.sessionList.filter(
                                    s => root.model !== null
                                         && s.session_id !== root.model.sessionId
                                         && s.session_id !== Cpp_Sessions_Export.currentSessionId)

  function openDialog() {
    _offsetField.text = root.model ? root.model.offset.toFixed(3) : "0"
    root.show()
    root.raise()
  }

  function sessionLabel(session) {
    const title = session.project_title || qsTr("Session")
    return "#" + session.session_id + "  " + title + "  " + (session.started_at || "")
  }

  function markLabel(mark) {
    return mark.label + "  (" + mark.seconds.toFixed(3) + " s)"
  }

  function applyOffset() {
    const seconds = Number(_offsetField.text)
    if (isFinite(seconds))
      root.model.offset = seconds
  }

  Connections {
    target: root.model

    function onOffsetChanged() {
      if (!_offsetField.activeFocus)
        _offsetField.text = root.model.offset.toFixed(3)
    }
  }

  dialogContent: ColumnLayout {
    id: layout

    spacing: 12
    implicitWidth: 460

    Label {
      opacity: 0.7
      Layout.fillWidth: true
      wrapMode: Text.WordWrap
      font: Cpp_Misc_CommonFonts.uiFont
      color: Cpp_ThemeManager.colors["text"]
      text: qsTr("Datasets are paired by identity, then by name and unit. Each pair is drawn "
               + "in one color, the other session fainter.")
    }

    RowLayout {
      spacing: 8
      Layout.fillWidth: true

      Widgets.Combo {
        id: _sessionCombo

        Layout.fillWidth: true
        enabled: root.sessions.length > 0
        objectName: "sessionExplorer.compare.session"
        model: root.sessions.map(s => root.sessionLabel(s))
      }

      Widgets.PushButton {
        text: qsTr("Compare")
        enabled: root.sessions.length > 0
        objectName: "sessionExplorer.compare.start"
        onClicked: root.model.compareWith(root.sessions[_sessionCombo.currentIndex].session_id)
      }
    }

    Label {
      Layout.fillWidth: true
      wrapMode: Text.WordWrap
      font: Cpp_Misc_CommonFonts.uiFont
      visible: root.sessions.length === 0
      color: Cpp_ThemeManager.colors["text"]
      text: qsTr("This session file holds no other completed session.")
    }

    GridLayout {
      columns: 3
      rowSpacing: 8
      columnSpacing: 8
      Layout.fillWidth: true
      enabled: root.comparing

      Label {
        text: qsTr("Marks")
        color: Cpp_ThemeManager.colors["text"]
      } RowLayout {
        spacing: 4
        Layout.fillWidth: true

        Widgets.Combo {
          id: _markCombo

          Layout.fillWidth: true
          objectName: "sessionExplorer.compare.mark"
          model: root.marks.map(m => root.markLabel(m))
        }

        Widgets.Combo {
          id: _otherMarkCombo

          Layout.fillWidth: true
          objectName: "sessionExplorer.compare.otherMark"
          model: root.otherMarks.map(m => root.markLabel(m))
        }
      } Widgets.PushButton {
        text: qsTr("Align Marks")
        objectName: "sessionExplorer.compare.alignMarks"
        enabled: root.marks.length > 0 && root.otherMarks.length > 0
        onClicked: root.model.alignByMarks(root.marks[_markCombo.currentIndex].markId,
                                           root.otherMarks[_otherMarkCombo.currentIndex].markId)
      }

      Label {
        text: qsTr("Offset (s)")
        color: Cpp_ThemeManager.colors["text"]
      } Widgets.LineField {
        id: _offsetField

        Layout.fillWidth: true
        onAccepted: root.applyOffset()
        font: Cpp_Misc_CommonFonts.uiFont
        objectName: "sessionExplorer.compare.offset"
      } Widgets.PushButton {
        text: qsTr("Apply")
        onClicked: root.applyOffset()
        objectName: "sessionExplorer.compare.applyOffset"
      }
    }

    RowLayout {
      spacing: 8
      Layout.fillWidth: true

      Widgets.PushButton {
        enabled: root.comparing
        text: qsTr("Align Starts")
        onClicked: root.model.alignByStart()
        objectName: "sessionExplorer.compare.alignStarts"
      }

      Widgets.PushButton {
        enabled: root.comparing
        text: qsTr("Stop Comparing")
        onClicked: root.model.stopComparing()
        objectName: "sessionExplorer.compare.stop"
      }

      Item {
        Layout.fillWidth: true
      }

      Widgets.PushButton {
        text: qsTr("Close")
        onClicked: root.close()
        objectName: "sessionExplorer.compare.close"
      }
    }
  }
}
