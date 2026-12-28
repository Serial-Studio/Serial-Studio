/*
 * Serial Studio
 * https://serial-studio.com/
 *
 * Copyright (C) 2020-2025 Alex Spataru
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

import "../../Widgets" as Widgets
import "../../Commands" as Commands
import "../../Widgets/Docking" as Docking
import "FlowDiagram" as Diagram

Item {
  id: root

  //
  // Zoom state
  //
  property real zoom:    1.0
  property real maxZoom: 3.0
  property real minZoom: 0.25

  //
  // Layout output
  //
  property var  nodes:    []
  property var  arrows:   []
  property real contentW: 0
  property real contentH: 0

  //
  // Collapse state: a map of stable-id node keys (grpfolder:<id>, tblfolder:<id>, grp:<groupId>)
  // whose children are hidden. Seeded from the project file and persisted back as editor UI state.
  //
  property var collapsedKeys: ({})

  function seedCollapseFromModel() {
    collapsedKeys = Object.assign({}, Cpp_JSON_ProjectModel.diagramCollapse)
  }

  //
  // Builder chrome (spec 0134). The three switches ride in the collapse map, so they are
  // remembered with the project. All three start off: only an explicit false shows one.
  //
  property string localKey: ""
  property string selectedKey: ""
  readonly property bool linksVisible: root.collapsedKeys["ui:links"] === false
  readonly property bool paletteVisible: root.collapsedKeys["ui:palette"] === false
  readonly property bool inspectorVisible: root.collapsedKeys["ui:inspector"] === false

  function toggleChrome(name) {
    const next = Object.assign({}, root.collapsedKeys)
    next["ui:" + name] = next["ui:" + name] === false

    root.collapsedKeys = next
    Cpp_JSON_ProjectModel.setDiagramCollapse(next)
    root.reloadDiagram()
  }

  function toggleCollapse(key) {
    const next = Object.assign({}, root.collapsedKeys)
    next[key] = !diagramLayout.isCollapsed(key)

    root.collapsedKeys = next
    Cpp_JSON_ProjectModel.setDiagramCollapse(next)
    root.reloadDiagram()
  }

  //
  // Public interface.
  //
  function reloadDiagram() {
    const diagram = diagramLayout.build(
      Cpp_JSON_ProjectModel.sourcesForDiagram(),
      Cpp_JSON_ProjectModel.groupsForDiagram(),
      Cpp_JSON_ProjectModel.actionsForDiagram(),
      Cpp_JSON_ProjectModel.tablesForDiagram(),
      root.linksVisible ? Cpp_JSON_ProjectModel.linksForDiagram() : []
    )

    root.contentW = diagram.contentW
    root.contentH = diagram.contentH
    root.nodes    = diagram.nodes
    root.arrows   = diagram.arrows

    dragController.cancel()
    dragController.nodes = diagram.nodes
    root.refreshSelection()
    canvas.requestPaint()
  }

  function nodeByKey(key) {
    for (const n of root.nodes)
      if (n.key === key)
        return n

    return null
  }

  //
  // The editor owns the selection; the diagram only mirrors it as a node key, so the
  // highlight follows an add, a move or an undo without tracking ids here.
  //
  function refreshSelection() {
    if (!Cpp_JSON_ProjectEditor.inspecting
        || Cpp_JSON_ProjectEditor.inspectedView === ProjectEditor.ProjectView) {
      if (root.localKey !== "" && root.nodeByKey(root.localKey) === null)
        root.localKey = ""

      root.selectedKey = root.localKey
      return
    }

    const items = Cpp_JSON_ProjectEditor.inspecting
                  ? Cpp_JSON_ProjectEditor.selectedTreeItems() : []
    if (items.length !== 1) {
      root.selectedKey = ""
      return
    }

    const it = items[0]
    let key  = ""
    switch (it.kind) {
    case ProjectEditor.KindSource:        key = "src:" + it.id; break
    case ProjectEditor.KindAction:        key = "act:" + it.id; break
    case ProjectEditor.KindDataset:       key = "ds:" + it.parentId + ":" + it.id; break
    case ProjectEditor.KindOutputWidget:  key = "out:" + it.parentId + ":" + it.id; break
    case ProjectEditor.KindGroup:
      key = root.nodeByKey("opnl:" + it.id) !== null ? "opnl:" + it.id : "grp:" + it.id
      break
    }

    root.selectedKey = key
  }

  //
  // Single click on a node: select it in the editor with the view held, so the inspector
  // shows its form and the page stays on the diagram.
  //
  function inspectNode(node) {
    root.forceActiveFocus()
    if (root.hasForm(node)) {
      root.localKey = ""
      Cpp_JSON_ProjectEditor.inspecting = true
      root.selectInEditor(node, true)
      Cpp_JSON_ProjectEditor.resyncInspection()
    } else {
      Cpp_JSON_ProjectEditor.clearInspection()
      root.localKey = node.key
    }

    root.refreshSelection()
  }

  //
  // Blocks the inspector has a form for. A script, a table or a sink is edited on its own
  // page, so a single click only marks it here and the editor's selection stays put.
  //
  function hasForm(node) {
    return ["source", "group", "dataset", "output", "output-panel", "action",
            "transform", "filter"].indexOf(node.type) !== -1
  }

  function clearSelection() {
    root.localKey = ""
    Cpp_JSON_ProjectEditor.clearInspection()
    root.refreshSelection()
  }

  //
  // Runs one editor command against a node, the way its context menu entry would.
  //
  function runOn(node, commandId) {
    if (node === null || Cpp_JSON_ProjectModel.locked)
      return

    menuController.loadNode(node)
    menuBindings.setTarget(menuController.targetFor(node))
    const behavior = menuModel.binding(commandId)
    if (behavior !== null && behavior.visible !== false && behavior.enabled !== false)
      behavior.run()

    menuBindings.clearTarget()
  }

  //
  // Drag plumbing: the palette and the nodes report the pointer in scene coordinates.
  //
  function dragTo(sceneX, sceneY) {
    const p = root.mapFromItem(null, sceneX, sceneY)
    const c = content.mapFromItem(null, sceneX, sceneY)
    ghost.x = p.x + 14
    ghost.y = p.y + 10
    dragController.hover(c.x / root.zoom, c.y / root.zoom)
  }

  function beginDrag(payload) {
    root.forceActiveFocus()
    dragController.begin(payload)
  }

  function dropAt(sceneX, sceneY) {
    const v = flickable.mapFromItem(null, sceneX, sceneY)
    const c = content.mapFromItem(null, sceneX, sceneY)
    const inside = v.x >= 0 && v.y >= 0 && v.x <= flickable.width && v.y <= flickable.height
    dragController.drop(c.x / root.zoom, c.y / root.zoom, inside)
  }

  function resetZoom() {
    zoom = 1.0
    flickable.contentX = 0
    flickable.contentY = 0
  }

  //
  // Double-click on a node: open its own page. A transform or filter block opens a dialog
  // instead, so the diagram stays.
  //
  function selectNode(node) {
    if (node.type === "transform" || node.type === "filter") {
      root.selectInEditor(node, false)
      return
    }

    if (root.hasForm(node)) {
      Cpp_JSON_ProjectEditor.inspecting = true
      root.selectInEditor(node, true)
      Cpp_JSON_ProjectEditor.leaveInspection()
      return
    }

    Cpp_JSON_ProjectEditor.clearInspection()
    Cpp_JSON_ProjectEditor.inspecting = false
    root.selectInEditor(node, false)
  }

  //
  // `inspecting` is the caller's intent: show the block's form, or open what a double-click
  // opens (the transform and filter dialogs differ).
  //
  function selectInEditor(node, inspecting) {
    switch (node.type) {
      case "source":
        Cpp_JSON_ProjectEditor.selectSource(node.sourceId)
        break
      case "frameparser":
        Cpp_JSON_ProjectEditor.selectFrameParser(node.sourceId)
        break
      case "group":
        Cpp_JSON_ProjectEditor.selectGroup(node.groupId)
        break
      case "dataset":
        Cpp_JSON_ProjectEditor.selectDataset(node.groupId, node.datasetId)
        break
      case "output":
        Cpp_JSON_ProjectEditor.selectOutputWidget(node.groupId, node.widgetId)
        break
      case "output-panel":
        Cpp_JSON_ProjectEditor.selectGroup(node.groupId)
        break
      case "action":
        Cpp_JSON_ProjectEditor.selectAction(node.actionId)
        break
      case "table":
        Cpp_JSON_ProjectEditor.selectUserTable(node.tablePath)
        break
      case "controlscript":
        Cpp_JSON_ProjectEditor.selectControlScript()
        break
      case "transform":
        if (inspecting)
          Cpp_JSON_ProjectEditor.selectDataset(node.groupId, node.datasetId)
        else
          Cpp_JSON_ProjectEditor.openTransformEditorFor(node.groupId, node.datasetId)

        break
      case "filter":
        if (inspecting)
          Cpp_JSON_ProjectEditor.selectDataset(node.groupId, node.datasetId)
        else
          Cpp_JSON_ProjectEditor.openFilterEditorFor(node.groupId, node.datasetId)

        break
      case "mqtt-publisher":
        Cpp_JSON_ProjectEditor.selectMqttPublisher()
        break
    }
  }

  //
  // Geometry engine + its icon vocabulary.
  //
  Diagram.DiagramIcons {
    id: diagramIcons
  }

  Diagram.DiagramLayout {
    id: diagramLayout

    icons: diagramIcons
    collapsedKeys: root.collapsedKeys
  }

  //
  // Reactive connections.
  //
  Connections {
    target: Cpp_JSON_ProjectModel
    function onGroupsChanged()     { root.reloadDiagram() }
    function onGroupDataChanged()  { root.reloadDiagram() }
    function onActionsChanged()    { root.reloadDiagram() }
    function onSourcesChanged()       { root.reloadDiagram() }
    function onTablesChanged()        { root.reloadDiagram() }
    function onTitleChanged()         { root.reloadDiagram() }
    function onControlScriptChanged() { root.reloadDiagram() }
    function onJsonFileChanged()      { root.seedCollapseFromModel(); root.reloadDiagram() }
  }

  //
  // Repaint when the publisher is toggled on/off so the node appears/disappears.
  //
  Loader {
    active: Cpp_CommercialBuild
    sourceComponent: Connections {
      target: Cpp_MQTT_Publisher
      function onConfigurationChanged() { root.reloadDiagram() }
    }
  }

  //
  // Re-flow the diagram when the active language toggles RTL/LTR.
  //
  Connections {
    target: Cpp_Misc_Translator
    function onLanguageChanged() { root.reloadDiagram() }
  }

  //
  // The editor's selection moved (a click here, an add, a move, an undo): mirror it.
  //
  Connections {
    target: Cpp_JSON_ProjectEditor
    function onSelectedTextChanged() { root.refreshSelection() }
    function onInspectionChanged()   { root.refreshSelection() }
  }

  //
  // Keyboard: Delete and duplicate act on the selected block, Escape cancels a drag.
  //
  Keys.onPressed: (event) => {
    if (!root.activeFocus)
      return

    if (event.key === Qt.Key_Escape && dragController.active) {
      dragController.cancel()
      event.accepted = true
      return
    }

    const node = root.selectedKey !== "" ? root.nodeByKey(root.selectedKey) : null
    if (node === null)
      return

    if (event.key === Qt.Key_Delete || event.key === Qt.Key_Backspace) {
      root.runOn(node, "editor.menu.delete")
      event.accepted = true
    } else if (event.key === Qt.Key_D && (event.modifiers & Qt.ControlModifier)) {
      root.runOn(node, "editor.menu.duplicate")
      event.accepted = true
    }
  }

  Component.onCompleted: { seedCollapseFromModel(); reloadDiagram() }
  onVisibleChanged: if (visible) { reloadDiagram(); canvas.requestPaint() }
  onWidthChanged:   if (visible && width > 0) reloadDiagram()
  onHeightChanged:  if (visible && height > 0) reloadDiagram()

  //
  // Dock area (spec 0135): the block palette and the inspector dock around the canvas, which
  // the area adopts as its content. The 1 px lift lays the top rule over the stats bar's.
  //
  Docking.DockArea {
    id: dock

    content: flickable
    anchors.fill: parent
    anchors.topMargin: -1
    settingsKey: "ProjectOverview"
    mirrored: Cpp_Misc_Translator.rtl

    Docking.DockPane {
      minimumSize: 150
      paneId: "palette"
      preferredSize: 172
      defaultEdge: "left"
      title: qsTr("Palette")
      shown: root.paletteVisible
      icon: Cpp_Misc_IconRegistry.icon("editor", "dashboard-widgets", 16)

      Diagram.DiagramPalette {
        id: blockPalette

        anchors.fill: parent
        commandModel: menuModel
        controller: dragController

        onDragCanceled: dragController.cancel()
        onDragStarted: (payload) => root.beginDrag(payload)
        onDragEnded: (sceneX, sceneY) => root.dropAt(sceneX, sceneY)
        onDragMoved: (sceneX, sceneY) => root.dragTo(sceneX, sceneY)
        onAddRequested: (commandId) => dragController.addAt(
                          commandId,
                          root.selectedKey !== "" ? root.nodeByKey(root.selectedKey) : null)
      }
    }

    Docking.DockPane {
      minimumSize: 240
      preferredSize: 320
      paneId: "inspector"
      defaultEdge: "right"
      title: inspector.title
      shown: root.inspectorVisible
      icon: Cpp_Misc_IconRegistry.icon("panes", "details", 16)

      Diagram.DiagramInspector {
        id: inspector

        anchors.fill: parent
      }
    }
  }

  Diagram.DiagramDragController {
    id: dragController

    bindings: menuBindings
    commandModel: menuModel
    nodeTargets: menuController

    onRefused: (reason) => notice.show(reason)
  }

  //
  // Flickable + scaled canvas; the dock area parents and sizes it.
  //
  Flickable {
    id: flickable

    clip: true
    contentWidth:  Math.max(root.contentW * root.zoom, width)
    contentHeight: Math.max(root.contentH * root.zoom, height)
    boundsBehavior: Flickable.StopAtBounds
    ScrollBar.vertical:   ScrollBar { policy: ScrollBar.AsNeeded }
    ScrollBar.horizontal: ScrollBar { policy: ScrollBar.AsNeeded }

    //
    // Ctrl+Wheel -> zoom toward cursor
    //
    WheelHandler {
      acceptedModifiers: Qt.ControlModifier
      onWheel: (ev) => {
        const factor  = ev.angleDelta.y > 0 ? 1.1 : 0.9
        const newZoom = Math.min(root.maxZoom,
                          Math.max(root.minZoom, root.zoom * factor))
        const cx = flickable.contentX + ev.x
        const cy = flickable.contentY + ev.y
        const r  = newZoom / root.zoom
        root.zoom          = newZoom
        flickable.contentX = cx * r - ev.x
        flickable.contentY = cy * r - ev.y
      }
    }

    //
    // Plain wheel -> vertical scroll; Shift+Wheel -> horizontal
    //
    WheelHandler {
      acceptedModifiers: Qt.NoModifier
      onWheel: (ev) => {
        if (ev.modifiers & Qt.ShiftModifier)
          flickable.contentX = Math.max(0,
            Math.min(flickable.contentX - ev.angleDelta.y * 0.5,
                     flickable.contentWidth  - flickable.width))
        else
          flickable.contentY = Math.max(0,
            Math.min(flickable.contentY - ev.angleDelta.y * 0.5,
                     flickable.contentHeight - flickable.height))
      }
    }

    //
    // Middle-button drag -> pan
    //
    MouseArea {
      property real lx: 0
      property real ly: 0
      anchors.fill: parent
      acceptedButtons: Qt.MiddleButton
      cursorShape: pressed ? Qt.ClosedHandCursor : Qt.ArrowCursor
      onPressed:         (m) => { lx = m.x; ly = m.y }
      onPositionChanged: (m) => {
        flickable.contentX -= m.x - lx
        flickable.contentY -= m.y - ly
        lx = m.x; ly = m.y
      }
    }

    //
    // Scaled content item (sized to max(content, viewport) for the bg MouseArea)
    //
    Item {
      id: content

      width:  Math.max(root.contentW * root.zoom, flickable.width)
      height: Math.max(root.contentH * root.zoom, flickable.height)

      //
      // Background: right-click opens the "Add ..." menu, left-click deselects
      //
      MouseArea {
        anchors.fill: parent
        acceptedButtons: Qt.LeftButton | Qt.RightButton
        onClicked: (mouse) => {
          if (mouse.button === Qt.RightButton)
            menuController.openForBackground()
          else
            root.clearSelection()
        }
      }

      //
      // Arrow canvas
      //
      Diagram.DiagramArrows {
        id: canvas

        zoom: root.zoom
        arrows: root.arrows
        anchors.fill: parent
        focusKey: root.selectedKey

        onAvailableChanged: if (available) root.reloadDiagram()
      }

      //
      // Node repeater
      //
      Repeater {
        model: root.nodes

        delegate: Diagram.DiagramNode {
          zoom: root.zoom
          selectedKey: root.selectedKey
          dropId: dragController.hoverId
          pinnedKey: menuController.pinnedKey
          draggable: dragController.allowed && dragController.kindOfNode(modelData) !== ""

          onDragCanceled: dragController.cancel()
          onSelected: (node) => root.inspectNode(node)
          onDragEnded: (sceneX, sceneY) => root.dropAt(sceneX, sceneY)
          onDragMoved: (sceneX, sceneY) => root.dragTo(sceneX, sceneY)
          onDragStarted: (node) => root.beginDrag({
                           "origin": "node", "kind": dragController.kindOfNode(node),
                           "commandId": "", "node": node,
                           "label": node.label || "", "icon": node.icon || ""
                         })
          onActivated: (node) => root.selectNode(node)
          onCollapseToggled: (key) => root.toggleCollapse(key)
          onContextMenuRequested: (node) => menuController.openForNode(node)
        }
      }
    }
  }

  //
  // Drag ghost: owned by the view, never by a node, so a rebuild cannot destroy it mid-drag
  //
  Rectangle {
    id: ghost

    z: 10
    opacity: 0.9
    height: 24
    radius: height / 2
    visible: dragController.active
    width: ghostRow.implicitWidth + 20
    color: Cpp_ThemeManager.colors["highlight"]

    Row {
      id: ghostRow

      spacing: 6
      anchors.centerIn: parent

      Image {
        width: 14
        height: 14
        sourceSize: Qt.size(14, 14)
        visible: source.toString() !== ""
        anchors.verticalCenter: parent.verticalCenter
        source: dragController.active ? dragController.payload.icon : ""
      }

      Text {
        anchors.verticalCenter: parent.verticalCenter
        font: Cpp_Misc_CommonFonts.customUiFont(0.9, false)
        color: Cpp_ThemeManager.colors["highlighted_text"]
        text: dragController.active ? dragController.payload.label : ""
      }
    }
  }

  //
  // Refusal notice: why a drop did nothing
  //
  Rectangle {
    id: notice

    function show(reason) {
      noticeText.text = reason
      notice.visible = true
      noticeTimer.restart()
    }

    z: 9
    radius: 5
    height: 28
    visible: false
    border.width: 1
    width: noticeText.implicitWidth + 24
    color: Cpp_ThemeManager.colors["groupbox_background"]
    border.color: Cpp_ThemeManager.colors["groupbox_border"]
    anchors {
      bottomMargin: 12
      bottom: parent.bottom
      horizontalCenter: parent.horizontalCenter
    }

    Text {
      id: noticeText

      anchors.centerIn: parent
      font: Cpp_Misc_CommonFonts.uiFont
      color: Cpp_ThemeManager.colors["text"]
    }

    Timer {
      id: noticeTimer

      interval: 3500
      onTriggered: notice.visible = false
    }
  }

  //
  // Painter Code Dialog (commercial; resolved on first open)
  //
  Loader {
    id: painterCodeDialog

    active: false
    asynchronous: false
    source: "qrc:/serial-studio.com/gui/qml/ProjectEditor/Dialogs/PainterCodeDialog.qml"

    function showDialog() {
      painterCodeDialog.active = true
      if (painterCodeDialog.item) {
        painterCodeDialog.item.closing.connect(() => painterCodeDialog.active = false)
        painterCodeDialog.item.showDialog()
      }
    }
  }

  //
  // Menu controller (shared state for per-context Menus, no visible: false items)
  //
  Diagram.DiagramMenuController {
    id: menuController

    menu: contextMenu
    bindings: menuBindings
  }

  //
  // Context-menu plumbing: node ids go into the bindings, layout comes from the registry
  // surface for that kind, and mutations run with the current view pinned.
  //
  Commands.ProjectEditorMenuBindings {
    id: menuBindings

    suppressViewChange: true
    onPainterCodeRequested: painterCodeDialog.showDialog()
  }

  Commands.CommandModel {
    id: menuModel

    context: "editor"
    bindingSets: [menuBindings]
  }

  Widgets.CommandMenu {
    id: contextMenu

    model: menuModel
    onClosed: {
      menuBindings.clearTarget()
      menuController.unpin()
    }
  }
}
