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

import QtCore
import QtQuick
import QtQuick.Controls

//
// Docking area (spec 0135): one content item with a tab stack on its left, right and bottom
// edges. A caption drag moves or stacks a pane; side stacks fold to rails in a narrow area.
//
Item {
  id: root

  //
  // Public API: the content item, the panes (declared as children), and the settings key the
  // arrangement is saved under. A mirrored area swaps left and right on a first run only.
  //
  property Item content: null
  property bool mirrored: false
  property string settingsKey: ""
  property real contentMinimum: 240
  default property list<Item> panes

  //
  // Arrangement: per edge the pane ids in tab order and the visible one, plus the edge sizes.
  //
  property var sizes: ({})
  property var layout: ({})
  property bool ready: false
  property string openEdge: ""

  //
  // Drag in progress: the pane being moved, its drop targets and the hovered one.
  //
  property string dragId: ""
  property var dropTargets: []
  property string hoverEdge: ""

  readonly property int dropBand: 64
  readonly property var edges: ["left", "right", "bottom"]
  readonly property var leftPanes: root.ready ? root.shownPanes("left") : []
  readonly property var rightPanes: root.ready ? root.shownPanes("right") : []
  readonly property var bottomPanes: root.ready ? root.shownPanes("bottom") : []
  readonly property bool folded: root.ready && root.width > 0
                                 && root.width < root.contentMinimum + root.sideSize("left")
                                                 + root.sideSize("right")

  //
  // Lookups.
  //
  function paneById(id) {
    for (const pane of root.panes)
      if (pane.paneId === id)
        return pane

    return null
  }

  function edgeOf(id) {
    for (const edge of root.edges)
      if (root.layout[edge] !== undefined && root.layout[edge].panes.indexOf(id) !== -1)
        return edge

    return ""
  }

  function shownPanes(edge) {
    const entry = root.layout[edge]
    if (entry === undefined)
      return []

    return entry.panes.map(id => root.paneById(id)).filter(pane => pane !== null && pane.shown)
  }

  function currentOf(edge) {
    const list = root.shownPanes(edge)
    if (list.length === 0)
      return ""

    const wanted = root.layout[edge].current
    return list.some(pane => pane.paneId === wanted) ? wanted : list[0].paneId
  }

  function stackOf(edge) {
    return edge === "left" ? leftStack : edge === "right" ? rightStack : bottomStack
  }

  function sizeOf(edge) {
    return root.sizes[edge] !== undefined ? root.sizes[edge] : 200
  }

  function sideSize(edge) {
    return root.shownPanes(edge).length > 0 ? root.sizeOf(edge) : 0
  }

  function minimumOf(edge) {
    return root.shownPanes(edge).reduce((most, pane) => Math.max(most, pane.minimumSize), 0)
  }

  function maximumOf(edge) {
    const limits = root.shownPanes(edge).filter(pane => pane.maximumSize > 0)
    return limits.reduce((least, pane) => Math.min(least, pane.maximumSize),
                         Number.POSITIVE_INFINITY)
  }

  function flyoutSize(edge) {
    return Math.max(root.minimumOf(edge), Math.min(root.sizeOf(edge), flyout.width - 40))
  }

  //
  // Arrangement on a first run, and the merge that makes a saved one safe: every declared
  // pane ends up on exactly one edge, whatever the saved text holds.
  //
  function emptyLayout() {
    return { "left": { "panes": [], "current": "" }, "right": { "panes": [], "current": "" },
             "bottom": { "panes": [], "current": "" } }
  }

  function defaultEdgeOf(pane) {
    const edge = root.edges.indexOf(pane.defaultEdge) !== -1 ? pane.defaultEdge : "left"
    if (!root.mirrored || edge === "bottom")
      return edge

    return edge === "left" ? "right" : "left"
  }

  function mergedLayout(saved) {
    const out  = root.emptyLayout()
    const seen = {}
    for (const edge of root.edges) {
      const entry = saved !== null && saved[edge] !== undefined ? saved[edge] : {}
      const ids   = Array.isArray(entry.panes) ? entry.panes : []
      out[edge].panes   = ids.filter(id => root.paneById(id) !== null && seen[id] !== true
                                           && (seen[id] = true))
      out[edge].current = typeof entry.current === "string" ? entry.current : ""
    }

    for (const pane of root.panes)
      if (seen[pane.paneId] !== true)
        out[root.defaultEdgeOf(pane)].panes.push(pane.paneId)

    return out
  }

  function mergedSizes(saved) {
    const out = {}
    for (const pane of root.panes) {
      const edge = root.defaultEdgeOf(pane)
      if (out[edge] === undefined)
        out[edge] = pane.preferredSize
    }

    for (const edge of root.edges)
      if (saved !== null && typeof saved[edge] === "number" && saved[edge] > 0)
        out[edge] = saved[edge]

    return out
  }

  //
  // Persistence. An unreadable text restores the first-run arrangement.
  //
  function saveState() {
    return JSON.stringify({ "version": 1, "edges": root.layout, "sizes": root.sizes })
  }

  function restoreState(text) {
    let saved = null
    try {
      saved = JSON.parse(text)
    } catch (error) {
      saved = null
    }

    const usable = saved !== null && typeof saved === "object" && saved.edges !== undefined
    root.sizes   = root.mergedSizes(usable && saved.sizes !== undefined ? saved.sizes : null)
    root.layout  = root.mergedLayout(usable ? saved.edges : null)
    root.ready   = true
    root.sync()
    return usable
  }

  function store() {
    if (root.ready && root.settingsKey !== "")
      settings.arrangement = root.saveState()
  }

  //
  // Applies the arrangement: each shown pane goes into the holder of its edge's stack.
  //
  function sync() {
    if (!root.ready)
      return

    for (const edge of root.edges) {
      const current = root.currentOf(edge)
      for (const pane of root.shownPanes(edge)) {
        pane.parent  = root.stackOf(edge).holder
        pane.current = pane.paneId === current
      }
    }
  }

  //
  // Mutators.
  //
  function movePane(id, edge) {
    const from = root.edgeOf(id)
    const pane = root.paneById(id)
    if (from === "" || pane === null || root.edges.indexOf(edge) === -1)
      return

    const next = JSON.parse(JSON.stringify(root.layout))
    next[from].panes = next[from].panes.filter(other => other !== id)
    next[edge].panes.push(id)
    next[edge].current = id
    if (root.sizes[edge] === undefined)
      root.setSize(edge, edge === "bottom" ? 200 : pane.preferredSize)

    root.openEdge = ""
    root.layout   = next
    root.sync()
    root.store()
  }

  function selectPane(id) {
    const edge = root.edgeOf(id)
    if (edge === "")
      return

    const next = JSON.parse(JSON.stringify(root.layout))
    next[edge].current = id
    root.layout = next
    root.sync()
    root.store()
  }

  function setSize(edge, size) {
    const next = Object.assign({}, root.sizes)
    next[edge] = Math.floor(size)
    root.sizes = next
  }

  function toggleRail(edge, id) {
    if (root.openEdge === edge && root.currentOf(edge) === id) {
      root.openEdge = ""
      return
    }

    root.selectPane(id)
    root.openEdge = edge
  }

  //
  // Drag: one target per edge. An edge with a docked stack offers the stack itself, an empty
  // or folded one a band; the edge a lone pane already sits on is no target at all.
  //
  function targetFor(edge) {
    if (root.edgeOf(root.dragId) === edge && root.shownPanes(edge).length === 1)
      return null

    const slot = edge === "left" ? leftSlot : edge === "right" ? rightSlot : bottomSlot
    if (slot.visible) {
      const origin = slot.mapToItem(root, 0, 0)
      return { "edge": edge, "x": origin.x, "y": origin.y,
               "width": slot.width, "height": slot.height }
    }

    const band = root.dropBand
    if (edge === "bottom")
      return { "edge": edge, "x": split.x, "y": root.height - band,
               "width": split.width, "height": band }

    return { "edge": edge, "x": edge === "left" ? split.x : split.x + split.width - band,
             "y": 0, "width": band, "height": sides.height }
  }

  function beginDrag(id) {
    root.dragId      = id
    root.hoverEdge   = ""
    root.dropTargets = root.edges.map(edge => root.targetFor(edge))
                           .filter(target => target !== null)
  }

  function dragTo(sceneX, sceneY) {
    if (root.dragId === "")
      return

    const p   = root.mapFromItem(null, sceneX, sceneY)
    const hit = root.dropTargets.find(t => p.x >= t.x && p.x <= t.x + t.width
                                           && p.y >= t.y && p.y <= t.y + t.height)
    root.hoverEdge = hit !== undefined ? hit.edge : ""
  }

  function endDrag(sceneX, sceneY) {
    if (root.dragId === "")
      return

    root.dragTo(sceneX, sceneY)
    const id   = root.dragId
    const edge = root.hoverEdge
    root.cancelDrag()
    if (edge !== "")
      Qt.callLater(root.movePane, id, edge)
  }

  function cancelDrag() {
    root.dragId      = ""
    root.hoverEdge   = ""
    root.dropTargets = []
  }

  function adoptContent() {
    if (root.content === null)
      return

    root.content.parent       = centerSlot
    root.content.anchors.fill = centerSlot
  }

  onFoldedChanged: root.openEdge = ""
  onContentChanged: root.adoptContent()
  Component.onCompleted: {
    for (const pane of root.panes) {
      pane.parent = park
      pane.arrangementChanged.connect(root.sync)
    }

    root.adoptContent()
    root.restoreState(root.settingsKey !== "" ? settings.arrangement : "")
  }

  Settings {
    id: settings

    property string arrangement: ""

    category: "Dock/" + (root.settingsKey !== "" ? root.settingsKey : "Unsaved")
  }

  Shortcut {
    sequences: ["Esc"]
    enabled: root.openEdge !== "" || root.dragId !== ""
    onActivated: {
      root.cancelDrag()
      root.openEdge = ""
    }
  }

  Item {
    id: park

    visible: false
  }

  Component {
    id: splitHandle

    Rectangle {
      id: handleLine

      implicitWidth: 1
      implicitHeight: 1
      color: Cpp_ThemeManager.colors["groupbox_border"]

      containmentMask: Item {
        x: (handleLine.width - width) / 2
        y: (handleLine.height - height) / 2
        width: Math.max(handleLine.width, 7)
        height: Math.max(handleLine.height, 7)
      }
    }
  }

  //
  // Folded rails.
  //
  DockRail {
    id: leftRail

    edge: "left"
    panes: root.leftPanes
    areaKey: root.settingsKey
    width: visible ? implicitWidth : 0
    visible: root.folded && root.leftPanes.length > 0
    openId: root.openEdge === "left" ? root.currentOf("left") : ""
    anchors { top: parent.top; left: parent.left; bottom: parent.bottom }

    onToggled: (paneId) => root.toggleRail("left", paneId)
  }

  DockRail {
    id: rightRail

    edge: "right"
    panes: root.rightPanes
    areaKey: root.settingsKey
    width: visible ? implicitWidth : 0
    visible: root.folded && root.rightPanes.length > 0
    openId: root.openEdge === "right" ? root.currentOf("right") : ""
    anchors { top: parent.top; right: parent.right; bottom: parent.bottom }

    onToggled: (paneId) => root.toggleRail("right", paneId)
  }

  //
  // Slots. All three always exist; an unused one is hidden, so the splitters never see their
  // child count change.
  //
  SplitView {
    id: split

    handle: splitHandle
    orientation: Qt.Vertical
    objectName: "dock." + root.settingsKey + ".split.vertical"
    anchors { top: parent.top; left: leftRail.right; right: rightRail.left; bottom: parent.bottom }

    onResizingChanged: if (!resizing) root.store()

    SplitView {
      id: sides

      handle: splitHandle
      SplitView.fillHeight: true
      orientation: Qt.Horizontal
      SplitView.minimumHeight: 120
      objectName: "dock." + root.settingsKey + ".split.horizontal"

      onResizingChanged: if (!resizing) root.store()

      Item {
        id: leftSlot

        SplitView.preferredWidth: root.sizeOf("left")
        SplitView.minimumWidth: root.minimumOf("left")
        SplitView.maximumWidth: root.maximumOf("left")
        visible: !root.folded && root.leftPanes.length > 0

        onWidthChanged: if (sides.resizing) root.setSize("left", width)
      }

      Item {
        id: centerSlot

        SplitView.fillWidth: true
        SplitView.minimumWidth: root.folded ? 0 : root.contentMinimum
      }

      Item {
        id: rightSlot

        SplitView.preferredWidth: root.sizeOf("right")
        SplitView.minimumWidth: root.minimumOf("right")
        SplitView.maximumWidth: root.maximumOf("right")
        visible: !root.folded && root.rightPanes.length > 0

        onWidthChanged: if (sides.resizing) root.setSize("right", width)
      }
    }

    Item {
      id: bottomSlot

      visible: root.bottomPanes.length > 0
      SplitView.preferredHeight: root.sizeOf("bottom")
      SplitView.minimumHeight: root.minimumOf("bottom")
      SplitView.maximumHeight: root.maximumOf("bottom")

      onHeightChanged: if (split.resizing) root.setSize("bottom", height)
    }
  }

  //
  // Flyout layer: a folded side stack opens here, over the content; a press beside it closes it.
  //
  Item {
    id: flyout

    anchors.fill: split

    MouseArea {
      anchors.fill: parent
      visible: root.openEdge !== ""
      acceptedButtons: Qt.AllButtons

      onPressed: root.openEdge = ""
    }
  }

  //
  // Stacks. A side stack lives in its slot, or in the flyout layer while the area is folded.
  //
  DockStack {
    id: leftStack

    edge: "left"
    height: parent.height
    floating: root.folded
    panes: root.leftPanes
    areaKey: root.settingsKey
    currentId: root.currentOf("left")
    parent: root.folded ? flyout : leftSlot
    width: root.folded ? root.flyoutSize("left") : parent.width
    visible: root.leftPanes.length > 0 && (!root.folded || root.openEdge === "left")

    onDragCanceled: root.cancelDrag()
    onDragStarted: (paneId) => root.beginDrag(paneId)
    onTabSelected: (paneId) => root.selectPane(paneId)
    onDragEnded: (sceneX, sceneY) => root.endDrag(sceneX, sceneY)
    onDragMoved: (sceneX, sceneY) => root.dragTo(sceneX, sceneY)
  }

  DockStack {
    id: rightStack

    edge: "right"
    height: parent.height
    floating: root.folded
    panes: root.rightPanes
    areaKey: root.settingsKey
    currentId: root.currentOf("right")
    parent: root.folded ? flyout : rightSlot
    x: root.folded ? parent.width - width : 0
    width: root.folded ? root.flyoutSize("right") : parent.width
    visible: root.rightPanes.length > 0 && (!root.folded || root.openEdge === "right")

    onDragCanceled: root.cancelDrag()
    onDragStarted: (paneId) => root.beginDrag(paneId)
    onTabSelected: (paneId) => root.selectPane(paneId)
    onDragEnded: (sceneX, sceneY) => root.endDrag(sceneX, sceneY)
    onDragMoved: (sceneX, sceneY) => root.dragTo(sceneX, sceneY)
  }

  DockStack {
    id: bottomStack

    edge: "bottom"
    topRule: false
    parent: bottomSlot
    anchors.fill: parent
    panes: root.bottomPanes
    areaKey: root.settingsKey
    currentId: root.currentOf("bottom")

    onDragCanceled: root.cancelDrag()
    onDragStarted: (paneId) => root.beginDrag(paneId)
    onTabSelected: (paneId) => root.selectPane(paneId)
    onDragEnded: (sceneX, sceneY) => root.endDrag(sceneX, sceneY)
    onDragMoved: (sceneX, sceneY) => root.dragTo(sceneX, sceneY)
  }

  DockDropOverlay {
    z: 100
    anchors.fill: parent
    hoverEdge: root.hoverEdge
    targets: root.dropTargets
    visible: root.dragId !== ""
  }
}
