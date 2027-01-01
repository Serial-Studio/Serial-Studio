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
// The one primary action of a dialog page: filled with the highlight colour, optional spinner
//
PushButton {
  id: root

  property bool busy: false

  opacity: 1
  hoverEnabled: true
  implicitHeight: 42
  font: Cpp_Misc_CommonFonts.customUiFont(1.08, true)

  background: Rectangle {
    radius: 7
    border.width: root.visualFocus ? 2 : 0
    border.color: Cpp_ThemeManager.colors["text"]
    color: {
      const base = Cpp_ThemeManager.colors["highlight"]
      if (!root.enabled)
        return Cpp_ThemeManager.colors["mid"]

      if (root.down)
        return Qt.darker(base, 1.18)

      return root.hovered ? Qt.lighter(base, 1.1) : base
    }
  }

  contentItem: Item {
    implicitHeight: _row.implicitHeight
    implicitWidth: _row.implicitWidth + 24

    RowLayout {
      id: _row

      spacing: 8
      anchors.centerIn: parent

      BusyIndicator {
        padding: 0
        visible: root.busy
        running: root.busy
        Layout.preferredWidth: 20
        Layout.preferredHeight: 20
      }

      IconImage {
        source: root.icon.source
        Layout.preferredWidth: 18
        Layout.preferredHeight: 18
        sourceSize: Qt.size(18, 18)
        color: Cpp_ThemeManager.colors["highlighted_text"]
        visible: !root.busy && root.icon.source.toString().length > 0
      }

      Label {
        text: root.text
        font: root.font
        color: root.enabled ? Cpp_ThemeManager.colors["highlighted_text"]
                            : Cpp_ThemeManager.colors["placeholder_text"]
      }
    }
  }
}
