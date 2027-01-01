/*
 * Serial Studio
 * https://serial-studio.com/
 *
 * Copyright (C) 2020-2026 Alex Spataru
 *
 * This file is licensed under the Serial Studio Commercial License.
 *
 * For commercial terms, see LICENSES/LicenseRef-SerialStudio-Commercial.txt.
 *
 * SPDX-License-Identifier: LicenseRef-SerialStudio-Commercial
 */

import QtQuick
import QtQuick.Layouts
import QtQuick.Controls

import "../Widgets" as Widgets

Widgets.SmartDialog {
  id: root

  objectName: "driftReportDialog"

  //
  // Window options
  //
  preferredWidth: 860
  preferredHeight: 580
  title: qsTr("Comparison Report")

  //
  // Dialog state
  //
  property var report: ({})
  readonly property var affected: {
    const all = (root.report.datasets || []).filter(function(d) {
      return !!d.structural || (d.changed || 0) > 0
          || (d.onlyBaseline || 0) > 0 || (d.onlyCandidate || 0) > 0
    })
    return all
  }

  //
  // Maps the drift verdict to a plain-language headline
  //
  function headline(verdict) {
    if (verdict === "identical")
      return qsTr("The current project decodes this session exactly like the recorded one.")

    if (verdict === "value-drift")
      return qsTr("The current project produces different values from the same recording.")

    if (verdict === "coverage-drift")
      return qsTr("The current project finds a different number of readings in the recording.")

    if (verdict === "structural-drift")
      return qsTr("The current project has a different set of datasets than the recording.")

    if (verdict === "not_verifiable")
      return qsTr("This session cannot be compared mechanically.")

    return qsTr("The comparison could not be completed.")
  }

  //
  // Formats a capture timestamp (ns since recording start) as m:ss.mmm into the recording
  //
  function friendlyTime(ns) {
    if (ns === undefined || ns === null || ns < 0)
      return "-"

    const totalMs = Math.floor(ns / 1e6)
    const minutes = Math.floor(totalMs / 60000)
    const seconds = Math.floor((totalMs % 60000) / 1000)
    const millis  = totalMs % 1000
    return minutes + ":" + String(seconds).padStart(2, "0") + "."
        + String(millis).padStart(3, "0")
  }

  //
  // Loads a regression report and shows the window
  //
  function openFor(regressionReport) {
    root.report = regressionReport || {}
    root.show()
    root.raise()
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
    wrapMode: Text.WordWrap
    font: Cpp_Misc_CommonFonts.uiFont
    color: Cpp_ThemeManager.colors["placeholder_text"]
  }

  //
  // Main layout
  //
  ColumnLayout {
    spacing: 12
    anchors.margins: 16
    anchors.fill: parent

    //
    // Section 1: verdict, the project compared against and the comparison's notes
    //
    ColumnLayout {
      spacing: 4
      Layout.fillWidth: true

      SectionLabel {
        text: qsTr("Result")
      }

      Card {
        implicitHeight: _resultLayout.implicitHeight + 24

        ColumnLayout {
          id: _resultLayout

          spacing: 6
          anchors.margins: 12
          anchors.fill: parent

          Label {
            wrapMode: Text.Wrap
            Layout.fillWidth: true
            color: Cpp_ThemeManager.colors["text"]
            text: root.headline(root.report.verdict)
            font: Cpp_Misc_CommonFonts.customUiFont(1.15, true)
          }

          Hint {
            wrapMode: Text.NoWrap
            elide: Text.ElideRight
            visible: !!(root.report.candidate || {}).title || !!(root.report.candidate || {}).sha256
            text: qsTr("Compared against: %1").arg(
                    (root.report.candidate || {}).title || qsTr("current project"))
          }

          Repeater {
            model: root.report.notes || []

            delegate: Label {
              text: modelData
              wrapMode: Text.Wrap
              Layout.fillWidth: true
              font: Cpp_Misc_CommonFonts.uiFont
              color: Cpp_ThemeManager.colors["text"]
            }
          }
        }
      }
    }

    //
    // Section 2: per-dataset side-by-side comparison
    //
    ColumnLayout {
      spacing: 4
      Layout.fillWidth: true
      Layout.fillHeight: true

      SectionLabel {
        text: root.affected.length > 0
              ? qsTr("Differences (%1)").arg(root.affected.length)
              : qsTr("Differences")
      }

      Card {
        Layout.fillHeight: true

        Hint {
          width: parent.width - 32
          anchors.centerIn: parent
          visible: root.affected.length === 0
          text: qsTr("No differences to show.")
          horizontalAlignment: Text.AlignHCenter
        }

        ListView {
          id: datasetList

          clip: true
          spacing: 12
          anchors.margins: 12
          model: root.affected
          anchors.fill: parent
          visible: root.affected.length > 0
          boundsBehavior: Flickable.StopAtBounds

          ScrollBar.vertical: ScrollBar {
            policy: ScrollBar.AsNeeded
          }

          delegate: ColumnLayout {
            spacing: 4
            width: datasetList.width - 16

            Label {
              Layout.fillWidth: true
              elide: Text.ElideRight
              color: Cpp_ThemeManager.colors["text"]
              font: Cpp_Misc_CommonFonts.boldUiFont
              text: modelData.title || modelData.uniqueId
            }

            Hint {
              text: {
                if (modelData.structural === "added")
                  return qsTr("Only exists in the current project.")

                if (modelData.structural === "removed")
                  return qsTr("Only exists in the recorded project.")

                return qsTr("%1 of %2 values changed, %3 missing, %4 extra.")
                    .arg(modelData.changed || 0)
                    .arg(modelData.compared || 0)
                    .arg(modelData.onlyBaseline || 0)
                    .arg(modelData.onlyCandidate || 0)
              }
            }

            GridLayout {
              columns: 3
              rowSpacing: 2
              columnSpacing: 24
              Layout.topMargin: 2
              Layout.leftMargin: 12
              Layout.fillWidth: true
              visible: (modelData.divergences || []).length > 0

              SectionLabel {
                text: qsTr("Time")
              }

              SectionLabel {
                text: qsTr("Recorded project")
              }

              SectionLabel {
                text: qsTr("Current project")
              }

              Repeater {
                model: {
                  const rows = []
                  const samples = modelData.divergences || []
                  for (let i = 0; i < samples.length; ++i) {
                    const s      = samples[i]
                    const parse  = s.stage === "parse"
                    rows.push(root.friendlyTime(s.captureTimestampNs))
                    rows.push(parse ? s.baselineRaw : s.baselineFinal)
                    rows.push(parse ? s.candidateRaw : s.candidateFinal)
                  }
                  return rows
                }

                delegate: Label {
                  elide: Text.ElideRight
                  text: String(modelData)
                  Layout.maximumWidth: 300
                  font: Cpp_Misc_CommonFonts.monoFont
                  color: Cpp_ThemeManager.colors["text"]
                }
              }
            }

            Hint {
              Layout.leftMargin: 12
              visible: (modelData.changed || 0) > (modelData.divergences || []).length
                       && (modelData.divergences || []).length > 0
              text: qsTr("...and %1 more changed values.")
                      .arg((modelData.changed || 0) - (modelData.divergences || []).length)
            }

            Rectangle {
              implicitHeight: 1
              Layout.topMargin: 8
              Layout.fillWidth: true
              color: Cpp_ThemeManager.colors["groupbox_border"]
            }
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

      Item {
        Layout.fillWidth: true
      }

      Widgets.IconButton {
        text: qsTr("Close")
        icon.source: "qrc:/icons/buttons/close.svg"
        onClicked: root.close()
      }
    }
  }
}
