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

T.Menu {
  id: root

  padding: 4
  margins: 0
  overlap: 2
  implicitHeight: implicitContentHeight + topPadding + bottomPadding
  implicitWidth: Math.max(160, implicitContentWidth + leftPadding + rightPadding)

  delegate: MenuItem {}

  transformOrigin: T.Popup.TopLeft

  enter: Transition {
    ParallelAnimation {
      NumberAnimation {
        to: 1
        from: 0
        duration: 110
        property: "opacity"
        easing.type: Easing.OutCubic
      }

      NumberAnimation {
        to: 1
        duration: 110
        property: "scale"
        easing.type: Easing.OutCubic
        from: Cpp_Misc_GraphicsBackend.reduceMotion ? 1 : 0.97
      }
    }
  }

  exit: Transition {
    NumberAnimation {
      to: 0
      duration: 80
      property: "opacity"
      easing.type: Easing.OutCubic
    }
  }

  contentItem: ListView {
    clip: true
    model: root.contentModel
    implicitHeight: contentHeight
    currentIndex: root.currentIndex
    interactive: contentHeight > height
    implicitWidth: {
      let w = 0
      for (let i = 0; i < count; ++i) {
        const item = itemAtIndex(i)
        if (item)
          w = Math.max(w, item.implicitWidth)
      }

      return w
    }
  }

  background: Rectangle {
    radius: 8
    border.width: 1
    color: Cpp_ThemeManager.colors["groupbox_background"]
    border.color: Cpp_ThemeManager.colors["groupbox_border"]
  }
}
