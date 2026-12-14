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

pragma ComponentBehavior: Bound

import QtQuick
import QtQuick.Controls

//
// One edge of a DockArea (spec 0135): a caption that doubles as the tab row, and the holder
// the area parks its panes in. A drag on a tab or on the caption is reported, never handled.
//
Item {
  id: root

  //
  // Set by the area: the edge this stack serves, the panes shown on it and the visible one.
  //
  property var panes: []
  property string edge: ""
  property string areaKey: ""
  property string currentId: ""

  //
  // A stack opened from a folded rail floats over the content and draws its own inner border.
  //
  property bool topRule: true
  property bool floating: false

  readonly property alias holder: holder
  readonly property int captionHeight: 28
  readonly property Item currentPane: {
    for (const pane of root.panes)
      if (pane.paneId === root.currentId)
        return pane

    return null
  }

  signal tabSelected(string paneId)
  signal dragStarted(string paneId)
  signal dragMoved(real sceneX, real sceneY)
  signal dragEnded(real sceneX, real sceneY)
  signal dragCanceled()

  Rectangle {
    anchors.fill: parent
    color: Cpp_ThemeManager.colors["groupbox_background"]
  }

  //
  // Caption: one tab per pane; a lone pane reads as a plain title. One drag handler serves
  // every tab, because a handler per tab loses the pointer to the caption's own mid-drag.
  //
  Item {
    id: caption

    height: root.captionHeight
    anchors { top: parent.top; left: parent.left; right: parent.right }

    DragHandler {
      id: captionDrag

      property point last: Qt.point(0, 0)

      target: null
      enabled: root.currentId !== ""

      onCanceled: root.dragCanceled()
      onCentroidChanged: {
        if (!active)
          return

        last = centroid.scenePosition
        root.dragMoved(last.x, last.y)
      }
      onActiveChanged: {
        if (!active) {
          root.dragEnded(last.x, last.y)
          return
        }

        const pressed = tabs.childAt(centroid.pressPosition.x, centroid.pressPosition.y)
        const onTab   = pressed !== null && pressed.modelData !== undefined
        last = centroid.scenePosition
        root.dragStarted(onTab ? pressed.modelData.paneId : root.currentId)
      }
    }

    Row {
      id: tabs

      readonly property real slot: root.panes.length > 0
                                   ? (caption.width - actions.width) / root.panes.length : 0

      anchors { top: parent.top; left: parent.left; bottom: parent.bottom }

      Repeater {
        model: root.panes

        delegate: Item {
          id: tab

          required property var modelData
          readonly property bool lone: root.panes.length === 1
          readonly property bool selected: modelData.paneId === root.currentId

          height: tabs.height
          Accessible.name: label.text
          Accessible.role: Accessible.PageTab
          width: Math.min(tabRow.implicitWidth + 20, tabs.slot)
          objectName: "dock." + root.areaKey + ".tab." + modelData.paneId

          Rectangle {
            height: 2
            visible: tab.selected && !tab.lone
            color: Cpp_ThemeManager.colors["highlight"]
            anchors { left: parent.left; right: parent.right; bottom: parent.bottom }
          }

          Row {
            id: tabRow

            x: 10
            spacing: 6
            anchors.verticalCenter: parent.verticalCenter

            Image {
              width: 16
              height: 16
              source: tab.modelData.icon
              sourceSize: Qt.size(16, 16)
              visible: source.toString() !== ""
              anchors.verticalCenter: parent.verticalCenter
            }

            Text {
              id: label

              elide: Text.ElideRight
              text: tab.modelData.title
              opacity: tab.selected ? 1.0 : 0.7
              color: Cpp_ThemeManager.colors["text"]
              anchors.verticalCenter: parent.verticalCenter
              width: Math.min(implicitWidth, Math.max(0, tabs.slot - 46))
              font: tab.selected ? Cpp_Misc_CommonFonts.boldUiFont : Cpp_Misc_CommonFonts.uiFont
            }
          }

          TapHandler {
            onTapped: root.tabSelected(tab.modelData.paneId)
          }
        }
      }
    }

    Loader {
      id: actions

      active: root.currentPane !== null && root.currentPane.actionComponent !== null
      sourceComponent: root.currentPane !== null ? root.currentPane.actionComponent : null
      anchors { right: parent.right; rightMargin: 4; verticalCenter: parent.verticalCenter }
    }
  }

  Rectangle {
    id: captionRule

    height: 1
    color: Cpp_ThemeManager.colors["groupbox_border"]
    anchors { top: caption.bottom; left: parent.left; right: parent.right }
  }

  //
  // Holder: the area re-parents each pane of this edge here.
  //
  Item {
    id: holder

    anchors { top: captionRule.bottom; left: parent.left; right: parent.right; bottom: parent.bottom }
  }

  Rectangle {
    height: 1
    visible: root.topRule
    color: Cpp_ThemeManager.colors["groupbox_border"]
    anchors { top: parent.top; left: parent.left; right: parent.right }
  }

  Rectangle {
    width: 1
    visible: root.floating
    x: root.edge === "left" ? parent.width - 1 : 0
    color: Cpp_ThemeManager.colors["groupbox_border"]
    anchors { top: parent.top; bottom: parent.bottom }
  }
}
