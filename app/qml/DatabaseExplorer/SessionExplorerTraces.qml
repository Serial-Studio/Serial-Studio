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
Widgets.Pane {
  id: root

  title: qsTr("Datasets")
  icon: Cpp_Misc_IconRegistry.icon("panes", "details", 16)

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
    spacing: 6
    anchors {
      fill: parent
      topMargin: -8
    }

    Label {
      Layout.fillWidth: true
      wrapMode: Text.WordWrap
      font: Cpp_Misc_CommonFonts.uiFont
      color: Cpp_ThemeManager.colors["placeholder_text"]
      text: qsTr("Check a dataset to draw it, up to 16 at once. Click a drawn dataset's "
               + "name to put its scale on the value axis.")
    }

    Rectangle {
      radius: 2
      border.width: 1
      Layout.fillWidth: true
      Layout.fillHeight: true
      color: Cpp_ThemeManager.colors["groupbox_background"]
      border.color: Cpp_ThemeManager.colors["groupbox_border"]

      ListView {
        id: _list

        clip: true
        spacing: 0
        model: root.datasets
        anchors.margins: 8
        anchors.fill: parent
        section.property: "group"
        objectName: "sessionExplorer.datasets"
        boundsBehavior: Flickable.StopAtBounds
        ScrollBar.vertical: ScrollBar {}

        section.delegate: Label {
          required property string section

          topPadding: 8
          bottomPadding: 4
          elide: Text.ElideRight
          width: ListView.view.width
          font: Cpp_Misc_CommonFonts.customUiFont(0.75, true)
          color: Cpp_ThemeManager.colors["pane_section_label"]
          text: section.length > 0 ? section : qsTr("Ungrouped")
          Component.onCompleted: font.capitalization = Font.AllUppercase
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
            font: Cpp_Misc_CommonFonts.uiFont
            checked: root.ownAxisOf(_row.modelData.uniqueId)
            objectName: "sessionExplorer.ownAxis." + _row.modelData.uniqueId
            onToggled: root.model.setOwnAxis(_row.modelData.uniqueId, checked)
          }
        }
      }
    }

    Label {
      Layout.fillWidth: true
      elide: Text.ElideRight
      font: Cpp_Misc_CommonFonts.uiFont
      color: Cpp_ThemeManager.colors["placeholder_text"]
      text: qsTr("%1 of %2 shown").arg(root.shownCount).arg(root.datasets.length)
    }
  }
}
