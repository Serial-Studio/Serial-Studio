/*
 * Serial Studio
 * https://serial-studio.com/
 *
 * Copyright (C) 2020–2025 Alex Spataru
 *
 * SPDX-License-Identifier: LicenseRef-SerialStudio-Commercial
 */

import QtQuick
import QtGraphs
import QtQuick.Layouts
import QtQuick.Controls

import SerialStudio

import "../Widgets" as Widgets

//
// Session explorer (spec 0147): the whole run of one stored session, zoomable down to samples.
//
Widgets.SmartWindow {
  id: root

  minimumWidth: 960
  minimumHeight: 560
  category: "SessionExplorer"
  objectName: "sessionExplorer"
  title: _model.sessionId < 0
         ? qsTr("Session Explorer")
         : (_model.comparing
            ? qsTr("Session %1 and Session %2").arg(_model.sessionId).arg(_model.comparisonSessionId)
            : qsTr("Session %1").arg(_model.sessionId))

  //
  // The time window on screen, in seconds from the session's first sample. The window is the
  // plot's whole X range: the plot's own zoom stops at 100x, far short of single samples.
  //
  property real viewTo: 1
  property real viewFrom: 0
  property int axisUniqueId: -1
  readonly property var traces: _model.traces
  readonly property real viewSpan: viewTo - viewFrom
  readonly property int exploredSession: _model.sessionId
  readonly property real runFrom: Math.min(0, _model.offset)
  readonly property int comparedSession: _model.comparisonSessionId
  readonly property real runTo: Math.max(_model.duration, runFrom + 0.001)
  readonly property real secondsPerPixel: viewSpan / Math.max(1, _overlay.width)

  //
  // The trace whose scale the value axis shows: the one picked in the list, else the first
  //
  readonly property var axisTrace: {
    for (let i = 0; i < root.traces.length; ++i)
      if (root.traces[i].slot === 0 && root.traces[i].uniqueId === root.axisUniqueId)
        return root.traces[i]

    return root.traces.length > 0 ? root.traces[0] : null
  }

  onViewToChanged: Qt.callLater(root.pushView)
  onViewFromChanged: Qt.callLater(root.pushView)
  onExploredSessionChanged: {
    root.axisUniqueId = -1
    plot.clearAllCursors()
    Qt.callLater(root.showWholeRun)
  }
  onComparedSessionChanged: Qt.callLater(root.showWholeRun)
  onVisibleChanged: {
    if (visible)
      return

    _compareDialog.close()
    _model.closeSession()
  }

  //
  // Opens the explorer on a session of the open session file
  //
  function openFor(sessionId) {
    _model.openSession(Cpp_Sessions_Manager.filePath, sessionId)
    root.displayWindow()
    root.raise()
    root.requestActivate()
  }

  //
  // Opens the explorer if needed, then the dialog that picks the session to lay over it
  //
  function compareFor(sessionId) {
    if (!root.visible || _model.sessionId !== sessionId)
      root.openFor(sessionId)

    _compareDialog.openDialog()
  }

  function showWholeRun() {
    root.viewFrom = root.runFrom
    root.viewTo = root.runTo
  }

  //
  // Zooms the time window by @c factor, keeping the time at @c ratio of its width in place
  //
  function zoomAt(ratio, factor) {
    const whole = root.runTo - root.runFrom
    const span = Math.min(whole, Math.max(1e-4, root.viewSpan * factor))
    const anchor = root.viewFrom + ratio * root.viewSpan
    const from = Math.max(root.runFrom, Math.min(anchor - ratio * span, root.runTo - span))
    root.viewFrom = from
    root.viewTo = from + span
  }

  function panTo(from) {
    const span = root.viewSpan
    const bounded = Math.max(root.runFrom, Math.min(from, root.runTo - span))
    root.viewFrom = bounded
    root.viewTo = bounded + span
  }

  function pushView() {
    if (root.viewTo > root.viewFrom && _overlay.width > 0)
      _model.setView(root.viewFrom, root.viewTo, Math.round(_overlay.width))
  }

  function redrawCurves() {
    for (let i = 0; i < _curves.count; ++i) {
      const curve = _curves.objectAt(i)
      if (curve)
        _model.draw(curve.source, curve.curveIndex)
    }
  }

  //
  // Snaps a moved cursor to a mark within six pixels, then asks for the readouts
  //
  function cursorsMoved() {
    const tolerance = 6 * root.secondsPerPixel
    const a = _model.snapToMark(plot.cursorAX, tolerance)
    const b = _model.snapToMark(plot.cursorBX, tolerance)
    if (plot.cursorAVisible && a !== plot.cursorAX)
      plot.cursorAX = a

    if (plot.cursorBVisible && b !== plot.cursorBX)
      plot.cursorBX = b

    const shown = plot.showCrosshairs
    _model.setCursors(plot.cursorAX, plot.cursorBX,
                      shown && plot.cursorAVisible, shown && plot.cursorBVisible)
  }

  function formatValue(value) {
    return isFinite(value) ? Number(value).toPrecision(7) : "-"
  }

  SessionExplorerModel {
    id: _model

    onRedrawn: Qt.callLater(root.redrawCurves)
  }

  Connections {
    target: Cpp_Sessions_Manager

    function onOpenChanged() {
      if (!Cpp_Sessions_Manager.isOpen)
        root.close()
    }
  }

  CompareSessionDialog {
    id: _compareDialog

    model: _model
  }

  component Cell: Label {
    elide: Text.ElideRight
    Layout.preferredWidth: 104
    horizontalAlignment: Text.AlignRight
    font: Cpp_Misc_CommonFonts.monoFont
    color: Cpp_ThemeManager.colors["text"]
  }

  component HeaderCell: Cell {
    font: Cpp_Misc_CommonFonts.customUiFont(0.75, true)
    color: Cpp_ThemeManager.colors["pane_section_label"]
    Component.onCompleted: font.capitalization = Font.AllUppercase
  }

  component Card: Rectangle {
    radius: 2
    border.width: 1
    Layout.fillWidth: true
    color: Cpp_ThemeManager.colors["groupbox_background"]
    border.color: Cpp_ThemeManager.colors["groupbox_border"]
  }

  Widgets.ThemedPage {
    clip: true
    anchors.fill: parent

    RowLayout {
      spacing: 8
      anchors.margins: 8
      anchors.fill: parent

      SessionExplorerTraces {
        model: _model
        Layout.fillHeight: true
        Layout.preferredWidth: 320
        axisUniqueId: root.axisTrace ? root.axisTrace.uniqueId : -1
        onAxisRequested: (uniqueId) => root.axisUniqueId = uniqueId
      }

      Widgets.Pane {
        Layout.fillWidth: true
        Layout.fillHeight: true
        icon: Cpp_Misc_IconRegistry.icon("panes", "dashboard", 16)
        title: _model.startedAt.length > 0
               ? qsTr("Run Started %1").arg(_model.startedAt)
               : qsTr("Run")

        ColumnLayout {
          spacing: 8
          anchors {
            fill: parent
            topMargin: -8
          }

          //
          // Controls
          //
          Card {
            implicitHeight: _controls.implicitHeight + 16

            RowLayout {
              id: _controls

              spacing: 8
              anchors.margins: 8
              anchors.fill: parent

              Widgets.PushButton {
                enabled: _model.ready
                text: qsTr("Whole Run")
                onClicked: root.showWholeRun()
                objectName: "sessionExplorer.wholeRun"
              }

              Widgets.PushButton {
                id: _cursorsButton

                checkable: true
                text: qsTr("Cursors")
                enabled: _model.ready
                onToggled: root.cursorsMoved()
                objectName: "sessionExplorer.cursors"
              }

              Widgets.PushButton {
                text: qsTr("Zoom to Cursors")
                objectName: "sessionExplorer.zoomToCursors"
                enabled: plot.showCrosshairs && plot.cursorAVisible && plot.cursorBVisible
                         && plot.cursorAX !== plot.cursorBX
                onClicked: {
                  const from = Math.min(plot.cursorAX, plot.cursorBX)
                  root.viewTo = Math.max(plot.cursorAX, plot.cursorBX)
                  root.viewFrom = from
                }
              }

              Widgets.PushButton {
                enabled: _model.ready
                text: qsTr("Compare With…")
                onClicked: _compareDialog.openDialog()
                objectName: "sessionExplorer.compare"
              }

              CheckBox {
                text: qsTr("Difference")
                visible: _model.comparing
                checked: _model.differenceMode
                objectName: "sessionExplorer.difference"
                onToggled: _model.differenceMode = checked
              }

              Item {
                Layout.fillWidth: true
              }

              BusyIndicator {
                implicitWidth: 22
                implicitHeight: 22
                running: _model.busy
                visible: _model.busy
              }

              Label {
                font: Cpp_Misc_CommonFonts.uiFont
                color: Cpp_ThemeManager.colors["placeholder_text"]
                text: qsTr("Scroll to zoom, Shift+scroll to pan")
              }
            }
          }

          //
          // Offset strip: dragging it sideways shifts the other session against the first
          //
          Card {
            implicitHeight: 24
            visible: _model.comparing
            objectName: "sessionExplorer.offsetStrip"

            Label {
              anchors.centerIn: parent
              font: Cpp_Misc_CommonFonts.uiFont
              color: Cpp_ThemeManager.colors["text"]
              text: qsTr("Other session shifted by %1 s. Drag here to move it.")
                    .arg(_model.offset.toFixed(3))
            }

            DragHandler {
              property real startOffset: 0

              target: null
              yAxis.enabled: false
              cursorShape: Qt.SizeHorCursor
              onActiveChanged: {
                if (active)
                  startOffset = _model.offset
              }
              onActiveTranslationChanged: {
                if (active)
                  _model.offset = startOffset + activeTranslation.x * root.secondsPerPixel
              }
            }
          }

          //
          // Plot, with the marks, loss records and wheel zoom laid over its curve area
          //
          Item {
            Layout.fillWidth: true
            Layout.fillHeight: true

            Widgets.PlotWidget {
              id: plot

              xMin: root.viewFrom
              xMax: root.viewTo
              anchors.fill: parent
              xLabel: qsTr("Time from start (s)")
              showCrosshairs: _cursorsButton.checked
              yMin: root.axisTrace ? root.axisTrace.yMin : 0
              yMax: root.axisTrace ? root.axisTrace.yMax : 1
              yLabel: !root.axisTrace
                      ? ""
                      : (root.axisTrace.units.length > 0
                         ? root.axisTrace.title + " (" + root.axisTrace.units + ")"
                         : root.axisTrace.title)

              onCursorAXChanged: root.cursorsMoved()
              onCursorBXChanged: root.cursorsMoved()
              onCursorAVisibleChanged: root.cursorsMoved()
              onCursorBVisibleChanged: root.cursorsMoved()

              //
              // One GPU curve per trace, each against its own value range
              //
              Instantiator {
                id: _curves

                model: _model.traceCount
                onObjectAdded: Qt.callLater(root.redrawCurves)

                delegate: PlotCurve {
                  property int curveIndex: index
                  readonly property var info: root.traces[index]

                  source: LineSeries {}
                  parent: plot.curveLayer
                  xMin: plot.xVisibleMin
                  xMax: plot.xVisibleMax
                  yMin: info ? info.yMin : 0
                  yMax: info ? info.yMax : 1
                  width: parent ? parent.width : 0
                  height: parent ? parent.height : 0
                  color: info ? info.color : "transparent"
                  lineWidth: info && info.slot === 1 ? 1.5 : 2
                }
              }
            }

            //
            // Wheel zoom and pan over the whole plot, ahead of the plot's own 100x wheel zoom;
            // the catcher takes no button, so clicks still place cursors
            //
            Item {
              anchors.fill: parent

              WheelHandler {
                onWheel: (event) => {
                  const sideways = Math.abs(event.angleDelta.x) > Math.abs(event.angleDelta.y)
                  const steps = (sideways ? event.angleDelta.x : event.angleDelta.y) / 120
                  const ratio = (point.position.x - _overlay.x) / Math.max(1, _overlay.width)
                  if (sideways || (event.modifiers & Qt.ShiftModifier))
                    root.panTo(root.viewFrom - steps * 0.1 * root.viewSpan)
                  else
                    root.zoomAt(Math.max(0, Math.min(1, ratio)), Math.pow(1.15, -steps))
                }
              }
            }

            Item {
              id: _overlay

              clip: true
              width: plot.curveLayer.width
              x: plot.x + plot.curveLayer.x
              y: plot.y + plot.curveLayer.y
              height: plot.curveLayer.height
              onWidthChanged: Qt.callLater(root.pushView)

              function pixelOf(seconds) {
                return (seconds - root.viewFrom) / root.viewSpan * _overlay.width
              }

              Repeater {
                model: _model.losses

                delegate: Rectangle {
                  required property var modelData

                  width: 2
                  opacity: 0.7
                  height: _overlay.height
                  x: _overlay.pixelOf(modelData.seconds) - 1
                  color: Cpp_ThemeManager.colors["alarm"]

                  Label {
                    x: 4
                    text: parent.modelData.text
                    anchors.bottom: parent.bottom
                    font: Cpp_Misc_CommonFonts.uiFont
                    color: Cpp_ThemeManager.colors["alarm"]
                  }
                }
              }

              Repeater {
                model: _model.marks

                delegate: Rectangle {
                  required property var modelData

                  width: 1
                  height: _overlay.height
                  x: _overlay.pixelOf(modelData.seconds)
                  color: Cpp_ThemeManager.colors["highlight"]

                  Label {
                    x: 4
                    text: parent.modelData.label
                    font: Cpp_Misc_CommonFonts.uiFont
                    color: Cpp_ThemeManager.colors["highlight"]
                  }
                }
              }

              Repeater {
                model: _model.comparisonMarks

                delegate: Rectangle {
                  required property var modelData

                  width: 1
                  opacity: 0.55
                  height: _overlay.height
                  color: Cpp_ThemeManager.colors["highlight"]
                  x: _overlay.pixelOf(modelData.seconds + _model.offset)

                  Label {
                    x: 4
                    y: 16
                    text: parent.modelData.label
                    font: Cpp_Misc_CommonFonts.uiFont
                    color: Cpp_ThemeManager.colors["highlight"]
                  }
                }
              }
            }

            Label {
              anchors.centerIn: parent
              wrapMode: Text.WordWrap
              width: Math.min(parent.width - 48, 420)
              font: Cpp_Misc_CommonFonts.uiFont
              horizontalAlignment: Text.AlignHCenter
              color: Cpp_ThemeManager.colors["text"]
              visible: text.length > 0 && (!_model.ready || _model.traceCount === 0)
              text: _model.message.length > 0
                    ? _model.message
                    : (_model.ready ? qsTr("Choose a dataset in the list to draw it.") : "")
            }
          }

          //
          // Time scroll bar: the part of the run on screen
          //
          ScrollBar {
            id: _timeBar

            Layout.fillWidth: true
            policy: ScrollBar.AlwaysOn
            orientation: Qt.Horizontal
            objectName: "sessionExplorer.timeBar"
            size: root.viewSpan / (root.runTo - root.runFrom)
            onPositionChanged: {
              if (pressed)
                root.panTo(root.runFrom + position * (root.runTo - root.runFrom))
            }

            Binding {
              target: _timeBar
              property: "position"
              when: !_timeBar.pressed
              restoreMode: Binding.RestoreNone
              value: (root.viewFrom - root.runFrom) / (root.runTo - root.runFrom)
            }
          }

          Label {
            Layout.fillWidth: true
            wrapMode: Text.WordWrap
            font: Cpp_Misc_CommonFonts.uiFont
            color: Cpp_ThemeManager.colors["alarm"]
            text: _model.message
            visible: _model.ready && _model.message.length > 0
          }

          //
          // Cursor readouts: exact statistics of the samples between the two cursors
          //
          Card {
            implicitHeight: _readouts.implicitHeight + 16
            visible: plot.showCrosshairs && _model.readouts.length > 0

            ColumnLayout {
              id: _readouts

              spacing: 2
              anchors.margins: 8
              anchors.fill: parent

              RowLayout {
                spacing: 8
                Layout.fillWidth: true

                Label {
                  Layout.fillWidth: true
                  elide: Text.ElideRight
                  font: Cpp_Misc_CommonFonts.boldUiFont
                  color: Cpp_ThemeManager.colors["text"]
                  text: plot.cursorAVisible && plot.cursorBVisible
                        ? qsTr("Between cursors: %1 s")
                          .arg((plot.cursorBX - plot.cursorAX).toFixed(6))
                        : qsTr("Click the plot to place a cursor")
                }

                HeaderCell { text: qsTr("At A") }
                HeaderCell { text: qsTr("At B") }
                HeaderCell { text: qsTr("B - A") }
                HeaderCell { text: qsTr("Minimum") }
                HeaderCell { text: qsTr("Maximum") }
                HeaderCell { text: qsTr("Mean") }
                HeaderCell { text: qsTr("Samples") }
                HeaderCell { text: qsTr("Mean - other"); visible: _model.comparing }
              }

              Repeater {
                model: _model.readouts

                delegate: RowLayout {
                  id: _readout

                  required property var modelData

                  spacing: 8
                  Layout.fillWidth: true

                  Rectangle {
                    radius: 2
                    implicitWidth: 10
                    implicitHeight: 10
                    color: _readout.modelData.color
                  }

                  Label {
                    Layout.fillWidth: true
                    elide: Text.ElideRight
                    font: Cpp_Misc_CommonFonts.uiFont
                    color: Cpp_ThemeManager.colors["text"]
                    text: _readout.modelData.units.length > 0
                          ? _readout.modelData.title + " (" + _readout.modelData.units + ")"
                          : _readout.modelData.title
                  }

                  Cell { text: root.formatValue(_readout.modelData.valueA) }
                  Cell { text: root.formatValue(_readout.modelData.valueB) }
                  Cell { text: root.formatValue(_readout.modelData.delta) }
                  Cell { text: root.formatValue(_readout.modelData.min) }
                  Cell { text: root.formatValue(_readout.modelData.max) }
                  Cell { text: root.formatValue(_readout.modelData.mean) }
                  Cell { text: _readout.modelData.count }
                  Cell {
                    visible: _model.comparing
                    text: root.formatValue(_readout.modelData.meanDifference)
                  }
                }
              }
            }
          }
        }
      }
    }
  }
}
