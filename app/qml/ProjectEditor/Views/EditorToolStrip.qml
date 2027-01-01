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

//
// Secondary toolbar strip shared by the editor list views: a 48 px band under the search
// field whose children are laid out in one row
//
Rectangle {
  id: root

  default property alias content: row.data

  z: 2
  implicitHeight: 48
  Layout.fillWidth: true
  color: Cpp_ThemeManager.colors["groupbox_background"]

  Rectangle {
    height: 1
    width: parent.width
    anchors.bottom: parent.bottom
    color: Cpp_ThemeManager.colors["groupbox_border"]
  }

  RowLayout {
    id: row

    spacing: 4
    anchors {
      leftMargin: 8
      rightMargin: 8
      left: parent.left
      right: parent.right
      verticalCenter: parent.verticalCenter
    }
  }
}
