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

import SerialStudio

//
// Drag state of the flow diagram (spec 0134): the payload, the block that may take it and
// the model call a drop becomes. The project never changes before the drop.
//
QtObject {
  id: drag

  //
  // Injected plumbing: the menu bindings and command model run palette commands against a
  // drop target, the menu controller turns a diagram node into that target.
  //
  required property var bindings
  required property var commandModel
  required property var nodeTargets

  //
  // Current layout nodes, assigned by the view after each rebuild.
  //
  property var nodes: []

  //
  // The dragged thing: { origin: "palette" | "node", kind, commandId, node, label, icon }.
  //
  property var payload: null
  property string hoverId: ""

  readonly property bool active: payload !== null
  readonly property bool allowed: !Cpp_JSON_ProjectModel.locked

  //
  // Raised when the model refuses a move, with the reason to show.
  //
  signal refused(string reason)

  //
  // Stable id of any node, folders included (they carry a collapse key and no node key).
  //
  function idOf(node) {
    if (!node)
      return ""

    if (node.key !== undefined && node.key !== "")
      return node.key

    return node.collapseKey !== undefined ? node.collapseKey : ""
  }

  //
  // Palette command id -> the kind of block it adds; empty for a command that adds none.
  //
  function kindOfCommand(id) {
    if (id === "editor.menu.addSource") return "source"
    if (id === "editor.menu.addAction") return "action"
    if (id === "editor.menu.addTable") return "table"
    if (id === "editor.menu.addOutput.panel") return "output-panel"
    if (id.indexOf("editor.menu.addGroup.") === 0) return "group"
    if (id.indexOf("editor.menu.addDataset.") === 0) return "dataset"
    if (id.indexOf("editor.menu.addOutput.") === 0) return "output"
    return ""
  }

  //
  // Diagram node -> the kind it moves as; empty for a block that cannot be dragged.
  //
  function kindOfNode(node) {
    const kinds = {
      "group": "group", "dataset": "dataset", "output": "output",
      "output-panel": "output-panel", "action": "action", "table": "table"
    }

    const kind = node ? kinds[node.type] : undefined
    return kind !== undefined ? kind : ""
  }

  function begin(next) {
    if (!drag.allowed || !next || next.kind === "")
      return

    drag.hoverId = ""
    drag.payload = next
  }

  function cancel() {
    drag.payload = null
    drag.hoverId = ""
  }

  //
  // Topmost node containing a point given in unzoomed diagram coordinates.
  //
  function nodeAt(x, y) {
    for (let i = drag.nodes.length - 1; i >= 0; --i) {
      const n = drag.nodes[i]
      if (x >= n.x && x <= n.x + n.w && y >= n.y && y <= n.y + n.h)
        return n
    }

    return null
  }

  //
  // Tracks the pointer; only a node that would take the payload becomes the hover target.
  //
  function hover(x, y) {
    if (!drag.active)
      return

    const node = drag.nodeAt(x, y)
    drag.hoverId = node && drag.accepts(node) ? drag.idOf(node) : ""
  }

  function groupTakesDatasets(groupId) {
    for (const n of drag.nodes)
      if (n.type === "group" && n.groupId === groupId)
        return n.acceptsDatasets === true

    return false
  }

  //
  // Whether `node` may take the current payload. Mirrors the model's own checks so a place
  // that would refuse is never highlighted; the model still has the last word on drop.
  //
  function accepts(node) {
    if (!drag.active || !node)
      return false

    const device = node.type === "source" || node.type === "frameparser"
    if (drag.payload.origin === "palette")
      return drag.acceptsNew(drag.payload.kind, node, device)

    return drag.acceptsMove(node, device, drag.payload.node)
  }

  function acceptsNew(kind, node, device) {
    switch (kind) {
    case "group":
    case "output-panel":
      return device
    case "dataset":
      return device || (node.type === "group" && node.acceptsDatasets === true)
    case "output":
      return node.type === "source" || node.type === "output-panel"
    case "action":
      return node.type === "source"
    }

    return false
  }

  function acceptsMove(node, device, moved) {
    switch (drag.payload.kind) {
    case "dataset":
      if (node.type === "group")
        return node.acceptsDatasets === true && node.groupId !== moved.groupId

      if (node.type !== "dataset")
        return false

      if (node.groupId === moved.groupId)
        return node.datasetId !== moved.datasetId

      return drag.groupTakesDatasets(node.groupId)
    case "group":
      if (device)
        return node.sourceId !== moved.sourceId

      return node.type === "groupfolder"
          || (node.type === "group" && node.groupId !== moved.groupId)
    case "output-panel":
      return device && node.sourceId !== moved.sourceId
    case "output":
      if (node.type === "output-panel")
        return node.groupId !== moved.groupId

      return node.type === "output"
          && (node.groupId !== moved.groupId || node.widgetId !== moved.widgetId)
    case "action":
      if (node.type === "source")
        return node.sourceId !== moved.sourceId

      return node.type === "action" && node.actionId !== moved.actionId
    case "table":
      return node.type === "tablefolder"
    }

    return false
  }

  //
  // Ends the drag over a point; `inside` is false when the pointer left the diagram.
  //
  function drop(x, y, inside) {
    if (!drag.active)
      return

    const dropped = drag.payload
    const node    = inside ? drag.nodeAt(x, y) : null
    const taken   = node !== null && drag.accepts(node)
    drag.cancel()

    if (!inside || (node !== null && !taken))
      return

    if (dropped.origin === "palette")
      drag.add(dropped.commandId, taken ? node : null)
    else if (taken)
      drag.move(dropped, node)
  }

  //
  // Runs a palette command against a block, or against the project when `node` is null;
  // the same path a right-click menu entry takes, so the edition gate sees it unchanged.
  //
  function add(commandId, node) {
    if (!drag.allowed)
      return

    const behavior = drag.commandModel.binding(commandId)
    if (behavior === null || behavior.enabled === false)
      return

    if (node !== null) {
      drag.nodeTargets.loadNode(node)
      drag.bindings.setTarget(drag.nodeTargets.targetFor(node))
    } else {
      drag.nodeTargets.resetNode()
      drag.bindings.setTarget({ "kind": ProjectEditor.KindProjectRoot, "id": -1 })
    }

    Cpp_JSON_ProjectEditor.inspecting = true
    behavior.run()
    drag.bindings.clearTarget()
  }

  //
  // Click-to-add: under `node` when it takes that kind of block, at the project otherwise.
  //
  function addAt(commandId, node) {
    const device = node !== null && (node.type === "source" || node.type === "frameparser")
    const takes  = node !== null
                   && drag.acceptsNew(drag.kindOfCommand(commandId), node, device)
    drag.add(commandId, takes ? node : null)
  }

  //
  // Turns a drop of an existing block into its model call and reports a refusal.
  //
  function move(dropped, node) {
    const moved = dropped.node
    const model = Cpp_JSON_ProjectModel
    let reason  = ""

    switch (dropped.kind) {
    case "dataset":
      if (node.type === "dataset" && node.groupId === moved.groupId)
        model.moveDataset(moved.groupId, moved.datasetId, node.datasetId)
      else
        reason = model.moveDatasetToGroup(moved.groupId, moved.datasetId, node.groupId,
                                          node.type === "dataset" ? node.datasetId : 1e6)

      break
    case "group":
      if (node.type === "groupfolder")
        model.moveGroupToFolder(moved.groupId, node.folderId)
      else if (node.type === "group")
        model.moveGroup(moved.groupId, node.groupId)
      else
        reason = model.moveGroupToSource(moved.groupId, node.sourceId)

      break
    case "output-panel":
      reason = model.moveGroupToSource(moved.groupId, node.sourceId)

      break
    case "output":
      if (node.type === "output" && node.groupId === moved.groupId)
        model.moveOutputWidget(moved.groupId, moved.widgetId, node.widgetId)
      else
        reason = model.moveOutputWidgetToPanel(moved.groupId, moved.widgetId, node.groupId,
                                               node.type === "output" ? node.widgetId : 1e6)

      break
    case "action":
      if (node.type === "action")
        model.moveAction(moved.actionId, node.actionId)
      else
        reason = model.moveActionToSource(moved.actionId, node.sourceId)

      break
    case "table":
      model.moveTableToFolder(moved.tablePath, node.folderId)

      break
    }

    if (reason !== undefined && reason !== "")
      drag.refused(reason)
  }
}
