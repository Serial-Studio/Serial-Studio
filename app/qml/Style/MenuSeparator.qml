/*
 * Serial Studio
 * https://serial-studio.com/
 *
 * Copyright (C) 2020-2026 Alex Spataru
 *
 * SPDX-License-Identifier: GPL-3.0-or-later OR LicenseRef-SerialStudio-Commercial
 */

import QtQuick
import QtQuick.Templates as T

T.MenuSeparator {
  padding: 4
  implicitHeight: 9
  implicitWidth: 100

  contentItem: Rectangle {
    implicitHeight: 1
    color: Cpp_ThemeManager.colors["groupbox_border"]
  }
}
