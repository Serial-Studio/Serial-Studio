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

T.ProgressBar {
  id: root

  implicitHeight: 6
  implicitWidth: 160

  contentItem: Item {
    Rectangle {
      radius: 3
      height: parent.height
      width: root.indeterminate ? parent.width * 0.3 : root.visualPosition * parent.width
      color: Cpp_ThemeManager.colors["highlight"]

      SequentialAnimation on x {
        loops: Animation.Infinite
        running: root.indeterminate && root.visible

        NumberAnimation {
          from: 0
          duration: 900
          to: root.width * 0.7
          easing.type: Easing.InOutQuad
        }

        NumberAnimation {
          to: 0
          duration: 900
          from: root.width * 0.7
          easing.type: Easing.InOutQuad
        }
      }
    }
  }

  background: Rectangle {
    radius: 3
    color: Cpp_ThemeManager.colors["mid"]
  }
}
