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

  component SectionLabel: Label {
    font: Cpp_Misc_CommonFonts.customUiFont(0.75, true)
    color: Cpp_ThemeManager.colors["pane_section_label"]
    Component.onCompleted: font.capitalization = Font.AllUppercase
  }

  component Card: Rectangle {
    radius: 8
    border.width: 1
    Layout.fillWidth: true
    color: Cpp_ThemeManager.colors["groupbox_background"]
    border.color: Cpp_ThemeManager.colors["groupbox_border"]
  }

  component Hint: Label {
    Layout.fillWidth: true
    Layout.preferredWidth: 1
    wrapMode: Text.WordWrap
    font: Cpp_Misc_CommonFonts.uiFont
    color: Cpp_ThemeManager.colors["placeholder_text"]
  }

  dialogContent: ColumnLayout {
    id: layout

    spacing: 12

    Label {
      Layout.fillWidth: true
      Layout.preferredWidth: 520
      wrapMode: Text.WordWrap
      font: Cpp_Misc_CommonFonts.uiFont
      color: Cpp_ThemeManager.colors["text"]
      text: qsTr("Lay another session of this file over the one you are exploring. Datasets "
               + "are paired by identity, then by name and unit. Each pair is drawn in one "
               + "color, the other session fainter.")
    }

    //
    // Section 1: the session laid over this one
    //
    ColumnLayout {
      spacing: 4
      Layout.fillWidth: true

      SectionLabel {
        text: qsTr("Other Session")
      }

      Card {
        implicitHeight: _sessionLayout.implicitHeight + 16

        ColumnLayout {
          id: _sessionLayout

          spacing: 8
          anchors.margins: 8
          anchors.fill: parent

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
              Layout.minimumWidth: 112
              enabled: root.sessions.length > 0
              objectName: "sessionExplorer.compare.start"
              onClicked: root.model.compareWith(
                           root.sessions[_sessionCombo.currentIndex].session_id)
            }
          }

          Hint {
            visible: root.sessions.length === 0
            text: qsTr("This session file holds no other completed session.")
          }
        }
      }
    }

    //
    // Section 2: how the two sessions line up in time
    //
    ColumnLayout {
      spacing: 4
      Layout.fillWidth: true

      SectionLabel {
        text: qsTr("Alignment")
      }

      Card {
        implicitHeight: _alignLayout.implicitHeight + 16

        ColumnLayout {
          id: _alignLayout

          spacing: 8
          anchors.margins: 8
          anchors.fill: parent

          Hint {
            visible: !root.comparing
            text: qsTr("Choose a session and click Compare to line the two up.")
          }

          GridLayout {
            columns: 3
            rowSpacing: 8
            columnSpacing: 8
            Layout.fillWidth: true
            enabled: root.comparing

            Label {
              text: qsTr("Starts")
              font: Cpp_Misc_CommonFonts.uiFont
              color: Cpp_ThemeManager.colors["text"]
            } Hint {
              text: qsTr("Both sessions begin at zero.")
            } Widgets.PushButton {
              Layout.minimumWidth: 112
              text: qsTr("Align Starts")
              onClicked: root.model.alignByStart()
              objectName: "sessionExplorer.compare.alignStarts"
            }

            Label {
              text: qsTr("Marks")
              font: Cpp_Misc_CommonFonts.uiFont
              color: Cpp_ThemeManager.colors["text"]
            } RowLayout {
              spacing: 4
              Layout.fillWidth: true

              Widgets.Combo {
                id: _markCombo

                Layout.fillWidth: true
                Layout.preferredWidth: 1
                objectName: "sessionExplorer.compare.mark"
                model: root.marks.map(m => root.markLabel(m))
              }

              Widgets.Combo {
                id: _otherMarkCombo

                Layout.fillWidth: true
                Layout.preferredWidth: 1
                objectName: "sessionExplorer.compare.otherMark"
                model: root.otherMarks.map(m => root.markLabel(m))
              }
            } Widgets.PushButton {
              Layout.minimumWidth: 112
              text: qsTr("Align Marks")
              onClicked: root.model.alignByMarks(
                           root.marks[_markCombo.currentIndex].markId,
                           root.otherMarks[_otherMarkCombo.currentIndex].markId)
              objectName: "sessionExplorer.compare.alignMarks"
              enabled: root.marks.length > 0 && root.otherMarks.length > 0
            }

            Label {
              text: qsTr("Offset (s)")
              font: Cpp_Misc_CommonFonts.uiFont
              color: Cpp_ThemeManager.colors["text"]
            } Widgets.LineField {
              id: _offsetField

              Layout.fillWidth: true
              onAccepted: root.applyOffset()
              font: Cpp_Misc_CommonFonts.monoFont
              objectName: "sessionExplorer.compare.offset"
            } Widgets.PushButton {
              text: qsTr("Apply")
              Layout.minimumWidth: 112
              onClicked: root.applyOffset()
              objectName: "sessionExplorer.compare.applyOffset"
            }
          }

          Hint {
            text: qsTr("Aligning by marks needs at least one mark in each session.")
            visible: root.comparing && (root.marks.length === 0 || root.otherMarks.length === 0)
          }
        }
      }
    }

    //
    // Footer
    //
    RowLayout {
      spacing: 8
      Layout.topMargin: 8
      Layout.fillWidth: true

      Widgets.IconButton {
        enabled: root.comparing
        text: qsTr("Stop Comparing")
        icon.source: "qrc:/icons/buttons/media-stop.svg"
        onClicked: root.model.stopComparing()
        objectName: "sessionExplorer.compare.stop"
      }

      Item {
        Layout.fillWidth: true
      }

      Widgets.IconButton {
        text: qsTr("Close")
        icon.source: "qrc:/icons/buttons/close.svg"
        onClicked: root.close()
        objectName: "sessionExplorer.compare.close"
      }
    }
  }
}
