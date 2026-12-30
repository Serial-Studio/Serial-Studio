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
  // Drops the previous build and materializes the surface again (startup, language switch).
  // clear() deletes the top-level menus itself, and everything below is parented to them.
  //
  function rebuild() {
    root.clear()

    const tree = Cpp_UI_CommandRegistry.layout("menubar")
    const nodes = tree.items !== undefined ? tree.items : []
    for (let i = 0; i < nodes.length; ++i) {
      if (nodes[i].type === "submenu")
        root.buildMenu(nodes[i], root)
    }
  }

  //
  // Whether a node leaves an entry in its own menu: a command macOS does not relocate, or a
  // cascade holding one. Asked up front, because a menu is attached before it is filled.
  //
  function hasContent(node) {
    if (node.type === "command")
      return node.role === undefined || node.role.length === 0

    if (node.type !== "submenu")
      return false

    const items = node.items !== undefined ? node.items : []
    for (let i = 0; i < items.length; ++i) {
      if (root.hasContent(items[i]))
        return true
    }

    return false
  }

  //
  // Builds one menu and its cascades; role entries move to the application menu, so they do not
  // count. Attached empty: attaching recreates the native menu, which drops entries it held.
  //
  function buildMenu(node, owner) {
    const menu = _menuComponent.createObject(owner, { "title": node.title })
    owner.addMenu(menu)

    const items = node.items !== undefined ? node.items : []
    let placed = 0
    let pendingSeparator = false
    for (let i = 0; i < items.length; ++i) {
      const child = items[i]
      if (child.type === "separator") {
        pendingSeparator = placed > 0
        continue
      }

      const counts = root.hasContent(child)
      if (!counts && child.type !== "command")
        continue

      if (pendingSeparator && counts) {
        menu.addItem(_separatorComponent.createObject(menu))
        pendingSeparator = false
      }

      if (child.type === "submenu")
        root.buildMenu(child, menu)
      else
        menu.addItem(root.buildItem(child, menu))

      if (counts)
        placed += 1
    }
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
