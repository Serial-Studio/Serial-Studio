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

//
// A tile that switches one option on or off: an icon, a name and its current state
//
AbstractButton {
  id: root

  property bool showState: true
  property string onText: qsTr("Shown")
  property string offText: qsTr("Hidden")

  padding: 10
  icon.width: 24
  icon.height: 24
  hoverEnabled: true
  Layout.fillWidth: true
  Layout.preferredWidth: 120
  opacity: enabled ? 1 : 0.5
  focusPolicy: Qt.StrongFocus
  Accessible.checked: checked
  Accessible.checkable: showState
  implicitHeight: showState ? 58 : 44
  Accessible.role: showState ? Accessible.CheckBox : Accessible.Button

  onClicked: Cpp_UI_Alarms.playEvent("button")

  ToolTip.delay: 700
  ToolTip.visible: hovered && ToolTip.text !== ""

  background: Rectangle {
    radius: 8
    border.width: root.visualFocus ? 2 : 1
    border.color: {
      if (root.visualFocus)
        return Cpp_ThemeManager.colors["highlight"]

      return root.checked ? Qt.alpha(Cpp_ThemeManager.colors["text"], 0.35)
                          : Cpp_ThemeManager.colors["groupbox_border"]
    }
    color: {
      if (root.checked)
        return Qt.alpha(Cpp_ThemeManager.colors["text"], root.down ? 0.2 : 0.12)

      return root.hovered ? Qt.alpha(Cpp_ThemeManager.colors["text"], 0.06)
                          : Cpp_ThemeManager.colors["groupbox_background"]
    }
  }

  contentItem: RowLayout {
    spacing: 10

    Image {
      source: root.icon.source
      Layout.alignment: Qt.AlignVCenter
      Layout.preferredWidth: root.icon.width
      Layout.preferredHeight: root.icon.height
      sourceSize: Qt.size(root.icon.width, root.icon.height)
    }

    ColumnLayout {
      spacing: 1
      Layout.fillWidth: true

      Label {
        text: root.text
        Layout.fillWidth: true
        elide: Label.ElideRight
        font: Cpp_Misc_CommonFonts.boldUiFont
        color: Cpp_ThemeManager.colors["text"]
      }

      Label {
        Layout.fillWidth: true
        elide: Label.ElideRight
        visible: root.showState
        text: root.checked ? root.onText : root.offText
        font: Cpp_Misc_CommonFonts.customUiFont(0.9, false)
        color: root.checked ? Cpp_ThemeManager.colors["text"]
                            : Cpp_ThemeManager.colors["placeholder_text"]
      }
    }

    Label {
      text: "\u2713"
      visible: root.checked
      Layout.alignment: Qt.AlignVCenter
      color: Cpp_ThemeManager.colors["text"]
      font: Cpp_Misc_CommonFonts.boldUiFont
    }
  }
}
