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

pragma ComponentBehavior: Bound

import QtQuick
import QtQuick.Controls

//
// Folded edge of a DockArea (spec 0135): one button per pane. A click asks the area to open
// that pane over the content, or to close it when it is the one already open.
//
Rectangle {
  id: root

  property var panes: []
  property string edge: ""
  property string openId: ""
  property string areaKey: ""

  signal toggled(string paneId)

  implicitWidth: 28
  color: Cpp_ThemeManager.colors["groupbox_background"]

  Column {
    y: 4
    width: parent.width

    Repeater {
      model: root.panes

      delegate: Item {
        id: button

        required property var modelData
        readonly property bool open: modelData.paneId === root.openId

        height: 28
        width: root.width
        Accessible.name: modelData.title
        Accessible.role: Accessible.Button
        objectName: "dock." + root.areaKey + ".rail." + modelData.paneId

        Rectangle {
          radius: 3
          anchors.margins: 3
          anchors.fill: parent
          visible: button.open || area.containsMouse
          color: Qt.alpha(Cpp_ThemeManager.colors["highlight"], button.open ? 0.35 : 0.18)
        }

        Image {
          width: 16
          height: 16
          anchors.centerIn: parent
          sourceSize: Qt.size(16, 16)
          source: button.modelData.icon
          visible: source.toString() !== ""
        }

        Text {
          anchors.centerIn: parent
          font: Cpp_Misc_CommonFonts.boldUiFont
          color: Cpp_ThemeManager.colors["text"]
          text: button.modelData.title.charAt(0)
          visible: button.modelData.icon.toString() === ""
        }

        MouseArea {
          id: area

          hoverEnabled: true
          anchors.fill: parent

          ToolTip.delay: 500
          ToolTip.visible: containsMouse
          ToolTip.text: button.modelData.title

          onClicked: root.toggled(button.modelData.paneId)
        }
      }
    }
  }

  Rectangle {
    width: 1
    x: root.edge === "left" ? parent.width - 1 : 0
    color: Cpp_ThemeManager.colors["groupbox_border"]
    anchors { top: parent.top; bottom: parent.bottom }
  }
}
