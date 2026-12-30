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

import QtQuick
import QtQuick.Controls

ToolButton {
  id: root

  //
  // Glyph as "category/name", drawn from the pack chosen under Widget Toolbar Icons whatever icon
  // pack is active elsewhere; the default is a mono pack in the text colour (spec 0115 R23)
  //
  property string glyph: ""

  width: 24
  height: 24
  icon.width: 18
  icon.height: 18
  icon.color: "transparent"
  icon.source: root.glyph !== "" ? Cpp_Misc_IconRegistry.monoIconById(root.glyph, 18) : ""
  onClicked: Cpp_UI_Alarms.playEvent("button")

  //
  // Theme look: "flat" swaps the style's pressed well for the toolbar's checked fill
  //
  readonly property bool flatLook: Cpp_ThemeManager.widgetLooks["toolbutton"] === "flat"

  Binding {
    value: false
    when: root.flatLook
    property: "visible"
    target: root.background
  }

  Rectangle {
    z: -1
    radius: 3
    border.width: 1
    anchors.fill: parent
    visible: root.flatLook
    opacity: {
      const full = Cpp_ThemeManager.colors["toolbar_checked_button_opacity"]
      if (root.checked || root.down)
        return full

      return _mouseArea.containsMouse && root.enabled ? full * 0.4 : 0
    }
    color: Cpp_ThemeManager.colors["toolbar_checked_button_background"]
    border.color: Cpp_ThemeManager.colors["toolbar_checked_button_border"]
    Behavior on opacity { NumberAnimation { duration: 120; easing.type: Easing.OutCubic } }
  }

  ToolTip {
    delay: 700
    parent: root
    text: root.ToolTip.text
    x: _mouseArea.mouseX + 10
    y: _mouseArea.mouseY + 10
    visible: _mouseArea.containsMouse && root.ToolTip.text !== ""
  }

  MouseArea {
    id: _mouseArea

    hoverEnabled: true
    anchors.fill: parent
    acceptedButtons: Qt.NoButton
  }
}
