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

import SerialStudio

import "../Views" as Views
import "../../Widgets" as Widgets

Widgets.SmartDialog {
  id: root

  defaultButton: _defaultButton

  objectName: "datasetFilterEditor"

  fixedSize: false
  preferredWidth: layout.implicitWidth
  preferredHeight: layout.implicitHeight
  title: root.datasetTitle.length > 0 ? qsTr("Filter: %1").arg(root.datasetTitle)
                                      : qsTr("Filter")

  //
  // Dataset the dialog was opened for. Populated by showDialog().
  //
  property int groupId: -1
  property int datasetId: -1
  property string datasetTitle: ""

  //
  // C++ bridge: filter catalog, parameter form of the selected filter, help page, verdict
  //
  DatasetFilterModel {
    id: filterModel
  }

  //
  // Public API
  //
  function showDialog(gId, dId, title, filter, params) {
    root.groupId      = gId
    root.datasetId    = dId
    root.datasetTitle = title
    filterModel.load(filter, params)
    root.show()
    root.raise()
    root.requestActivate()
  }

  //
  // Writes the working copy to the dataset; the editor refuses without an entitlement and
  // offers the trial, in which case the dialog stays open.
  //
  function apply() {
    if (Cpp_JSON_ProjectEditor.commitFilter(root.groupId, root.datasetId,
                                            filterModel.filterId, filterModel.params))
      root.close()
  }

  dialogContent: ColumnLayout {
    id: layout

    spacing: 12
    anchors.centerIn: parent
    Layout.minimumWidth: 880

    //
    // What a filter is, in one paragraph
    //
    Label {
      Layout.fillWidth: true
      wrapMode: Text.WordWrap
      Layout.maximumWidth: 880
      font: Cpp_Misc_CommonFonts.uiFont
      color: Cpp_ThemeManager.colors["text"]
      text: qsTr("A filter cleans up this dataset's value after its transform runs, so the "
                 + "dashboard, the alarms and the exports all see the filtered value. Pick one "
                 + "on the left and set it up on the right. Frequencies are in hertz: Serial "
                 + "Studio measures how fast the value arrives and tunes the filter to match.")
    }

    RowLayout {
      spacing: 12
      Layout.fillWidth: true

      //
      // Catalog, grouped by family
      //
      ColumnLayout {
        spacing: 4
        Layout.fillHeight: true
        Layout.minimumWidth: 240
        Layout.maximumWidth: 240

        Label {
          text: qsTr("Filters")
          font: Cpp_Misc_CommonFonts.customUiFont(0.75, true)
          color: Cpp_ThemeManager.colors["pane_section_label"]
          Component.onCompleted: font.capitalization = Font.AllUppercase
        }

        Rectangle {
          radius: 8
          border.width: 1
          Layout.fillWidth: true
          Layout.fillHeight: true
          Layout.minimumHeight: 460
          color: Cpp_ThemeManager.colors["groupbox_background"]
          border.color: Cpp_ThemeManager.colors["groupbox_border"]

          ListView {
            id: catalogList

            clip: true
            anchors.margins: 4
            anchors.fill: parent
            model: filterModel.catalog
            objectName: "datasetFilterEditor.catalog"
            ScrollBar.vertical: ScrollBar { policy: ScrollBar.AsNeeded }

            header: FilterRow {
              filterId: ""
              width: catalogList.width
              title: qsTr("No Filter")
            }

            section.property: "familyName"
            section.delegate: Item {
              id: familyHeader

              required property string section

              width: catalogList.width
              height: familyLabel.implicitHeight + 12

              Label {
                id: familyLabel

                y: 8
                text: familyHeader.section
                anchors.left: parent.left
                anchors.right: parent.right
                anchors.leftMargin: 4
                anchors.rightMargin: 4
                font: Cpp_Misc_CommonFonts.customUiFont(0.75, true)
                color: Cpp_ThemeManager.colors["pane_section_label"]
                Component.onCompleted: font.capitalization = Font.AllUppercase
              }
            }

            delegate: FilterRow {
              required property var modelData

              title: modelData.name
              filterId: modelData.id
              width: catalogList.width
              tip: modelData.description
            }
          }
        }
      }

      //
      // Setup of the selected filter: verdict, parameters, help page
      //
      ColumnLayout {
        spacing: 4
        Layout.fillWidth: true
        Layout.fillHeight: true
        Layout.minimumWidth: 620

        Label {
          font: Cpp_Misc_CommonFonts.customUiFont(0.75, true)
          color: Cpp_ThemeManager.colors["pane_section_label"]
          text: filterModel.filterName.length > 0 ? filterModel.filterName : qsTr("Setup")
          Component.onCompleted: font.capitalization = Font.AllUppercase
        }

        Rectangle {
          radius: 2
          clip: true
          border.width: 1
          Layout.fillWidth: true
          Layout.fillHeight: true
          color: Cpp_ThemeManager.colors["groupbox_background"]
          border.color: Cpp_ThemeManager.colors["groupbox_border"]

          ColumnLayout {
            spacing: 0
            anchors.margins: 1
            anchors.fill: parent

            //
            // Why the values cannot be applied
            //
            Rectangle {
              Layout.fillWidth: true
              visible: filterModel.error.length > 0
              Layout.maximumHeight: Layout.minimumHeight
              Layout.minimumHeight: visible ? errorLabel.implicitHeight + 12 : 0
              color: Qt.alpha(Cpp_ThemeManager.colors["alarm"], 0.15)

              Label {
                id: errorLabel

                wrapMode: Text.WordWrap
                text: filterModel.error
                font: Cpp_Misc_CommonFonts.uiFont
                color: Cpp_ThemeManager.colors["alarm"]
                objectName: "datasetFilterEditor.error"

                anchors {
                  margins: 8
                  left: parent.left
                  right: parent.right
                  verticalCenter: parent.verticalCenter
                }
              }
            }

            //
            // Parameter form, sized to its rows
            //
            ScrollView {
              id: parameterView

              contentWidth: width
              Layout.fillWidth: true
              visible: filterModel.parameterCount > 0
              contentHeight: parameterForm.implicitHeight
              Layout.preferredHeight: Math.min(parameterForm.implicitHeight, 200)

              Views.TableDelegate {
                id: parameterForm

                width: parent.width
                headerVisible: false
                spacerVisible: false
                parameterWidth: Math.min(parameterForm.width * 0.4, 256)

                Binding {
                  target: parameterForm
                  property: "modelPointer"
                  value: filterModel.parameterModel
                }
              }
            }

            //
            // Nothing selected: say what happens to the value
            //
            Label {
              Layout.margins: 16
              Layout.fillWidth: true
              Layout.fillHeight: true
              wrapMode: Text.WordWrap
              font: Cpp_Misc_CommonFonts.uiFont
              verticalAlignment: Text.AlignVCenter
              horizontalAlignment: Text.AlignHCenter
              visible: filterModel.filterId.length === 0
              color: Cpp_ThemeManager.colors["placeholder_text"]
              text: Cpp_CommercialBuild
                    ? qsTr("This dataset has no filter, so its value passes through unchanged. "
                           + "Pick a filter to see how it works and how to tune it.")
                    : qsTr("Dataset filters are not part of this build of Serial Studio.")
            }

            //
            // Help page of the selected filter
            //
            Loader {
              id: docsLoader

              Layout.fillWidth: true
              Layout.fillHeight: true
              visible: filterModel.filterId.length > 0

              Component.onCompleted: {
                docsLoader.setSource(
                  Cpp_HasWebEngine
                    ? "qrc:/serial-studio.com/gui/qml/Widgets/MarkdownWebView.qml"
                    : "qrc:/serial-studio.com/gui/qml/Widgets/MarkdownTextView.qml",
                  { "markdown": Qt.binding(function() {
                      return filterModel.documentation
                    }) })
              }
            }
          }
        }
      }
    }

    //
    // Footer: Cancel / Apply
    //
    RowLayout {
      spacing: 8
      Layout.topMargin: 8
      Layout.fillWidth: true

      Item { Layout.fillWidth: true }

      Widgets.IconButton {
        ToolTip.delay: 700
        text: qsTr("Cancel")
        ToolTip.visible: hovered
        ToolTip.text: qsTr("Discard changes.")
        objectName: "datasetFilterEditor.cancel"
        icon.source: "qrc:/icons/buttons/close.svg"
        onClicked: root.close()
      }

      Widgets.IconButton {
        id: _defaultButton

        highlighted: true
        ToolTip.delay: 700
        text: qsTr("Apply")
        ToolTip.visible: hovered
        objectName: "datasetFilterEditor.apply"
        enabled: filterModel.error.length === 0
        icon.source: "qrc:/icons/buttons/apply.svg"
        ToolTip.text: filterModel.filterId.length > 0
                      ? qsTr("Filter this dataset with these settings.")
                      : qsTr("Remove the filter from this dataset.")
        onClicked: {
          forceActiveFocus()
          root.apply()
        }
      }
    }
  }

  //
  // One selectable row of the catalog
  //
  component FilterRow: Rectangle {
    id: row

    property string tip: ""
    property string title: ""
    property string filterId: ""
    readonly property bool current: filterModel.filterId === row.filterId

    radius: 2
    height: rowLabel.implicitHeight + 8
    color: row.current ? Cpp_ThemeManager.colors["highlight"]
                       : rowMouse.containsMouse ? Cpp_ThemeManager.colors["base"]
                                                : "transparent"

    ToolTip.delay: 700
    ToolTip.text: row.tip
    ToolTip.visible: rowMouse.containsMouse && row.tip.length > 0

    Label {
      id: rowLabel

      text: row.title
      anchors.margins: 6
      elide: Text.ElideRight
      anchors.left: parent.left
      anchors.right: parent.right
      font: Cpp_Misc_CommonFonts.uiFont
      anchors.verticalCenter: parent.verticalCenter
      color: row.current ? Cpp_ThemeManager.colors["highlighted_text"]
                         : Cpp_ThemeManager.colors["text"]
    }

    MouseArea {
      id: rowMouse

      hoverEnabled: true
      anchors.fill: parent
      cursorShape: Qt.PointingHandCursor
      onClicked: {
        Cpp_UI_Alarms.playEvent("toggle")
        filterModel.filterId = row.filterId
      }
    }
  }
}
