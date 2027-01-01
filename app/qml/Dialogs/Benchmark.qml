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
import QtQuick.Controls.impl

import "../Widgets" as Widgets

Widgets.SmartDialog {
  id: root

  objectName: "benchmark"

  title: qsTr("Benchmark")

  //
  // Fixed width; the height follows the layout
  //
  preferredWidth: 560
  preferredHeight: layout.implicitHeight

  //
  // Selected workload (indices into the runner's option lists)
  //
  property int framesIndex: 1
  property int secondsIndex: 1

  //
  // Selected sections + variants. Defaults run only the data pipeline + parsers, which is
  // the cheapest meaningful sweep; export and dashboard are opt-in.
  //
  property bool runMixed: true
  property bool runNumeric: true
  property bool runParsers: true
  property bool runDashboard: false
  property bool runDataExport: false

  readonly property var results: runner.results
  readonly property bool running: runner.running
  readonly property var runner: Cpp_Benchmark_Runner
  readonly property bool rtl: Cpp_Misc_Translator.rtl
  readonly property bool playerOpen: runner.playerOpen
  readonly property bool deviceConnected: runner.deviceConnected

  //
  // A run needs at least one section and at least one variant; otherwise the schedule is empty.
  //
  readonly property bool configValid: (runParsers || runDataExport || runDashboard)
                                      && (runNumeric || runMixed)

  //
  // Reset the results table when the dialog is dismissed (same as the Clear button)
  //
  onVisibleChanged: {
    if (!visible)
      runner.clearResults()
  }

  //
  // Number formatting helpers for the results table
  //
  function fmtInt(value) {
    return root.runner.formatCount(value)
  }

  function fmtFps(value) {
    return qsTr("%1 frames/s").arg(root.runner.formatCount(value))
  }

  function fmtSeconds(value) {
    return qsTr("%1 s").arg(Number(value).toLocaleString(Qt.locale(), 'f', 2))
  }

  function resultText(row) {
    if (!row.gated)
      return qsTr("n/a")

    return row.passed ? qsTr("Pass") : qsTr("Fail")
  }

  function resultColor(row) {
    if (!row.gated)
      return Cpp_ThemeManager.colors["text"]

    return row.passed ? Cpp_ThemeManager.colors["alarm_ok"]
                      : Cpp_ThemeManager.colors["error"]
  }

  dialogContent: Item {
    implicitWidth: root.preferredWidth
    implicitHeight: layout.implicitHeight

    ColumnLayout {
      id: layout

      spacing: 12
      anchors.fill: parent

      //
      // Title block: Apple HIG "Title / Subtitle" pairing
      //
      Label {
        Layout.fillWidth: true
        text: qsTr("Hotpath Benchmark")
        color: Cpp_ThemeManager.colors["text"]
        font: Cpp_Misc_CommonFonts.customUiFont(1.6, true)
      }

      Label {
        opacity: 0.8
        Layout.fillWidth: true
        wrapMode: Text.WordWrap
        color: Cpp_ThemeManager.colors["text"]
        text: qsTr("Measures how fast this computer can extract, parse, and visualize " +
                   "frames through Serial Studio's data pipeline.")
      }

      //
      // Status callout: idle it warns that the run blocks the main thread; running it swaps to
      // a spinner + phase label + progress bar. Same box, so the dialog footprint never shifts.
      //
      Rectangle {
        radius: 8
        border.width: 1
        Layout.fillWidth: true
        implicitHeight: calloutStack.implicitHeight + 20
        color: Cpp_ThemeManager.colors["groupbox_background"]
        border.color: Cpp_ThemeManager.colors["groupbox_border"]

        Item {
          id: calloutStack

          anchors.margins: 10
          anchors.fill: parent
          implicitHeight: Math.max(warningLayout.implicitHeight, runningLayout.implicitHeight)

          RowLayout {
            id: warningLayout

            spacing: 12
            anchors.fill: parent
            visible: !root.running

            Image {
              Layout.preferredWidth: 48
              Layout.preferredHeight: 48
              sourceSize: Qt.size(48, 48)
              Layout.alignment: Qt.AlignVCenter
              source: Cpp_Misc_IconRegistry.icon("notifications", "warning", 48)
            }

            ColumnLayout {
              spacing: 2
              Layout.fillWidth: true

              Label {
                Layout.fillWidth: true
                text: qsTr("The interface will freeze while running")
                color: Cpp_ThemeManager.colors["text"]
                font: Cpp_Misc_CommonFonts.customUiFont(1, true)
              }

              Label {
                opacity: 0.8
                Layout.fillWidth: true
                wrapMode: Text.WordWrap
                color: Cpp_ThemeManager.colors["text"]
                font: Cpp_Misc_CommonFonts.uiFont
                text: qsTr("The window stops responding while the benchmark runs. Your project "
                           + "reloads automatically when it finishes.")
              }
            }
          }

          RowLayout {
            id: runningLayout

            spacing: 12
            anchors.fill: parent
            visible: root.running

            BusyIndicator {
              running: root.running
              Layout.preferredWidth: 48
              Layout.preferredHeight: 48
              Layout.alignment: Qt.AlignVCenter
            }

            ColumnLayout {
              spacing: 6
              Layout.fillWidth: true
              Layout.alignment: Qt.AlignVCenter

              Label {
                Layout.fillWidth: true
                color: Cpp_ThemeManager.colors["text"]
                font: Cpp_Misc_CommonFonts.customUiFont(1, true)
                text: root.runner.currentPhase.length > 0
                      ? qsTr("Running %1…").arg(root.runner.currentPhase)
                      : qsTr("Preparing…")
              }

              ProgressBar {
                to: 1
                from: 0
                Layout.fillWidth: true
                value: root.runner.progress
              }
            }
          }
        }
      }

      //
      // Run options: workload, stages and data kinds in one card
      //
      GroupBox {
        Layout.fillWidth: true

        ColumnLayout {
          spacing: 12
          anchors.fill: parent

          //
          // Workload selectors
          //
          GridLayout {
            columns: 2
            rowSpacing: 8
            columnSpacing: 12
            Layout.fillWidth: true

            Label {
              text: qsTr("Frames per phase")
              color: Cpp_ThemeManager.colors["text"]
              font: Cpp_Misc_CommonFonts.uiFont
            }

            Widgets.Combo {
              objectName: "benchmark.frames"

              Layout.fillWidth: true
              enabled: !root.running
              currentIndex: root.framesIndex
              model: root.runner.frameOptions
              onActivated: {
                root.framesIndex = currentIndex
              }
            }

            Label {
              text: qsTr("Minimum duration")
              color: Cpp_ThemeManager.colors["text"]
              font: Cpp_Misc_CommonFonts.uiFont
            }

            Widgets.Combo {
              objectName: "benchmark.seconds"

              Layout.fillWidth: true
              enabled: !root.running
              currentIndex: root.secondsIndex
              model: root.runner.secondsOptions
              onActivated: {
                root.secondsIndex = currentIndex
              }
            }
          }

          //
          // What to run: section + variant selection. The data pipeline always runs and is not
          // shown as a toggle.
          //
          RowLayout {
            spacing: 24
            Layout.fillWidth: true

            ColumnLayout {
              spacing: 6
              Layout.fillWidth: true
              Layout.alignment: Qt.AlignTop

              Label {
                text: qsTr("Stages")
                color: Cpp_ThemeManager.colors["pane_section_label"]
                font: Cpp_Misc_CommonFonts.customUiFont(0.75, true)
                Component.onCompleted: font.capitalization = Font.AllUppercase
              }

              CheckBox {
                objectName: "benchmark.parsers"

                padding: 0
                text: qsTr("Parsers")
                enabled: !root.running
                checked: root.runParsers
                onToggled: {
                  root.runParsers = checked
                  Cpp_UI_Alarms.playEvent("toggle")
                }
              }

              CheckBox {
                objectName: "benchmark.dataExport"

                padding: 0
                enabled: !root.running
                text: qsTr("Data export")
                checked: root.runDataExport
                onToggled: {
                  root.runDataExport = checked
                  Cpp_UI_Alarms.playEvent("toggle")
                }
              }

              CheckBox {
                objectName: "benchmark.dashboard"

                padding: 0
                enabled: !root.running
                text: qsTr("Dashboard")
                checked: root.runDashboard
                onToggled: {
                  root.runDashboard = checked
                  Cpp_UI_Alarms.playEvent("toggle")
                }
              }
            }

            ColumnLayout {
              spacing: 6
              Layout.fillWidth: true
              Layout.alignment: Qt.AlignTop

              Label {
                text: qsTr("Data")
                color: Cpp_ThemeManager.colors["pane_section_label"]
                font: Cpp_Misc_CommonFonts.customUiFont(0.75, true)
                Component.onCompleted: font.capitalization = Font.AllUppercase
              }

              CheckBox {
                objectName: "benchmark.numeric"

                padding: 0
                enabled: !root.running
                checked: root.runNumeric
                text: qsTr("Numeric only")
                onToggled: {
                  root.runNumeric = checked
                  Cpp_UI_Alarms.playEvent("toggle")
                }
              }

              CheckBox {
                objectName: "benchmark.mixed"

                padding: 0
                enabled: !root.running
                checked: root.runMixed
                text: qsTr("Mixed (numeric + text)")
                onToggled: {
                  root.runMixed = checked
                  Cpp_UI_Alarms.playEvent("toggle")
                }
              }
            }
          }
        }
      }

      //
      // Inline hint when the current selection runs nothing beyond the pipeline
      //
      Label {
        opacity: 0.8
        Layout.fillWidth: true
        wrapMode: Text.WordWrap
        visible: !root.configValid && !root.running
        color: Cpp_ThemeManager.colors["error"]
        font: Cpp_Misc_CommonFonts.uiFont
        text: qsTr("Select at least one stage and one data type to run a benchmark.")
      }

      //
      // The benchmark drives the parse pipeline itself, so any other frame producer (a live device,
      // a replayed recording) would both distort the numbers and feed a pipeline the run owns
      //
      Label {
        opacity: 0.8
        Layout.fillWidth: true
        wrapMode: Text.WordWrap
        color: Cpp_ThemeManager.colors["error"]
        font: Cpp_Misc_CommonFonts.uiFont
        visible: (root.deviceConnected || root.playerOpen) && !root.running
        text: root.deviceConnected ? qsTr("Disconnect the active device before running a benchmark.")
                                   : qsTr("Close the open recording before running a benchmark.")
      }

      //
      // Results table. The body is a fixed-height scroll area so the window keeps a stable
      // size as rows stream in, instead of growing one row at a time.
      //
      Rectangle {
        radius: 8
        border.width: 1
        Layout.fillWidth: true
        implicitHeight: 260
        color: Cpp_ThemeManager.colors["groupbox_background"]
        border.color: Cpp_ThemeManager.colors["groupbox_border"]

        ColumnLayout {
          spacing: 0
          anchors.margins: 1
          anchors.fill: parent

          //
          // Header row
          //
          RowLayout {
            spacing: 0
            Layout.fillWidth: true

            Label {
              topPadding: 8
              bottomPadding: 8
              text: qsTr("Pipeline")
              Layout.fillWidth: true
              leftPadding: root.rtl ? 0 : 10
              rightPadding: root.rtl ? 10 : 0
              color: Cpp_ThemeManager.colors["text"]
              font: Cpp_Misc_CommonFonts.customUiFont(0.9, true)
              horizontalAlignment: root.rtl ? Text.AlignRight : Text.AlignLeft
            }

            Label {
              topPadding: 8
              bottomPadding: 8
              text: qsTr("Throughput")
              Layout.preferredWidth: 150
              leftPadding: root.rtl ? 10 : 0
              rightPadding: root.rtl ? 0 : 10
              color: Cpp_ThemeManager.colors["text"]
              font: Cpp_Misc_CommonFonts.customUiFont(0.9, true)
              horizontalAlignment: root.rtl ? Text.AlignLeft : Text.AlignRight
            }

            Label {
              topPadding: 8
              bottomPadding: 8
              text: qsTr("Time")
              Layout.preferredWidth: 70
              leftPadding: root.rtl ? 10 : 0
              rightPadding: root.rtl ? 0 : 10
              color: Cpp_ThemeManager.colors["text"]
              font: Cpp_Misc_CommonFonts.customUiFont(0.9, true)
              horizontalAlignment: root.rtl ? Text.AlignLeft : Text.AlignRight
            }

            Label {
              topPadding: 8
              bottomPadding: 8
              text: qsTr("Result")
              Layout.preferredWidth: 60
              leftPadding: root.rtl ? 10 : 0
              rightPadding: root.rtl ? 0 : 10
              color: Cpp_ThemeManager.colors["text"]
              font: Cpp_Misc_CommonFonts.customUiFont(0.9, true)
              horizontalAlignment: root.rtl ? Text.AlignLeft : Text.AlignRight
            }
          }

          Rectangle {
            Layout.fillWidth: true
            implicitHeight: 1
            color: Cpp_ThemeManager.colors["groupbox_border"]
          }

          //
          // Scrollable body: one row per completed phase, or a centered placeholder when empty
          //
          Item {
            Layout.fillWidth: true
            Layout.fillHeight: true

            ScrollView {
              clip: true
              anchors.fill: parent
              contentWidth: availableWidth
              visible: root.results.length > 0
              ScrollBar.horizontal.policy: ScrollBar.AlwaysOff

              ListView {
                model: root.results
                boundsBehavior: Flickable.StopAtBounds

                //
                // Keep the newest row in view as phases stream in
                //
                onCountChanged: positionViewAtEnd()

                delegate: RowLayout {
                  id: resultRow

                  width: ListView.view.width
                  required property var modelData

                  spacing: 0

                  Label {
                    Layout.fillWidth: true
                    topPadding: 6
                    bottomPadding: 6
                    elide: Text.ElideRight
                    leftPadding: root.rtl ? 0 : 10
                    rightPadding: root.rtl ? 10 : 0
                    text: resultRow.modelData.label
                    color: Cpp_ThemeManager.colors["text"]
                    horizontalAlignment: root.rtl ? Text.AlignRight : Text.AlignLeft
                  }

                  Label {
                    topPadding: 6
                    bottomPadding: 6
                    Layout.preferredWidth: 150
                    leftPadding: root.rtl ? 10 : 0
                    rightPadding: root.rtl ? 0 : 10
                    color: Cpp_ThemeManager.colors["text"]
                    text: root.fmtFps(resultRow.modelData.fps)
                    font: Cpp_Misc_CommonFonts.customMonoFont(0.9, false)
                    horizontalAlignment: root.rtl ? Text.AlignLeft : Text.AlignRight
                  }

                  Label {
                    topPadding: 6
                    bottomPadding: 6
                    Layout.preferredWidth: 70
                    leftPadding: root.rtl ? 10 : 0
                    rightPadding: root.rtl ? 0 : 10
                    color: Cpp_ThemeManager.colors["text"]
                    text: root.fmtSeconds(resultRow.modelData.seconds)
                    font: Cpp_Misc_CommonFonts.customMonoFont(0.9, false)
                    horizontalAlignment: root.rtl ? Text.AlignLeft : Text.AlignRight
                  }

                  Label {
                    topPadding: 6
                    bottomPadding: 6
                    Layout.preferredWidth: 60
                    leftPadding: root.rtl ? 10 : 0
                    rightPadding: root.rtl ? 0 : 10
                    text: root.resultText(resultRow.modelData)
                    color: root.resultColor(resultRow.modelData)
                    font: Cpp_Misc_CommonFonts.customUiFont(0.9, true)
                    horizontalAlignment: root.rtl ? Text.AlignLeft : Text.AlignRight
                  }
                }
              }
            }

            Label {
              anchors.centerIn: parent
              visible: root.results.length === 0
              text: qsTr("Run a test to see results")
              color: Cpp_ThemeManager.colors["placeholder_text"]
              font: Cpp_Misc_CommonFonts.customUiFont(1, false)
              horizontalAlignment: Text.AlignHCenter
            }
          }
        }
      }

      //
      // Peak process memory reached during the run
      //
      Label {
        Layout.fillWidth: true
        visible: root.runner.peakMemory.length > 0
        color: Cpp_ThemeManager.colors["text"]
        font: Cpp_Misc_CommonFonts.customUiFont(0.9, true)
        text: qsTr("Peak memory: %1").arg(root.runner.peakMemory)
        horizontalAlignment: root.rtl ? Text.AlignRight : Text.AlignLeft
      }

      //
      // Footnote: the gated targets
      //
      Label {
        opacity: 0.7
        Layout.fillWidth: true
        wrapMode: Text.WordWrap
        color: Cpp_ThemeManager.colors["text"]
        font: Cpp_Misc_CommonFonts.customUiFont(0.9, false)
        text: qsTr("A stage passes when it keeps up with the speed a fast device needs: about a "
                   + "million frames per second for the data pipeline and the built-in parsers, "
                   + "down to 64 thousand for JavaScript with mixed data. The export and dashboard "
                   + "rows are for information only.")
      }

      //
      // Buttons: Apple HIG order (secondary left, primary at far right)
      //
      RowLayout {
        spacing: 8
        Layout.topMargin: 8
        Layout.fillWidth: true

        Widgets.IconButton {
          objectName: "benchmark.copy"

          text: qsTr("Copy")
          onClicked: root.runner.copyResults()
          icon.source: "qrc:/icons/buttons/copy.svg"
          enabled: !root.running && root.results.length > 0
        }

        Widgets.IconButton {
          objectName: "benchmark.clear"

          text: qsTr("Clear")
          onClicked: root.runner.clearResults()
          icon.source: "qrc:/icons/buttons/clear.svg"
          enabled: !root.running && root.results.length > 0
        }

        Item { Layout.fillWidth: true }

        Widgets.IconButton {
          objectName: "benchmark.close"

          text: qsTr("Close")
          enabled: !root.running
          onClicked: root.close()
          icon.source: "qrc:/icons/buttons/close.svg"
        }

        Widgets.IconButton {
          objectName: "benchmark.run"

          rightPadding: 8
          highlighted: true
          icon.source: "qrc:/icons/buttons/apply.svg"
          text: root.running ? qsTr("Running…") : qsTr("Run Benchmark")
          enabled: !root.running && root.configValid && !root.deviceConnected && !root.playerOpen
          onClicked: root.runner.start(root.framesIndex, root.secondsIndex,
                                       root.runParsers, root.runDataExport, root.runDashboard,
                                       root.runNumeric, root.runMixed)
        }
      }
    }
  }
}
