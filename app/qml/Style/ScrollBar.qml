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

T.ScrollBar {
  id: root

  padding: 2
  minimumSize: 0.1
  hoverEnabled: true
  visible: policy !== T.ScrollBar.AlwaysOff
  implicitWidth: Math.max(implicitBackgroundWidth + leftInset + rightInset,
                          implicitContentWidth + leftPadding + rightPadding)
  implicitHeight: Math.max(implicitBackgroundHeight + topInset + bottomInset,
                           implicitContentHeight + topPadding + bottomPadding)

  contentItem: Rectangle {
    radius: 3
    implicitWidth: 6
    implicitHeight: 6
    opacity: {
      if (root.size >= 1)
        return 0

      if (root.pressed)
        return 0.9

      if (root.hovered || root.active)
        return 0.6

      return Cpp_NativeWindow.overlayScrollBars ? 0 : 0.3
    }

    Behavior on opacity {
      NumberAnimation {
        duration: 200
      }
    }
    color: Cpp_ThemeManager.colors["placeholder_text"]
  }
}
