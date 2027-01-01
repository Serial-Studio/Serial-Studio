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

//
// A plain strip of pill tabs; no frame line, so it sits above a rounded card without joining it
//
T.TabBar {
  id: root

  spacing: 2
  implicitWidth: Math.max(implicitBackgroundWidth + leftInset + rightInset,
                          implicitContentWidth + leftPadding + rightPadding)
  implicitHeight: Math.max(implicitBackgroundHeight + topInset + bottomInset,
                           implicitContentHeight + topPadding + bottomPadding)

  contentItem: ListView {
    spacing: root.spacing
    highlightMoveDuration: 0
    model: root.contentModel
    preferredHighlightBegin: 40
    snapMode: ListView.SnapToItem
    currentIndex: root.currentIndex
    orientation: ListView.Horizontal
    preferredHighlightEnd: width - 40
    boundsBehavior: Flickable.StopAtBounds
    highlightRangeMode: ListView.ApplyRange
    flickableDirection: Flickable.AutoFlickIfNeeded
  }

  background: Item {
    implicitHeight: 21
  }
}
