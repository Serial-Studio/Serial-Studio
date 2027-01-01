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
// A bordered group of ActionRows
//
Rectangle {
  id: root

  default property alias rows: _rows.data

  radius: 8
  border.width: 1
  Layout.fillWidth: true
  implicitWidth: _rows.implicitWidth + 2
  implicitHeight: _rows.implicitHeight + 2
  color: Cpp_ThemeManager.colors["groupbox_background"]
  border.color: Cpp_ThemeManager.colors["groupbox_border"]

  ColumnLayout {
    id: _rows

    spacing: 0
    anchors.margins: 1
    anchors.fill: parent
  }
}
