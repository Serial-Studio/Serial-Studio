/*
 * Serial Studio
 * https://serial-studio.com/
 *
 * Copyright (C) 2020–2025 Alex Spataru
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

import "../Widgets" as Widgets

Widgets.SmartDialog {
  id: root

  objectName: "axisRangeDialog"

  //
  // Custom properties
  //
  property real customXMin: 0
  property real customXMax: 0
  property real customYMin: 0
  property real customYMax: 0
  property var dataModel: null
  property var plotWidget: null
  property bool timeAxis: false
  property bool hasCustomRanges: false

  //
  // Log-axis handling: the plot widget's world coordinates are log10 units on a log
  // axis, so the dialog converts to true values for display and back on commit
  //
  readonly property bool logX: plotWidget !== null && plotWidget.logX === true
  readonly property bool logY: plotWidget !== null && plotWidget.logY === true

  function toDisplayValue(worldValue, log) {
    return log ? Math.pow(10, worldValue) : worldValue
  }

  function toWorldValue(displayValue, log) {
    return log ? Math.log10(Math.max(displayValue, 1e-12)) : displayValue
  }

  function formatValue(worldValue, log) {
    if (log)
      return formatDecimal(Number(toDisplayValue(worldValue, log).toPrecision(6)).toString())

    return formatDecimal(worldValue.toFixed(4))
  }

  //
  // Parse and format decimals the way the locale-aware validators read them; NaN on bad input
  //
  function parseDecimal(text) {
    try {
      return Number.fromLocaleString(Qt.locale(), text)
    } catch (e) {
      return NaN
    }
  }

  function formatDecimal(text) {
    return text.replace(".", Qt.locale().decimalPoint)
  }

  //
  // Window properties
  //
  staysOnTop: true
  title: qsTr("Axis Range Configuration")

  //
  // Fixed width; the height follows the layout
  //
  preferredWidth: 360
  preferredHeight: layout.implicitHeight

  //
  // Display the dialog & load information from data model pointer
  //
  function openDialog(plot, model) {
    root.plotWidget = plot
    root.dataModel = model
    root.timeAxis = (model !== null && model.timeAxis === true)

    if (plot) {
      customXMin = plot.xMin
      customXMax = plot.xMax
      customYMin = plot.yMin
      customYMax = plot.yMax

      updateFields()
    }

    root.show()
    root.raise()
  }

  //
  // Update UI values based on plot widget data
  //
  function updateFields() {
    if (plotWidget) {
      if (!root.timeAxis) {
        xMinField.text = formatValue(plotWidget.xMin, root.logX)
        xMaxField.text = formatValue(plotWidget.xMax, root.logX)
      }

      yMinField.text = formatValue(plotWidget.yMin, root.logY)
      yMaxField.text = formatValue(plotWidget.yMax, root.logY)
    }
  }

  //
  // Apply the changes to the plot widget
  //
  function applyChanges() {
    if (!plotWidget)
      return

    if (!root.timeAxis) {
      const newXMin = toWorldValue(parseDecimal(xMinField.text), root.logX)
      const newXMax = toWorldValue(parseDecimal(xMaxField.text), root.logX)
      if (!isNaN(newXMin) && !isNaN(newXMax) && newXMin < newXMax) {
        plotWidget.xMin = newXMin
        plotWidget.xMax = newXMax
        customXMin = newXMin
        customXMax = newXMax
        hasCustomRanges = true
      } else {
        if (!xMinField.activeFocus)
          xMinField.text = formatValue(plotWidget.xMin, root.logX)

        if (!xMaxField.activeFocus)
          xMaxField.text = formatValue(plotWidget.xMax, root.logX)
      }
    }

    const newYMin = toWorldValue(parseDecimal(yMinField.text), root.logY)
    const newYMax = toWorldValue(parseDecimal(yMaxField.text), root.logY)
    if (!isNaN(newYMin) && !isNaN(newYMax) && newYMin < newYMax) {
      plotWidget.yMin = newYMin
      plotWidget.yMax = newYMax
      customYMin = newYMin
      customYMax = newYMax
      hasCustomRanges = true
    } else {
      if (!yMinField.activeFocus)
        yMinField.text = formatValue(plotWidget.yMin, root.logY)

      if (!yMaxField.activeFocus)
        yMaxField.text = formatValue(plotWidget.yMax, root.logY)
    }
  }

  //
  // Reset the plot widget configuration to initial state
  //
  function resetToAuto() {
    if (!plotWidget || !dataModel)
      return

    if (!root.timeAxis) {
      plotWidget.xMin = Qt.binding(function() { return dataModel ? dataModel.minX : 0 })
      plotWidget.xMax = Qt.binding(function() { return dataModel ? dataModel.maxX : 0 })
    }

    plotWidget.yMin = Qt.binding(function() { return dataModel ? dataModel.minY : 0 })
    plotWidget.yMax = Qt.binding(function() { return dataModel ? dataModel.maxY : 0 })

    hasCustomRanges = false
    updateFields()
  }

  //
  // Dialog controls
  //
  dialogContent: Item {
    implicitWidth: root.preferredWidth
    implicitHeight: layout.implicitHeight

    ColumnLayout {
      id: layout

      spacing: 12
      anchors.fill: parent

      Label {
        Layout.fillWidth: true
        wrapMode: Text.WordWrap
        color: Cpp_ThemeManager.colors["placeholder_text"]
        text: qsTr("Configure the visible range for the plot axes. Values update in real-time as you type.")
      }

      GroupBox {
        title: qsTr("X Axis")
        Layout.fillWidth: true
        visible: !root.timeAxis

        GridLayout {
          columns: 2
          rowSpacing: 8
          columnSpacing: 12
          anchors.fill: parent

          Label {
            text: qsTr("Minimum")
            color: Cpp_ThemeManager.colors["text"]
          }

          Widgets.LineField {
            id: xMinField

            objectName: "axisRangeDialog.xMin"

            selectByMouse: true
            Layout.fillWidth: true
            validator: DoubleValidator {}
            font: Cpp_Misc_CommonFonts.monoFont
            placeholderText: qsTr("Enter min value")
            onTextChanged: {
              if (activeFocus && acceptableInput) {
                Qt.callLater(root.applyChanges)
              }
            }
          }

          Label {
            text: qsTr("Maximum")
            color: Cpp_ThemeManager.colors["text"]
          }

          Widgets.LineField {
            id: xMaxField

            objectName: "axisRangeDialog.xMax"

            selectByMouse: true
            Layout.fillWidth: true
            validator: DoubleValidator {}
            font: Cpp_Misc_CommonFonts.monoFont
            placeholderText: qsTr("Enter max value")
            onTextChanged: {
              if (activeFocus && acceptableInput) {
                Qt.callLater(root.applyChanges)
              }
            }
          }
        }
      }

      GroupBox {
        title: qsTr("Y Axis")
        Layout.fillWidth: true

        GridLayout {
          columns: 2
          rowSpacing: 8
          columnSpacing: 12
          anchors.fill: parent

          Label {
            text: qsTr("Minimum")
            color: Cpp_ThemeManager.colors["text"]
          }

          Widgets.LineField {
            id: yMinField

            objectName: "axisRangeDialog.yMin"

            selectByMouse: true
            Layout.fillWidth: true
            validator: DoubleValidator {}
            font: Cpp_Misc_CommonFonts.monoFont
            placeholderText: qsTr("Enter min value")
            onTextChanged: {
              if (activeFocus && acceptableInput) {
                Qt.callLater(root.applyChanges)
              }
            }
          }

          Label {
            text: qsTr("Maximum")
            color: Cpp_ThemeManager.colors["text"]
          }

          Widgets.LineField {
            id: yMaxField

            objectName: "axisRangeDialog.yMax"

            selectByMouse: true
            Layout.fillWidth: true
            validator: DoubleValidator {}
            font: Cpp_Misc_CommonFonts.monoFont
            placeholderText: qsTr("Enter max value")
            onTextChanged: {
              if (activeFocus && acceptableInput) {
                Qt.callLater(root.applyChanges)
              }
            }
          }
        }
      }

      RowLayout {
        spacing: 8
        Layout.topMargin: 8
        Layout.fillWidth: true

        Widgets.IconButton {
          objectName: "axisRangeDialog.reset"

          text: qsTr("Reset")
          onClicked: root.resetToAuto()
          icon.source: "qrc:/icons/buttons/refresh.svg"
        }

        Item {
          Layout.fillWidth: true
        }

        Widgets.IconButton {
          objectName: "axisRangeDialog.close"

          text: qsTr("Close")
          onClicked: root.close()
          icon.source: "qrc:/icons/buttons/close.svg"
        }
      }
    }
  }
}
