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

  defaultButton: _defaultButton

  objectName: "iconPicker"

  //
  // Custom properties
  //
  signal iconSelected(var icon)
  property string selectedIcon: ""

  //
  // Window options
  //
  staysOnTop: true
  title: qsTr("Select Icon")

  //
  // Fixed width; the height follows the layout
  //
  preferredWidth: 480
  preferredHeight: layout.implicitHeight

  //
  // Window controls
  //
  dialogContent: Item {
    implicitWidth: root.preferredWidth
    implicitHeight: layout.implicitHeight

    ColumnLayout {
      id: layout

      spacing: 12
      anchors.fill: parent

      Rectangle {
        radius: 8
        border.width: 1
        implicitHeight: 480
        Layout.fillWidth: true
        border.color: Cpp_ThemeManager.colors["groupbox_border"]
        color: Cpp_ThemeManager.colors["groupbox_background"]

        GridView {
          objectName: "iconPicker.grid"

          clip: true
          cellWidth: 52
          cellHeight: 52
          anchors.margins: 6
          anchors.fill: parent
          ScrollBar.vertical: ScrollBar {}
          model: Cpp_JSON_ProjectEditor.availableActionIcons

          delegate: Item {
            width: 52
            height: 52

            Rectangle {
              radius: 5
              width: 46
              height: 46
              anchors.centerIn: parent
              color: root.selectedIcon === modelData ?
                       Cpp_ThemeManager.colors["highlight"] : "transparent"
            }

            Image {
              anchors.centerIn: parent
              sourceSize: Qt.size(32, 32)
              source: Cpp_Misc_IconEngine.resolveActionIconSource(modelData)

              MouseArea {
                anchors.fill: parent
                onClicked: root.selectedIcon = modelData
                onDoubleClicked: {
                  root.selectedIcon = modelData
                  root.iconSelected(root.selectedIcon)
                  root.close()
                }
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
          objectName: "iconPicker.searchOnline"

          text: qsTr("Search Online…")
          icon.source: "qrc:/icons/buttons/search.svg"
          onClicked: {
            onlineIconPicker.showNormal()
            root.close()
          }
        }

        Item {
          Layout.fillWidth: true
        }

        Widgets.IconButton {
          objectName: "iconPicker.cancel"

          text: qsTr("Cancel")
          onClicked: root.close()
          icon.source: "qrc:/icons/buttons/close.svg"
        }

        Widgets.IconButton {
          id: _defaultButton

          objectName: "iconPicker.ok"

          text: qsTr("OK")
          highlighted: true
          icon.source: "qrc:/icons/buttons/apply.svg"
          onClicked: {
            root.iconSelected(root.selectedIcon)
            root.close()
          }
        }
      }
    }
  }
}
