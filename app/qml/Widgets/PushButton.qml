/*
 * Serial Studio
 * https://serial-studio.com/
 *
 * Copyright (C) 2020-2026 Alex Spataru
 *
 * SPDX-License-Identifier: GPL-3.0-or-later OR LicenseRef-SerialStudio-Commercial
 */

import QtQuick
import QtQuick.Controls

Button {
  id: root

  ToolTip.delay: 700
  opacity: enabled ? 1 : 0.5
  ToolTip.visible: root.hovered && root.ToolTip.text !== ""
  onClicked: Cpp_UI_Alarms.playEvent("button")
}
