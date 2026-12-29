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
// Menu bar plumbing (spec 0141): tracks which command-owning window was active last and
// resolves a menu node through that window's own CommandModel, never a second copy.
//
QtObject {
  id: root

  //
  // Registered by the hosts. Each model is the one the window's own palette and shortcuts use,
  // so the binding-set order (and with it the body of the shared ids) is the window's.
  //
  property var mainModel: null
  property var mainWindow: null
  property var editorModel: null
  property var editorWindow: null

  //
  // A dialog taking focus must not flip the bar, so the choice follows the last of the two
  // windows that became active instead of the current focus window.
  //
  property bool editorLast: false
  readonly property bool editorActive: root.editorLast && root.editorWindow !== null
                                       && root.editorWindow.visible
  readonly property var activeWindow: root.editorActive ? root.editorWindow : root.mainWindow
  readonly property var activeModel: root.editorActive ? root.editorModel : root.mainModel

  readonly property Connections mainHook: Connections {
    target: root.mainWindow
    function onActiveChanged() {
      if (root.mainWindow.active)
        root.editorLast = false
    }
  }

  readonly property Connections editorHook: Connections {
    target: root.editorWindow
    function onActiveChanged() {
      if (root.editorWindow.active)
        root.editorLast = true
    }
  }

  //
  // Resolves a node against `model`, then `fallback`: {id, behavior, meta} or null. meta is the
  // catalog entry of the id that won, which is not the node's when `anyOf` picked another.
  //
  function resolve(node, model, fallback) {
    const ids = (node.anyOf !== undefined && node.anyOf.length > 0) ? node.anyOf : [node.id]
    const models = [model, fallback]
    for (let m = 0; m < models.length; ++m) {
      if (!models[m])
        continue

      for (let i = 0; i < ids.length; ++i) {
        const behavior = models[m].binding(ids[i])
        if (behavior === null)
          continue

        const meta = ids[i] === node.id ? node : Cpp_UI_CommandRegistry.command(ids[i])
        return { "id": ids[i], "behavior": behavior, "meta": meta }
      }
    }

    return null
  }

  //
  // Menu text: the plain label, plus an ellipsis when the command asks for more before it acts.
  // Added here, after translation, so a toolbar button keeps the plain title.
  //
  function label(node, hit) {
    const meta = hit !== null ? hit.meta : node
    return root.plainLabel(node, hit) + (meta.ellipsis === true ? "\u2026" : "")
  }

  //
  // A binding's own title wins, then the checked title of a toggle that renames itself
  // (Connect / Disconnect), then the catalog title.
  //
  function plainLabel(node, hit) {
    if (hit === null)
      return node.title

    const behavior = hit.behavior
    if (behavior.title !== undefined && behavior.title.length > 0)
      return behavior.title

    if (root.renames(hit.meta) && behavior.checked === true)
      return hit.meta.titleChecked

    return hit.meta.title
  }

  //
  // True for a toggle that swaps its title instead of showing a checkmark.
  //
  function renames(meta) {
    return meta.kind === "toggle" && meta.titleChecked !== undefined
        && meta.titleChecked.length > 0
  }

  //
  // First key sequence of a command, in the portable form menu items accept.
  //
  function sequence(meta) {
    return (meta.sequences !== undefined && meta.sequences.length > 0) ? meta.sequences[0] : ""
  }
}
