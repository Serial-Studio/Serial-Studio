/*
 * Serial Studio
 * https://serial-studio.com/
 *
 * Copyright (C) 2020-2025 Alex Spataru
 *
 * SPDX-License-Identifier: LicenseRef-SerialStudio-Commercial
 */

import QtQuick
import QtQuick.Layouts
import QtQuick.Controls

import "../Widgets" as Widgets
import "../Commands" as Commands

Widgets.Pane {
  id: root

  title: qsTr("Session Details")
  headerVisible: !root.operatorMode
  icon: Cpp_Misc_IconRegistry.icon("panes", "details", 16)

  //
  // Custom properties
  //
  property int sessionId: Cpp_Sessions_Manager.selectedSessionId
  property var metadata: sessionId >= 0
                         ? Cpp_Sessions_Manager.sessionMetadata(sessionId)
                         : ({})
  property var streamStats: []
  property var regression: ({})
  property int regressionAffectedCount: 0
  property int comparisonSessionId: -999

  //
  // Narrowest usable width of the pane; the explorer window derives its minimum
  // size from this. The command band scrolls, so it imposes no floor of its own.
  //
  readonly property real minimumUsableWidth: 360

  //
  // One line for what the session lost while recording, summed per site (spec 0144)
  //
  function lossSummary() {
    const losses = root.metadata.losses || []
    const amounts = {}
    const order = []
    for (let i = 0; i < losses.length; ++i) {
      const site = losses[i].site
      if (amounts[site] === undefined) {
        amounts[site] = 0
        order.push(site)
      }

      amounts[site] += losses[i].amount
    }

    const parts = []
    for (let j = 0; j < order.length; ++j)
      parts.push(root.lossPhrase(order[j], amounts[order[j]]))

    return parts.join(", ")
  }

  //
  // Maps a loss site to user-facing text; an unknown site keeps its stored name
  //
  function lossPhrase(site, amount) {
    const count = Number(amount).toLocaleString(Qt.locale(), "f", 0)
    if (site === "link-queue")
      return qsTr("%1 frames dropped by a full link queue").arg(count)

    if (site === "stream-block")
      return qsTr("%1 stream blocks lost before publication").arg(count)

    if (site === "recorder-queue")
      return qsTr("%1 blocks discarded by a full recorder queue").arg(count)

    if (site === "raw-queue")
      return qsTr("%1 raw byte chunks discarded").arg(count)

    if (site === "snapshot-queue")
      return qsTr("%1 variable snapshots discarded").arg(count)

    return count + " (" + site + ")"
  }

  //
  // Maps a regression drift verdict to user-facing text
  //
  function driftLabel(verdict) {
    if (verdict === "identical")
      return qsTr("Identical")

    if (verdict === "value-drift")
      return qsTr("Value drift")

    if (verdict === "coverage-drift")
      return qsTr("Coverage drift")

    if (verdict === "structural-drift")
      return qsTr("Structural drift")

    if (verdict === "not_verifiable")
      return qsTr("Not mechanically comparable")

    return qsTr("Check failed")
  }

  //
  // True when the explorer is opened from a deployed shortcut. Edits are
  // then restricted to the session currently being recorded.
  //
  readonly property bool operatorMode: typeof app !== "undefined"
                                       && app.runtimeMode

  //
  // Author mode: always editable. Operator mode: only the live session is editable
  //
  readonly property bool editsAllowed:
    !operatorMode
    || (Cpp_CommercialBuild
        && root.sessionId >= 0
        && root.sessionId === Cpp_Sessions_Export.currentSessionId)

  //
  // Session explorer window the detail toolbar's Explore and Compare With commands open
  //
  property var explorerWindow: null

  //
  // Marks of the selected session (spec 0146). A mark is edited only on a completed session
  // and never in operator mode; the file lock refuses deletion alone, as it does for sessions.
  //
  property int editingMarkId: -1
  readonly property var marks: Cpp_Sessions_Manager.selectedSessionMarks
  readonly property bool markEditsAllowed:
    !root.operatorMode
    && root.sessionId >= 0
    && root.sessionId !== Cpp_Sessions_Export.currentSessionId

  //
  // Formats a mark's time from the start of its session as H:MM:SS.t
  //
  function markTime(seconds) {
    const tenths  = Math.max(0, Math.floor((Number(seconds) || 0) * 10))
    const hours   = Math.floor(tenths / 36000)
    const minutes = Math.floor((tenths % 36000) / 600)
    const whole   = Math.floor((tenths % 600) / 10)
    return hours + ":" + String(minutes).padStart(2, "0") + ":"
        + String(whole).padStart(2, "0") + "." + (tenths % 10)
  }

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

  //
  // Summarises recorded stream data so a capture can be confirmed without replaying it
  //
  function streamSummary() {
    if (!root.streamStats || root.streamStats.length === 0)
      return ""

    var samples = 0
    var start = -1
    var end = -1
    for (var i = 0; i < root.streamStats.length; ++i) {
      var entry = root.streamStats[i]
      samples += entry.sampleCount
      if (start < 0 || entry.startNs < start)
        start = entry.startNs

      if (end < 0 || entry.endNs > end)
        end = entry.endNs
    }

    var seconds = (end - start) / 1000000000
    return qsTr("%1 samples over %2 s, %3 datasets")
             .arg(samples).arg(seconds.toFixed(1)).arg(root.streamStats.length)
  }

  //
  // Caption above one section of the detail column
  //
  component SectionLabel: Label {
    Layout.topMargin: 4
    Layout.fillWidth: true
    color: Cpp_ThemeManager.colors["pane_section_label"]
    font: Cpp_Misc_CommonFonts.customUiFont(0.75, true)
    Component.onCompleted: font.capitalization = Font.AllUppercase
  }

  //
  // One figure of the recording: a dim caption over its value
  //
  component Stat: ColumnLayout {
    id: _stat

    property string label: ""
    property string value: ""

    spacing: 2
    Layout.fillWidth: true
    Layout.preferredWidth: 150

    Label {
      text: _stat.label
      Layout.fillWidth: true
      elide: Text.ElideRight
      color: Cpp_ThemeManager.colors["placeholder_text"]
      font: Cpp_Misc_CommonFonts.customUiFont(0.88, false)
    }

    Label {
      text: _stat.value
      Layout.fillWidth: true
      elide: Text.ElideRight
      font: Cpp_Misc_CommonFonts.boldUiFont
      color: Cpp_ThemeManager.colors["text"]
    }
  }

  //
  // Refresh when selected session changes
  //
  Connections {
    target: Cpp_Sessions_Manager
    function onSelectedSessionChanged() {
      root.sessionId = Cpp_Sessions_Manager.selectedSessionId
      root.metadata  = root.sessionId >= 0
                       ? Cpp_Sessions_Manager.sessionMetadata(root.sessionId)
                       : {}

      if (root.sessionId === root.comparisonSessionId)
        return

      root.editingMarkId = -1
      root.comparisonSessionId = root.sessionId
      root.streamStats = []
      root.regression = {}
      root.regressionAffectedCount = 0
      if (root.sessionId >= 0)
        Cpp_Sessions_Manager.requestStreamStats(root.sessionId)
    }

    function onSessionStreamStatsReady(id, stats) {
      if (id === root.sessionId)
        root.streamStats = stats
    }

    function onRegressionReportChanged() {
      const report = Cpp_Sessions_Manager.lastRegressionReport
      const reportId = (report && report.sessionId !== undefined) ? report.sessionId : -1
      if (reportId >= 0 && reportId !== root.sessionId)
        return

      root.regression = report
      if (!report || !report.verdict)
        root.regressionAffectedCount = 0
    }
  }

  //
  // Report options dialog, opened by the Generate Report button
  //
  ReportOptionsDialog {
    id: _reportDialog
  }

  //
  // Side-by-side drift comparison window (spec 0047)
  //
  DriftReportDialog {
    id: _driftDialog
  }

  //
  // Dataset and value picker for marks generated from recorded data (spec 0146)
  //
  MarksFromDataDialog {
    id: _marksFromDataDialog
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
    // Empty state
    //
    Label {
      opacity: 0.5
      visible: root.sessionId < 0
      Layout.alignment: Qt.AlignCenter
      color: Cpp_ThemeManager.colors["text"]
      text: qsTr("Select a session to view details.")
    }

    //
    // Session commands: secondary ribbon band, pinned above the scrolling detail
    //
    Rectangle {
      id: commandBand

      z: 2
      Layout.topMargin: -1
      Layout.fillWidth: true
      Layout.preferredHeight: 48
      visible: root.sessionId >= 0
      color: Cpp_ThemeManager.colors["groupbox_background"]

      Rectangle {
        height: 1
        width: parent.width
        anchors.bottom: parent.bottom
        color: Cpp_ThemeManager.colors["groupbox_border"]
      }

      DatabaseCommandBindings {
        id: _detailBindings

        reportDialog: _reportDialog
        explorerWindow: root.explorerWindow
      }

      Commands.CommandModel {
        id: _detailModel

        context: "database"
        bindingSets: [_detailBindings]
      }

      Widgets.CommandToolbar {
        compact: true
        model: _detailModel
        secondaryToolbar: true
        surface: "database-detail-toolbar"
        anchors {
          fill: parent
          leftMargin: 4
          rightMargin: 4
        }
      }
    }

    //
    // Detail view (visible when a session is selected)
    //
    Flickable {
      clip: true
      Layout.fillWidth: true
      Layout.fillHeight: true
      visible: root.sessionId >= 0
      boundsBehavior: Flickable.StopAtBounds
      contentHeight: detailColumn.implicitHeight + 40

      ScrollBar.vertical: ScrollBar {
        policy: ScrollBar.AsNeeded
      }

      ColumnLayout {
        id: detailColumn

        spacing: 12
        width: parent.width

        anchors {
          margins: 20
          top: parent.top
          left: parent.left
          right: parent.right
        }

        //
        // Headline: when the session was recorded, and for which project
        //
        ColumnLayout {
          spacing: 2
          Layout.fillWidth: true

          Label {
            Layout.fillWidth: true
            elide: Text.ElideRight
            color: Cpp_ThemeManager.colors["text"]
            text: root.metadata.started_at || "--.--"
            font: Cpp_Misc_CommonFonts.customUiFont(1.5, true)
          }

          Label {
            Layout.fillWidth: true
            elide: Text.ElideRight
            color: Cpp_ThemeManager.colors["placeholder_text"]
            text: qsTr("%1  \u00b7  Session %2").arg(root.metadata.project_title || "--.--")
                                                .arg(root.sessionId)
          }
        }

        //
        // What the session lost while recording (spec 0144)
        //
        Rectangle {
          radius: 8
          border.width: 1
          Layout.fillWidth: true
          visible: lossLabel.text.length > 0
          implicitHeight: lossLabel.implicitHeight + 20
          border.color: Cpp_ThemeManager.colors["alarm"]
          color: Cpp_ThemeManager.colors["groupbox_background"]

          Label {
            id: lossLabel

            wrapMode: Text.WordWrap
            color: Cpp_ThemeManager.colors["text"]
            text: {
              const summary = root.lossSummary()
              return summary.length > 0 ? qsTr("Data lost while recording: %1.").arg(summary) : ""
            }
            anchors {
              margins: 10
              left: parent.left
              right: parent.right
              verticalCenter: parent.verticalCenter
            }
          }
        }

        //
        // Figures of the recording
        //
        Rectangle {
          radius: 8
          border.width: 1
          Layout.fillWidth: true
          implicitHeight: _figures.implicitHeight + 24
          color: Cpp_ThemeManager.colors["groupbox_background"]
          border.color: Cpp_ThemeManager.colors["groupbox_border"]

          ColumnLayout {
            id: _figures

            spacing: 10
            anchors {
              margins: 12
              left: parent.left
              right: parent.right
              verticalCenter: parent.verticalCenter
            }

            RowLayout {
              spacing: 12
              Layout.fillWidth: true

              Stat {
                label: qsTr("Started")
                value: root.metadata.started_at || "--.--"
              }

              Stat {
                label: qsTr("Ended")
                value: root.metadata.ended_at || qsTr("In progress")
              }

              Stat {
                label: qsTr("Size")
                Layout.preferredWidth: 80
                value: root.formatSize(root.metadata.size_bytes)
              }
            }

            Label {
              Layout.fillWidth: true
              wrapMode: Text.WordWrap
              text: root.streamSummary()
              visible: root.streamStats.length > 0
              color: Cpp_ThemeManager.colors["placeholder_text"]
              font: Cpp_Misc_CommonFonts.customUiFont(0.9, false)
            }
          }
        }

        //
        // Notes section
        //
        SectionLabel {
          text: qsTr("Notes")
        }

        TextArea {
          id: notesArea

          Layout.fillWidth: true
          Layout.preferredHeight: 80
          wrapMode: TextEdit.Wrap
          readOnly: !root.editsAllowed
          opacity: root.editsAllowed ? 1 : 0.7
          placeholderText: root.editsAllowed
                           ? qsTr("Add session notes…")
                           : qsTr("Notes are read-only for completed sessions.")
          text: Cpp_Sessions_Manager.selectedSessionNotes
          color: Cpp_ThemeManager.colors["text"]
          font: Cpp_Misc_CommonFonts.uiFont

          function commitNotes() {
            if (root.editsAllowed)
              Cpp_Sessions_Manager.selectedSessionNotes = text
          }

          onEditingFinished: commitNotes()
        }

        //
        // Marks section
        //
        RowLayout {
          spacing: 8
          Layout.fillWidth: true

          SectionLabel {
            text: qsTr("Marks")
          }

          Widgets.PushButton {
            visible: root.markEditsAllowed
            text: qsTr("Marks from Data…")
            objectName: "sessions.marksFromData"
            onClicked: _marksFromDataDialog.openFor(root.sessionId)
          }
        }

        Label {
          opacity: 0.6
          Layout.fillWidth: true
          wrapMode: Text.WordWrap
          visible: root.marks.length === 0
          font: Cpp_Misc_CommonFonts.uiFont
          color: Cpp_ThemeManager.colors["text"]
          text: qsTr("No marks. Use the Mark command while a session is being recorded.")
        }

        //
        // Mark list: a view, since a session may hold thousands of marks
        //
        ListView {
          id: _marksView

          clip: true
          spacing: 2
          model: root.marks
          Layout.fillWidth: true
          visible: root.marks.length > 0
          boundsBehavior: Flickable.StopAtBounds
          Layout.preferredHeight: Math.min(contentHeight, 220)

          ScrollBar.vertical: ScrollBar {}

          delegate: Rectangle {
            id: _markRow

            required property var modelData
            readonly property bool editing: root.editingMarkId === modelData.markId

            radius: 5
            border.width: 1
            width: ListView.view.width
            implicitHeight: _markLayout.implicitHeight + 8
            color: Cpp_ThemeManager.colors["groupbox_background"]
            border.color: Cpp_ThemeManager.colors["groupbox_border"]

            function commit() {
              const label = _markName.text.trim()
              if (label.length === 0)
                return

              Cpp_Sessions_Manager.updateMark(modelData.markId, label, _markNote.text)
              root.editingMarkId = -1
            }

            TapHandler {
              enabled: !root.operatorMode && !_markRow.editing
              onDoubleTapped: Cpp_Sessions_Manager.replayAtMark(_markRow.modelData.markId)
            }

            RowLayout {
              id: _markLayout

              spacing: 8
              anchors {
                leftMargin: 8
                rightMargin: 4
                left: parent.left
                right: parent.right
                verticalCenter: parent.verticalCenter
              }

              Label {
                font: Cpp_Misc_CommonFonts.monoFont
                color: Cpp_ThemeManager.colors["text"]
                text: root.markTime(_markRow.modelData.seconds)
              }

              Label {
                elide: Text.ElideRight
                visible: !_markRow.editing
                text: _markRow.modelData.label
                font: Cpp_Misc_CommonFonts.boldUiFont
                color: Cpp_ThemeManager.colors["text"]
                Layout.maximumWidth: _markRow.width * 0.4
              }

              Label {
                opacity: 0.7
                Layout.fillWidth: true
                elide: Text.ElideRight
                visible: !_markRow.editing
                font: Cpp_Misc_CommonFonts.uiFont
                text: _markRow.modelData.note || ""
                color: Cpp_ThemeManager.colors["text"]
              }

              Widgets.LineField {
                id: _markName

                maximumLength: 128
                visible: _markRow.editing
                Layout.preferredWidth: 140
                onAccepted: _markRow.commit()
                placeholderText: qsTr("Name")
                objectName: "sessions.mark.name"
                font: Cpp_Misc_CommonFonts.uiFont
              }

              Widgets.LineField {
                id: _markNote

                maximumLength: 4096
                Layout.fillWidth: true
                visible: _markRow.editing
                onAccepted: _markRow.commit()
                placeholderText: qsTr("Note")
                objectName: "sessions.mark.note"
                font: Cpp_Misc_CommonFonts.uiFont
              }

              Widgets.IconButton {
                flat: true
                iconSize: 14
                Layout.preferredWidth: 26
                objectName: "sessions.mark.replay"
                icon.source: "qrc:/icons/buttons/play.svg"
                ToolTip.text: qsTr("Replay from this mark")
                visible: !root.operatorMode && !_markRow.editing
                onClicked: Cpp_Sessions_Manager.replayAtMark(_markRow.modelData.markId)
              }

              Widgets.IconButton {
                flat: true
                iconSize: 14
                Layout.preferredWidth: 26
                objectName: "sessions.mark.edit"
                ToolTip.text: qsTr("Rename or annotate")
                icon.source: "qrc:/icons/buttons/rename.svg"
                visible: root.markEditsAllowed && !_markRow.editing
                onClicked: {
                  _markName.text = _markRow.modelData.label
                  _markNote.text = _markRow.modelData.note || ""
                  root.editingMarkId = _markRow.modelData.markId
                  _markName.forceActiveFocus()
                }
              }

              Widgets.IconButton {
                flat: true
                iconSize: 14
                Layout.preferredWidth: 26
                objectName: "sessions.mark.delete"
                enabled: !Cpp_Sessions_Manager.locked
                ToolTip.text: qsTr("Delete this mark")
                icon.source: "qrc:/icons/buttons/trash.svg"
                visible: root.markEditsAllowed && !_markRow.editing
                onClicked: {
                  if (Cpp_Misc_Utilities.confirmDestructive(qsTr("Delete this mark?"),
                                                            qsTr("The mark is removed from the session."),
                                                            qsTr("Delete Mark")))
                    Cpp_Sessions_Manager.deleteMark(_markRow.modelData.markId)
                }
              }

              Widgets.IconButton {
                flat: true
                iconSize: 14
                Layout.preferredWidth: 26
                visible: _markRow.editing
                ToolTip.text: qsTr("Save")
                onClicked: _markRow.commit()
                objectName: "sessions.mark.save"
                enabled: _markName.text.trim().length > 0
                icon.source: "qrc:/icons/buttons/apply.svg"
              }

              Widgets.IconButton {
                flat: true
                iconSize: 14
                Layout.preferredWidth: 26
                visible: _markRow.editing
                ToolTip.text: qsTr("Cancel")
                onClicked: root.editingMarkId = -1
                objectName: "sessions.mark.cancel"
                icon.source: "qrc:/icons/buttons/cancel.svg"
              }
            }
          }
        }

        //
        // Tags section
        //
        SectionLabel {
          text: qsTr("Tags")
        }

        //
        // Session tags
        //
        Flow {
          spacing: 6
          Layout.fillWidth: true

          Repeater {
            model: Cpp_Sessions_Manager.selectedSessionTags

            delegate: Rectangle {
              height: 24
              radius: 12
              width: chipRow.implicitWidth + 20
              color: Qt.alpha(Cpp_ThemeManager.colors["text"], 0.12)

              Row {
                id: chipRow

                spacing: 4
                anchors.centerIn: parent

                Label {
                  text: modelData.label
                  font: Cpp_Misc_CommonFonts.uiFont
                  anchors.verticalCenter: parent.verticalCenter
                  color: Cpp_ThemeManager.colors["text"]
                }

                ToolButton {
                  flat: true
                  icon.width: 12
                  icon.height: 12
                  background: Item {}
                  visible: root.editsAllowed
                  anchors.verticalCenter: parent.verticalCenter
                  icon.source: "qrc:/icons/buttons/close.svg"
                  icon.color: Cpp_ThemeManager.colors["text"]
                  onClicked: Cpp_Sessions_Manager.removeTagFromSession(root.sessionId, modelData.tag_id)
                  ToolTip.delay: 700
                  ToolTip.visible: hovered
                  ToolTip.text: qsTr("Remove this tag")
                }
              }
            }
          }
        }

        //
        // Add new tag
        //
        RowLayout {
          spacing: 8
          Layout.fillWidth: true
          visible: root.editsAllowed

          Widgets.LineField {
            id: tagField

            Layout.fillWidth: true
            font: Cpp_Misc_CommonFonts.uiFont
            placeholderText: qsTr("New tag…")
            onAccepted: addTagBtn.clicked()
          }

          Widgets.PushButton {
            id: addTagBtn

            text: qsTr("Add")
            enabled: tagField.text.trim().length > 0
            onClicked: {
              const label = tagField.text.trim()
              if (label.length === 0)
                return

              Cpp_Sessions_Manager.addTagAndAssign(root.sessionId, label)
              tagField.text = ""
            }
          }
        }

        //
        // Project comparison (spec 0047; ephemeral, never stored with the session)
        //
        SectionLabel {
          visible: !root.operatorMode
          text: qsTr("Project Comparison")
        }

        //
        // Regression drift report
        //
        Rectangle {
          radius: 8
          border.width: 1
          Layout.fillWidth: true
          Layout.preferredHeight: 180
          visible: !root.operatorMode
          color: Cpp_ThemeManager.colors["groupbox_background"]
          border.color: Cpp_ThemeManager.colors["groupbox_border"]

          ScrollView {
            id: _comparisonView

            clip: true
            contentWidth: availableWidth
            ScrollBar.vertical.policy: ScrollBar.AsNeeded
            anchors {
              margins: 8
              fill: parent
            }

            ColumnLayout {
              spacing: 4
              visible: !root.operatorMode
              width: _comparisonView.availableWidth

              Label {
                opacity: 0.6
                wrapMode: Text.Wrap
                Layout.fillWidth: true
                visible: !root.regression.verdict
                color: Cpp_ThemeManager.colors["text"]
                font: Cpp_Misc_CommonFonts.customUiFont(0.85, false)
                text: qsTr("Shows how the project open in the editor would decode this recording, "
                           + "and where its values differ from the recorded ones. Nothing is "
                           + "saved to the recording.")
              }

              Label {
                Layout.fillWidth: true
                elide: Text.ElideRight
                visible: !!root.regression.verdict
                color: Cpp_ThemeManager.colors["text"]
                font: Cpp_Misc_CommonFonts.boldUiFont
                text: root.driftLabel(root.regression.verdict)
              }

              Label {
                opacity: 0.6
                Layout.fillWidth: true
                elide: Text.ElideRight
                visible: !!(root.regression.candidate || {}).title
                         || !!(root.regression.candidate || {}).sha256
                color: Cpp_ThemeManager.colors["text"]
                font: Cpp_Misc_CommonFonts.monoFont
                text: qsTr("Candidate: %1 (%2)").arg(
                        (root.regression.candidate || {}).title || qsTr("untitled"))
                      .arg(((root.regression.candidate || {}).sha256 || "").substring(0, 12))
              }

              Label {
                opacity: 0.6
                Layout.fillWidth: true
                elide: Text.ElideRight
                visible: !!root.regression.baselineReproduction
                color: Cpp_ThemeManager.colors["text"]
                font: Cpp_Misc_CommonFonts.customUiFont(0.85, false)
                text: qsTr("Archived-configuration reproduction status: %1").arg(
                        root.regression.baselineReproduction || "")
              }

              Label {
                wrapMode: Text.Wrap
                Layout.fillWidth: true
                visible: root.regression.verdict === "error" && !!root.regression.error
                color: Cpp_ThemeManager.colors["alarm"]
                font: Cpp_Misc_CommonFonts.uiFont
                text: root.regression.error || ""
              }

              Label {
                opacity: 0.8
                wrapMode: Text.Wrap
                Layout.fillWidth: true
                visible: root.regression.verdict === "error" && !!root.regression.hint
                color: Cpp_ThemeManager.colors["text"]
                font: Cpp_Misc_CommonFonts.customUiFont(0.85, false)
                text: root.regression.hint || ""
              }

              Repeater {
                model: root.regression.notes || []

                delegate: Label {
                  opacity: 0.8
                  wrapMode: Text.Wrap
                  Layout.fillWidth: true
                  text: modelData
                  color: Cpp_ThemeManager.colors["text"]
                  font: Cpp_Misc_CommonFonts.customUiFont(0.85, false)
                }
              }

              Repeater {
                model: {
                  const all = (root.regression.datasets || []).filter(function(d) {
                    return !!d.structural || (d.changed || 0) > 0
                        || (d.onlyBaseline || 0) > 0 || (d.onlyCandidate || 0) > 0
                  })
                  root.regressionAffectedCount = all.length
                  return all.slice(0, 20)
                }

                delegate: Label {
                  opacity: 0.8
                  Layout.fillWidth: true
                  elide: Text.ElideRight
                  color: Cpp_ThemeManager.colors["text"]
                  font: Cpp_Misc_CommonFonts.monoFont
                  text: {
                    if (modelData.structural === "added")
                      return qsTr("%1: only in the current project").arg(modelData.title || modelData.uniqueId)

                    if (modelData.structural === "removed")
                      return qsTr("%1: only in the recorded project").arg(modelData.title || modelData.uniqueId)

                    return qsTr("%1: %2 of %3 values changed, %4 missing, %5 extra")
                        .arg(modelData.title || modelData.uniqueId)
                        .arg(modelData.changed || 0)
                        .arg(modelData.compared || 0)
                        .arg(modelData.onlyBaseline || 0)
                        .arg(modelData.onlyCandidate || 0)
                  }
                }
              }

              Label {
                opacity: 0.6
                Layout.fillWidth: true
                visible: root.regressionAffectedCount > 20
                color: Cpp_ThemeManager.colors["text"]
                font: Cpp_Misc_CommonFonts.customUiFont(0.85, false)
                text: qsTr("…and %1 more datasets are affected.")
                        .arg(root.regressionAffectedCount - 20)
              }
            }
          }
        }
      }
    }
  }
}
