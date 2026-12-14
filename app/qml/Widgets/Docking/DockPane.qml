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

//
// One dockable pane of a DockArea (spec 0135). The pane is the item that moves between
// stacks, so what is declared inside is built once and keeps its state through a move.
//
Item {
  id: root

  //
  // Identity and caption. The id is the key the saved layout uses, so it never changes.
  //
  property url icon: ""
  property string title: ""
  property string paneId: ""

  //
  // Where the pane sits on a first run ("left", "right" or "bottom") and the size its edge
  // takes then; the limits bind the edge for as long as the pane is docked there.
  //
  property real maximumSize: 0
  property real minimumSize: 120
  property real preferredSize: 240
  property string defaultEdge: "left"

  //
  // Optional caption buttons, shown while the pane is the visible one of its stack.
  //
  property Component actionComponent: null

  //
  // The owner's switch: a pane that is not shown leaves its stack and keeps its place.
  //
  property bool shown: true

  //
  // Set by the area: whether this pane is the visible one of its stack.
  //
  property bool current: false

  signal arrangementChanged()

  anchors.fill: parent
  visible: root.shown && root.current

  onShownChanged: root.arrangementChanged()
}
