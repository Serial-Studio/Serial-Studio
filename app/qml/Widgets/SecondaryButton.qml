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
// The flat companion of PrimaryButton: same shape, outlined, with an optional icon
//
PushButton {
  id: root

  property bool danger: false

  readonly property color ink: danger ? Cpp_ThemeManager.colors["alarm"]
                                      : Cpp_ThemeManager.colors["text"]

  opacity: 1
  hoverEnabled: true
  implicitHeight: 32

  background: Rectangle {
    radius: 7
    border.width: root.visualFocus ? 2 : 1
    border.color: root.visualFocus ? Cpp_ThemeManager.colors["highlight"]
                                   : Cpp_ThemeManager.colors["groupbox_border"]
    color: {
      if (root.down)
        return Cpp_ThemeManager.colors["mid"]

      return root.hovered ? Cpp_ThemeManager.colors["alternate_base"]
                          : Cpp_ThemeManager.colors["groupbox_background"]
    }
  }

  contentItem: Item {
    opacity: root.enabled ? 1 : 0.5
    implicitHeight: _row.implicitHeight
    implicitWidth: _row.implicitWidth + 24

    RowLayout {
      id: _row

      spacing: 6
      anchors.centerIn: parent

      IconImage {
        color: root.ink
        source: root.icon.source
        Layout.preferredWidth: 16
        Layout.preferredHeight: 16
        sourceSize: Qt.size(16, 16)
        visible: root.icon.source.toString().length > 0
      }

      Label {
        text: root.text
        font: root.font
        color: root.ink
      }
    }
  }
}
