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

//
// In-window menu bar of Windows and Linux (spec 0141): inside the CSD title bar or a thin
// strip. Lists what this window's model binds; hidden in full screen and operator deployments.
//
Item {
  id: root

  //
  // Host window and the CommandModel its palette and shortcuts already use.
  //
  required property var window
  required property var model

  //
  // The CSD title bar item, or null where the system draws the title bar. Looked up again
  // whenever the window is shown, because the decoration is rebuilt with it.
  //
  property var titlebar: null

  //
  // True while the window has, or is about to get, a CSD title bar: the bar then waits for it
  // instead of taking a strip that the window layout would have to give back.
  //
  property bool expectsTitlebar: false

  //
  // False while the host blurs and locks its content: a bar in the title bar sits above that
  // overlay, so it leaves; a strip stays in the blurred layout so nothing under it jumps.
  //
  property bool interactive: true
  readonly property bool barShown: root.shown && (root.interactive || !root.inTitlebar)

  readonly property int stripHeight: 26
  readonly property bool inTitlebar: root.titlebar !== null
  readonly property bool fullScreen: root.window !== null
                                     && root.window.visibility === Window.FullScreen
  readonly property bool shown: Qt.platform.os !== "osx" && !app.runtimeMode
                                && Cpp_NativeWindow.menuBarVisible && !root.fullScreen
  readonly property bool asStrip: root.shown && !root.inTitlebar && !root.expectsTitlebar
  readonly property color textColor: root.inTitlebar
                                     ? root.titlebar.foregroundColor
                                     : Cpp_ThemeManager.colors["toolbar_text"]

  //
  // Top-level menus this window can serve, and how many of them fit between the bar's left
  // edge and the caption buttons (or the window edge). The rest fold into an overflow menu.
  //
  property var menus: []
  readonly property int itemPadding: 8
  readonly property string overflowTitle: "\u2026"
  readonly property real barLeft: root.inTitlebar ? root.titlebar.contentLeft : 4
  readonly property real available: (root.inTitlebar ? root.titlebar.contentRight
                                                     : root.width - 4) - root.barLeft
  readonly property int fitCount: {
    const widths = root.menus.map(menu => root.itemWidth(menu.title))
    const total = widths.reduce((sum, width) => sum + width, 0)
    if (total <= root.available)
      return widths.length

    const room = root.available - root.itemWidth(root.overflowTitle)
    let used = 0
    let count = 0
    for (let i = 0; i < widths.length && used + widths[i] <= room; ++i) {
      used += widths[i]
      count += 1
    }

    return count
  }

  visible: root.shown
  Layout.fillWidth: true
  Layout.minimumHeight: root.asStrip ? root.stripHeight : 0
  Layout.maximumHeight: root.asStrip ? root.stripHeight : 0

  //
  // Role entries (About, Preferences, Exit) stay reachable in every window state, so they shed
  // the `visible` guard their binding carries for the ribbons.
  //
  readonly property var proxy: ({
    "binding": function(id) {
      const behavior = root.model ? root.model.binding(id) : null
      if (behavior === null || root.roleIds[id] !== true)
        return behavior

      return {
        "enabled": behavior.enabled !== false,
        "run": function() { behavior.run() }
      }
    }
  })

  property var roleIds: ({})

  //
  // Narrows a node list to this window: `anyOf` picks the first id the model binds, unbound
  // commands and the cascades left empty by that are dropped. Returns the surviving nodes.
  //
  function localize(nodes, roles) {
    const out = []
    for (let i = 0; i < nodes.length; ++i) {
      const node = nodes[i]
      if (node.type === "separator") {
        out.push(node)
        continue
      }

      if (node.type === "submenu") {
        const inner = root.localize(node.items !== undefined ? node.items : [], roles)
        if (inner.some(entry => entry.type !== "separator"))
          out.push(Object.assign({}, node, { "items": inner }))

        continue
      }

      const ids = (node.anyOf !== undefined && node.anyOf.length > 0) ? node.anyOf : [node.id]
      const bound = ids.find(id => root.model.binding(id) !== null)
      if (node.type !== "command" || bound === undefined)
        continue

      if (node.role !== undefined && node.role.length > 0)
        roles[bound] = true

      const meta = bound === node.id ? node : Cpp_UI_CommandRegistry.command(bound)
      out.push(Object.assign({}, meta, { "type": "command" }))
    }

    return out
  }

  //
  // Width one title takes in the bar: its text plus the delegate's side padding.
  //
  function itemWidth(title) {
    return Math.ceil(_metrics.advanceWidth(title)) + 2 * root.itemPadding
  }

  //
  // Narrows the surface to this window; the bar itself follows through relayout().
  //
  function rebuild() {
    if (!root.shown || !root.model) {
      root.menus = []
      return
    }

    const roles = {}
    const tree = Cpp_UI_CommandRegistry.layout("menubar")
    const nodes = root.localize(tree.items !== undefined ? tree.items : [], roles)
    root.roleIds = roles
    root.menus = nodes.filter(node => node.type === "submenu")
  }

  //
  // Replaces the bar's menus: the ones that fit, then one overflow menu cascading the rest, so a
  // narrow window never pushes a menu under the caption buttons or past the window edge.
  //
  function relayout() {
    while (_bar.count > 0) {
      const stale = _bar.takeMenu(0)
      if (stale)
        stale.destroy()
    }

    const fit = Math.min(root.fitCount, root.menus.length)
    for (let i = 0; i < fit; ++i)
      root.addBarMenu(root.menus[i].title, root.menus[i].items)

    if (fit < root.menus.length)
      root.addBarMenu(root.overflowTitle, root.menus.slice(fit))
  }

  //
  // Appends one top-level menu to the bar.
  //
  function addBarMenu(title, nodes) {
    _bar.addMenu(_menuComponent.createObject(_bar, {
                                               "model": root.proxy,
                                               "title": title,
                                               "nodes": nodes
                                             }))
  }

  onMenusChanged: Qt.callLater(root.relayout)
  onFitCountChanged: Qt.callLater(root.relayout)

  //
  // Finds the title bar to live in; run again whenever the window's decoration comes or goes.
  //
  function locate() {
    root.expectsTitlebar = Cpp_NativeWindow.expectsTitlebar(root.window)
    root.titlebar = root.shown ? Cpp_NativeWindow.titlebarItem(root.window) : null
  }

  onShownChanged: {
    root.locate()
    Qt.callLater(root.rebuild)
  }

  onModelChanged: Qt.callLater(root.rebuild)
  Component.onCompleted: {
    root.locate()
    Qt.callLater(root.rebuild)
  }

  Connections {
    target: root.window

    function onVisibleChanged() {
      Qt.callLater(root.locate)
    }
  }

  Connections {
    target: Cpp_NativeWindow

    function onDecorationChanged(window) {
      if (window === root.window)
        root.locate()
    }
  }

  Connections {
    target: Cpp_UI_CommandRegistry

    function onCommandsChanged() {
      Qt.callLater(root.rebuild)
    }
  }

  //
  // Tells the title bar how much room the menus take; it drops the window title while they are
  // there. Restored to zero when the bar hides.
  //
  Binding {
    when: root.inTitlebar
    target: root.titlebar
    property: "leadingInset"
    value: root.barShown ? _bar.width + 8 : 0
  }

  FontMetrics {
    id: _metrics

    font: Cpp_Misc_CommonFonts.uiFont
  }

  //
  // Strip background, matching the top of the ribbon below it.
  //
  Rectangle {
    anchors.fill: parent
    visible: root.asStrip
    color: Cpp_ThemeManager.colors["toolbar_top"]
  }

  //
  // The bar itself. Only as wide as its menus, so the rest of the title bar keeps dragging the
  // window.
  //
  MenuBar {
    id: _bar

    padding: 0
    spacing: 0
    x: root.barLeft
    height: parent ? parent.height : 0
    visible: root.barShown && height > 0
    parent: root.inTitlebar ? root.titlebar : root

    background: Item {}

    delegate: MenuBarItem {
      id: _barItem

      topPadding: 0
      bottomPadding: 0
      implicitHeight: _bar.height
      leftPadding: root.itemPadding
      rightPadding: root.itemPadding
      font: Cpp_Misc_CommonFonts.uiFont

      contentItem: Label {
        font: _barItem.font
        text: _barItem.text
        color: root.textColor
        verticalAlignment: Text.AlignVCenter
        horizontalAlignment: Text.AlignHCenter
      }

      background: Rectangle {
        radius: 3
        anchors.fill: parent
        anchors.topMargin: 3
        anchors.bottomMargin: 3
        visible: _barItem.highlighted || _barItem.down
        color: Qt.rgba(root.textColor.r, root.textColor.g, root.textColor.b, 0.16)
      }
    }
  }

  //
  // One top-level menu, rendered by the same component as the app's context menus. Entries are
  // built when it opens and dropped when it closes, so they always reflect the live bindings.
  //
  Component {
    id: _menuComponent

    CommandMenu {
      id: _menu

      property var nodes: []

      transformOrigin: Popup.Top
      onAboutToShow: {
        _menu.clearBuilt()
        _menu.builtNodes = _menu.buildInto(_menu, _menu.nodes)
      }
    }
  }
}
