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
// Dataset list of the session explorer (spec 0147): show a dataset, give it its own value
// axis, or click its name to put its scale on the plot.
//
Item {
  id: root

  property var model: null
  property int axisUniqueId: -1
  readonly property var datasets: model ? model.datasets : []
  readonly property int shownCount: datasets.filter(d => d.shown).length

  signal axisRequested(int uniqueId)

  function ownAxisOf(uniqueId) {
    const traces = root.model ? root.model.traces : []
    for (let i = 0; i < traces.length; ++i)
      if (traces[i].slot === 0 && traces[i].uniqueId === uniqueId)
        return traces[i].ownAxis

    return false
  }

  ColumnLayout {
    spacing: 4
    anchors.fill: parent

    Label {
      opacity: 0.7
      Layout.fillWidth: true
      elide: Text.ElideRight
      font: Cpp_Misc_CommonFonts.uiFont
      color: Cpp_ThemeManager.colors["text"]
      text: qsTr("%1 of %2 shown (16 at most)").arg(root.shownCount).arg(root.datasets.length)
    }

    ListView {
      id: _list

      clip: true
      spacing: 2
      model: root.datasets
      Layout.fillWidth: true
      Layout.fillHeight: true
      section.property: "group"
      objectName: "sessionExplorer.datasets"
      boundsBehavior: Flickable.StopAtBounds
      ScrollBar.vertical: ScrollBar {}

      section.delegate: Label {
        required property string section

        topPadding: 6
        bottomPadding: 2
        width: ListView.view.width
        elide: Text.ElideRight
        color: Cpp_ThemeManager.colors["text"]
        font: Cpp_Misc_CommonFonts.customUiFont(1.0, true)
        text: section.length > 0 ? section : qsTr("Ungrouped")
      }

      delegate: RowLayout {
        id: _row

        required property var modelData

        spacing: 4
        width: ListView.view.width

        CheckBox {
          checked: _row.modelData.shown
          enabled: _row.modelData.shown || root.shownCount < 16
          objectName: "sessionExplorer.show." + _row.modelData.uniqueId
          onToggled: root.model.setShown(_row.modelData.uniqueId, checked)
        }

        Rectangle {
          radius: 2
          implicitWidth: 10
          implicitHeight: 10
          color: _row.modelData.color
          opacity: _row.modelData.shown ? 1 : 0.25
        }

        Label {
          Layout.fillWidth: true
          elide: Text.ElideRight
          color: Cpp_ThemeManager.colors["text"]
          font: _row.modelData.shown && _row.modelData.uniqueId === root.axisUniqueId
                ? Cpp_Misc_CommonFonts.boldUiFont
                : Cpp_Misc_CommonFonts.uiFont
          text: _row.modelData.units.length > 0
                ? _row.modelData.title + " (" + _row.modelData.units + ")"
                : _row.modelData.title

          TapHandler {
            enabled: _row.modelData.shown
            onTapped: root.axisRequested(_row.modelData.uniqueId)
          }
        }

        CheckBox {
          text: qsTr("Own axis")
          visible: _row.modelData.shown
          checked: root.ownAxisOf(_row.modelData.uniqueId)
          objectName: "sessionExplorer.ownAxis." + _row.modelData.uniqueId
          onToggled: root.model.setOwnAxis(_row.modelData.uniqueId, checked)
        }
      }
    }
  }
}
