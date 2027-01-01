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
import QtQuick.Controls.impl

//
// One row of an ActionGroup: a label, an optional one-line explanation and a chevron
//
PushButton {
  id: root

  property string detail
  property bool last: false
  property bool danger: false
  property bool nativeIconColors: false

  opacity: 1
  hoverEnabled: true
  Layout.fillWidth: true
  Accessible.description: detail
  implicitHeight: Math.max(40, _text.implicitHeight + 18)

  background: Rectangle {
    radius: 7
    border.width: root.visualFocus ? 2 : 0
    border.color: Cpp_ThemeManager.colors["highlight"]
    color: {
      if (root.down)
        return Cpp_ThemeManager.colors["mid"]

      return root.hovered ? Cpp_ThemeManager.colors["alternate_base"] : "transparent"
    }

    Rectangle {
      height: 1
      visible: !root.last
      anchors.leftMargin: 14
      anchors.left: parent.left
      anchors.right: parent.right
      anchors.bottom: parent.bottom
      color: Cpp_ThemeManager.colors["groupbox_border"]
    }
  }

  contentItem: RowLayout {
    spacing: 10
    opacity: root.enabled ? 1 : 0.5

    IconImage {
      Layout.leftMargin: 8
      source: root.icon.source
      Layout.preferredWidth: 18
      Layout.preferredHeight: 18
      sourceSize: Qt.size(18, 18)
      visible: root.icon.source.toString().length > 0
      color: root.nativeIconColors ? "transparent"
                                   : root.danger ? Cpp_ThemeManager.colors["alarm"]
                                                 : Cpp_ThemeManager.colors["text"]
    }

    ColumnLayout {
      id: _text

      spacing: 1
      Layout.leftMargin: 8
      Layout.fillWidth: true

      Label {
        text: root.text
        Layout.fillWidth: true
        elide: Label.ElideRight
        color: root.danger ? Cpp_ThemeManager.colors["alarm"] : Cpp_ThemeManager.colors["text"]
      }

      Label {
        text: root.detail
        Layout.fillWidth: true
        wrapMode: Label.WordWrap
        visible: text.length > 0
        color: Cpp_ThemeManager.colors["placeholder_text"]
        font: Cpp_Misc_CommonFonts.customUiFont(0.9, false)
      }
    }

    Label {
      Layout.rightMargin: 8
      text: "\u203A"
      color: Cpp_ThemeManager.colors["placeholder_text"]
      font: Cpp_Misc_CommonFonts.customUiFont(1.3, false)
    }
  }
}
