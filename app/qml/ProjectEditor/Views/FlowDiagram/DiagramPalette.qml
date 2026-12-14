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
import QtQuick.Controls

import SerialStudio

//
// Block palette of the project flow diagram (spec 0134). Its entries are the commands of
// the diagram's own "add" menus, so a block added to a menu shows up here unasked.
//
Rectangle {
  id: blockPalette

  //
  // Injected plumbing: the command model resolves behavior, the drag controller names the
  // kind of block a command adds and says whether editing is allowed.
  //
  required property var commandModel
  required property var controller

  //
  // A click adds the block; a press-and-drag hands the payload to the view, which tracks the
  // pointer in scene coordinates until the release.
  //
  signal addRequested(string commandId)
  signal dragStarted(var payload)
  signal dragMoved(real sceneX, real sceneY)
  signal dragEnded(real sceneX, real sceneY)
  signal dragCanceled()

  implicitWidth: 172
  color: Cpp_ThemeManager.colors["groupbox_background"]
  border.width: 1
  border.color: Cpp_ThemeManager.colors["groupbox_border"]

  readonly property var sections: {
    blockPalette.commandModel.revision
    return blockPalette.buildSections()
  }

  function entryFor(node) {
    return {
      "id": node.id,
      "title": node.title,
      "kind": blockPalette.controller.kindOfCommand(node.id),
      "icon": node.icon !== undefined && node.icon.length > 0
              ? Cpp_Misc_IconRegistry.iconById(node.icon, 16) : ""
    }
  }

  function commandEntries(nodes) {
    const entries = []
    for (const node of nodes)
      if (node.type === "command" && blockPalette.controller.kindOfCommand(node.id) !== "")
        entries.push(blockPalette.entryFor(node))

    return entries
  }

  //
  // Top-level add commands become the first section; each add submenu becomes its own.
  //
  function buildSections() {
    const tree  = Cpp_UI_CommandRegistry.layout("editor-menu/project-root")
    const nodes = tree.items !== undefined ? tree.items : []
    const out   = [{ "title": qsTr("Project"), "proGated": false,
                     "entries": blockPalette.commandEntries(nodes) }]

    for (const node of nodes) {
      if (node.type !== "submenu")
        continue

      const entries = blockPalette.commandEntries(node.items !== undefined ? node.items : [])
      if (entries.length > 0)
        out.push({ "title": node.title, "proGated": node.proGated === true,
                   "entries": entries })
    }

    return out
  }

  Flickable {
    clip: true
    anchors.fill: parent
    anchors.margins: 1
    contentHeight: column.implicitHeight + 8
    boundsBehavior: Flickable.StopAtBounds
    ScrollBar.vertical: ScrollBar { policy: ScrollBar.AsNeeded }

    Column {
      id: column

      y: 4
      width: parent.width

      Repeater {
        model: blockPalette.sections

        delegate: Column {
          id: section

          required property var modelData
          readonly property bool gated: modelData.proGated && !Cpp_CommercialBuild

          width: column.width

          Text {
            height: 24
            leftPadding: 8
            opacity: 0.6
            font: Cpp_Misc_CommonFonts.customUiFont(0.8, true)
            text: section.modelData.title
            verticalAlignment: Text.AlignVCenter
            color: Cpp_ThemeManager.colors["text"]
          }

          Repeater {
            model: section.modelData.entries

            delegate: Rectangle {
              id: row

              required property var modelData
              readonly property var behavior: blockPalette.commandModel.binding(modelData.id)
              readonly property bool usable: blockPalette.controller.allowed && !section.gated
                                             && behavior !== null && behavior.enabled !== false

              height: 24
              width: section.width
              objectName: "diagram.blockPalette." + modelData.id
              color: area.containsMouse && row.usable
                     ? Cpp_ThemeManager.colors["highlight"] : "transparent"

              Image {
                id: glyph

                x: 10
                width: 14
                height: 14
                source: row.modelData.icon
                sourceSize: Qt.size(14, 14)
                opacity: row.usable ? 1.0 : 0.4
                anchors.verticalCenter: parent.verticalCenter
              }

              Text {
                elide: Text.ElideRight
                font: Cpp_Misc_CommonFonts.customUiFont(0.9, false)
                text: row.modelData.title
                opacity: row.usable ? 1.0 : 0.4
                verticalAlignment: Text.AlignVCenter
                color: area.containsMouse && row.usable
                       ? Cpp_ThemeManager.colors["highlighted_text"]
                       : Cpp_ThemeManager.colors["text"]
                anchors {
                  leftMargin: 6
                  rightMargin: 4
                  right: tag.left
                  left: glyph.right
                  verticalCenter: parent.verticalCenter
                }
              }

              Text {
                id: tag

                opacity: 0.6
                font: Cpp_Misc_CommonFonts.customUiFont(0.75, false)
                text: qsTr("Pro")
                visible: section.gated
                width: visible ? implicitWidth : 0
                color: Cpp_ThemeManager.colors["text"]
                anchors {
                  rightMargin: 8
                  right: parent.right
                  verticalCenter: parent.verticalCenter
                }
              }

              MouseArea {
                id: area

                property real pressX: 0
                property real pressY: 0
                property bool dragging: false

                hoverEnabled: true
                enabled: row.usable
                anchors.fill: parent
                preventStealing: true
                cursorShape: dragging ? Qt.ClosedHandCursor : Qt.OpenHandCursor

                ToolTip.delay: 700
                ToolTip.visible: containsMouse && !dragging
                ToolTip.text: qsTr("Drag onto the diagram, or click to add")

                onPressed: (mouse) => {
                  pressX = mouse.x
                  pressY = mouse.y
                }

                onPositionChanged: (mouse) => {
                  if (!pressed)
                    return

                  const far = Math.abs(mouse.x - pressX) + Math.abs(mouse.y - pressY) > 6
                  if (!dragging && far) {
                    dragging = true
                    blockPalette.dragStarted({
                      "origin": "palette", "kind": row.modelData.kind,
                      "commandId": row.modelData.id, "node": null,
                      "label": row.modelData.title, "icon": row.modelData.icon
                    })
                  }

                  if (dragging) {
                    const p = area.mapToItem(null, mouse.x, mouse.y)
                    blockPalette.dragMoved(p.x, p.y)
                  }
                }

                onReleased: (mouse) => {
                  if (!dragging) {
                    blockPalette.addRequested(row.modelData.id)
                    return
                  }

                  dragging = false
                  const p = area.mapToItem(null, mouse.x, mouse.y)
                  blockPalette.dragEnded(p.x, p.y)
                }

                onCanceled: {
                  if (dragging)
                    blockPalette.dragCanceled()

                  dragging = false
                }
              }
            }
          }
        }
      }
    }
  }
}
