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
import Qt.labs.platform as Platform

import SerialStudio

//
// The macOS system menu bar (spec 0141): the "menubar" surface as one app-wide native bar.
// An entry the active window cannot serve stays in place, disabled; menus never come and go.
//
Platform.MenuBar {
  id: root

  //
  // The MenuBarRouter that knows the active window's CommandModel.
  //
  required property var router

  //
  // Top-level menus of the current build; everything below them is parented to them.
  //
  property var builtMenus: []

  //
  // Drops the previous build and materializes the surface again (startup, language switch).
  //
  function rebuild() {
    root.clear()
    for (let i = 0; i < root.builtMenus.length; ++i)
      root.builtMenus[i].destroy()

    const built = []
    const tree = Cpp_UI_CommandRegistry.layout("menubar")
    const nodes = tree.items !== undefined ? tree.items : []
    for (let i = 0; i < nodes.length; ++i) {
      if (nodes[i].type !== "submenu")
        continue

      const menu = root.buildMenu(nodes[i], root)
      if (menu === null)
        continue

      root.addMenu(menu)
      built.push(menu)
    }

    root.builtMenus = built
  }

  //
  // Builds one menu and its cascades. Entries carrying a role are moved to the application menu
  // by macOS, so they neither count as content nor anchor a separator here.
  //
  function buildMenu(node, owner) {
    const menu = _menuComponent.createObject(owner, { "title": node.title })
    const items = node.items !== undefined ? node.items : []
    let placed = 0
    let pendingSeparator = false
    for (let i = 0; i < items.length; ++i) {
      const child = items[i]
      if (child.type === "separator") {
        pendingSeparator = placed > 0
        continue
      }

      const moved = child.type === "command" && child.role !== undefined && child.role.length > 0
      const entry = child.type === "submenu" ? root.buildMenu(child, menu)
                                             : root.buildItem(child, menu)
      if (entry === null)
        continue

      if (pendingSeparator && !moved) {
        menu.addItem(_separatorComponent.createObject(menu))
        pendingSeparator = false
      }

      if (child.type === "submenu")
        menu.addMenu(entry)
      else
        menu.addItem(entry)

      if (!moved)
        placed += 1
    }

    if (placed === 0 && owner !== root) {
      menu.destroy()
      return null
    }

    return menu
  }

  //
  // One command entry; anything else in the surface is ignored.
  //
  function buildItem(node, menu) {
    if (node.type !== "command")
      return null

    return _itemComponent.createObject(menu, { "node": node })
  }

  //
  // Manifest role to platform role (macOS relocates those). The rest is pinned to NoRole, or
  // Qt's text heuristic moves any title containing "Setup" or "About" to the application menu.
  //
  function platformRole(name) {
    if (name === "about")
      return Platform.MenuItem.AboutRole

    if (name === "preferences")
      return Platform.MenuItem.PreferencesRole

    if (name === "quit")
      return Platform.MenuItem.QuitRole

    if (name === "application")
      return Platform.MenuItem.ApplicationSpecificRole

    return Platform.MenuItem.NoRole
  }

  Component.onCompleted: root.rebuild()

  //
  // Titles are translated when the surface is queried, so a language switch means a rebuild.
  //
  Connections {
    target: Cpp_UI_CommandRegistry

    function onCommandsChanged() {
      root.rebuild()
    }
  }

  //
  // One registry command. State is plain bindings on the router's active model, so the entry
  // follows the active window, the binding's enabled flag and a toggle's checked flag live.
  //
  Component {
    id: _itemComponent

    Platform.MenuItem {
      id: _item

      property var node: ({})

      readonly property var hit: root.router.resolve(_item.node, root.router.activeModel,
                                                     root.router.mainModel)
      readonly property var behavior: _item.hit !== null ? _item.hit.behavior : null
      readonly property var meta: _item.hit !== null ? _item.hit.meta : _item.node
      readonly property bool relocated: _item.node.role !== undefined
                                        && _item.node.role.length > 0
      readonly property bool marks: _item.meta.kind === "toggle"
                                    && !root.router.renames(_item.meta)
      readonly property bool on: _item.marks && _item.behavior !== null
                                 && _item.behavior.checked === true

      checked: _item.on
      checkable: _item.marks
      role: root.platformRole(_item.node.role)
      shortcut: root.router.sequence(_item.meta)
      text: String(root.router.label(_item.node, _item.hit)).replace(/&/g, "&&")
      enabled: _item.behavior !== null && _item.behavior.enabled !== false
               && (_item.relocated || _item.behavior.visible !== false)

      //
      // A native checkable item flips its own mark when picked; re-bind so the mark shows the
      // real state even when the command refused to change it.
      //
      onTriggered: {
        if (_item.behavior !== null)
          _item.behavior.run()

        _item.checked = Qt.binding(function() { return _item.on })
      }
    }
  }

  Component {
    id: _menuComponent

    Platform.Menu {}
  }

  Component {
    id: _separatorComponent

    Platform.MenuSeparator {}
  }
}
