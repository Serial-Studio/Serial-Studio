/*
 * Serial Studio
 * https://serial-studio.com/
 *
 * Copyright (C) 2020-2025 Alex Spataru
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
import QtQuick.Window
import QtQuick.Controls

Window {
  id: root

  //
  // Custom properties
  //
  property int titlebarHeight: 0
  property int frameTopInset: 0
  property bool captionOverlay: false
  property bool closeOnEscape: true
  property Item defaultButton: null
  property bool staysOnTop: false
  property bool fixedSize: true
  property bool nativeWindow: true
  property int contentPadding: 16
  property alias dialogContent: contentArea.contentItem
  property color titleColor: Cpp_ThemeManager.colors["text"]
  property color backgroundColor: Cpp_ThemeManager.colors["window"]

  //
  // Tone for an edge-to-edge sidebar: the panel colour where the theme sets it apart from the
  // window, else a wash of the text colour, so the sidebar reads as its own surface on every theme
  //
  readonly property color sidebarPanel: Cpp_ThemeManager.colors["groupbox_background"]
  readonly property color sidebarColor:
    Math.abs(sidebarPanel.hslLightness - backgroundColor.hslLightness) >= 0.03
    ? sidebarPanel : Qt.tint(backgroundColor, Qt.alpha(Cpp_ThemeManager.colors["text"], 0.06))

  //
  // Bare content size (derived dialogs alias their own layout)
  //
  property int preferredWidth: contentArea.implicitWidth
  property int preferredHeight: contentArea.implicitHeight

  //
  // Window sizing: internal padding + titlebar/CSD frame wrap the preferred size
  //
  width: preferredWidth + 2 * contentPadding
  minimumWidth: preferredWidth + 2 * contentPadding
  maximumWidth: fixedSize ? preferredWidth + 2 * contentPadding : 16777215
  height: preferredHeight + contentPadding * 1.50 + titlebarHeight + frameTopInset
  minimumHeight: preferredHeight + contentPadding * 1.50 + titlebarHeight + frameTopInset
  maximumHeight: fixedSize ? preferredHeight + contentPadding * 1.50 + titlebarHeight + frameTopInset : 16777215

  //
  // Configure window flags and seed CSD chrome insets before first show
  //
  Component.onCompleted: {
    var baseType = root.fixedSize ? Qt.Dialog : Qt.Window
    var sizeButtons = root.fixedSize ? 0 : Qt.WindowMinMaxButtonsHint
    var staysOnTopFlag = root.staysOnTop ? Qt.WindowStaysOnTopHint : 0
    root.flags = baseType
        | Qt.CustomizeWindowHint
        | Qt.WindowTitleHint
        | Qt.WindowCloseButtonHint
        | sizeButtons
        | staysOnTopFlag

    if (root.nativeWindow) {
      root.titlebarHeight = Cpp_NativeWindow.titlebarHeight(root)
      root.frameTopInset = Cpp_NativeWindow.frameTopInset(root)
    }
  }

  //
  // Native window integration
  //
  onVisibilityChanged: {
    if (!root.nativeWindow)
      return

    if (visible)
      Cpp_NativeWindow.addWindow(root, root.backgroundColor)
    else
      Cpp_NativeWindow.removeWindow(root)

    root.titlebarHeight = Cpp_NativeWindow.titlebarHeight(root)
    root.frameTopInset = Cpp_NativeWindow.frameTopInset(root)
  }

  //
  // Content entrance: the OS animates the window frame, this settles what is inside it. Hiding
  // snaps the content back to rest, so an interrupted entrance can never leave a blank dialog
  //
  onVisibleChanged: {
    if (root.visible) {
      _entrance.restart()
      return
    }

    _entrance.stop()
    contentArea.opacity = 1
    _entranceShift.y = 0
  }

  ParallelAnimation {
    id: _entrance

    NumberAnimation {
      to: 1
      from: 0
      duration: 180
      target: contentArea
      property: "opacity"
      easing.type: Easing.OutCubic
    }

    NumberAnimation {
      to: 0
      property: "y"
      duration: 220
      target: _entranceShift
      easing.type: Easing.OutCubic
      from: Cpp_Misc_GraphicsBackend.reduceMotion ? 0 : 8
    }
  }

  //
  // Update window colors when theme changes
  //
  Connections {
    target: Cpp_ThemeManager
    function onThemeChanged() {
      if (!root.nativeWindow)
        return

      if (root.visible)
        Cpp_NativeWindow.addWindow(root, root.backgroundColor)
    }
  }

  //
  // Mirror entire scene graph when active language is right-to-left
  //
  WindowMirror {}

  //
  // HDR output stage (spec 0089); dormant unless HDR is enabled and granted. The two window
  // properties are the discovery surface HdrBoost reads through Window.window.
  //
  readonly property bool hdrActive: _hdr.active
  readonly property real hdrHeadroom: _hdr.headroom
  readonly property real hdrBoost: hdrActive
                                   ? Math.min(Cpp_Misc_GraphicsBackend.hdrAutoIntensity,
                                              hdrHeadroom)
                                   : 1

  HdrSurface {
    id: _hdr

    hostWindow: root
  }

  //
  // Enable window dragging via titlebar
  //
  Item {
    height: root.titlebarHeight
    anchors {
      top: parent.top
      left: parent.left
      right: parent.right
    }

    DragHandler {
      target: null
      onActiveChanged: {
        if (active)
          root.startSystemMove()
      }
    }
  }

  //
  // Close shortcut
  //
  Shortcut {
    onActivated: root.dismiss()
    sequences: [StandardKey.Close]
  }

  //
  // What the close shortcut and Escape run; a dialog that must cancel work first overrides it
  //
  function dismiss() {
    root.close()
  }

  //
  // Background
  //
  Rectangle {
    anchors.fill: parent
    color: root.backgroundColor
  }

  //
  // Titlebar text
  //
  Label {
    text: root.title
    anchors.topMargin: 6
    color: root.titleColor
    anchors.top: parent.top
    visible: root.titlebarHeight > 0
    anchors.horizontalCenter: parent.horizontalCenter
    font: Cpp_Misc_CommonFonts.customUiFont(1.07, true)
  }

  //
  // Page container with theme palette
  //
  Page {
    id: contentArea

    padding: 0
    focus: true
    Keys.onEscapePressed: (event) => {
      event.accepted = root.closeOnEscape
      if (root.closeOnEscape)
        root.dismiss()
    }
    Keys.onEnterPressed: (event) => contentArea.activateDefault(event)
    Keys.onReturnPressed: (event) => contentArea.activateDefault(event)

    function activateDefault(event) {
      const button = root.defaultButton
      event.accepted = button !== null && button.enabled && button.visible
      if (event.accepted)
        button.clicked()
    }
    anchors.fill: parent
    anchors.margins: root.contentPadding
    anchors.topMargin: (root.contentPadding / 2) + root.titlebarHeight

    transform: Translate {
      id: _entranceShift
    }

    palette.window: root.backgroundColor
    palette.mid: Cpp_ThemeManager.colors["mid"]
    palette.dark: Cpp_ThemeManager.colors["dark"]
    palette.text: Cpp_ThemeManager.colors["text"]
    palette.base: Cpp_ThemeManager.colors["base"]
    palette.link: Cpp_ThemeManager.colors["link"]
    palette.light: Cpp_ThemeManager.colors["light"]
    palette.shadow: Cpp_ThemeManager.colors["shadow"]
    palette.accent: Cpp_ThemeManager.colors["accent"]
    palette.button: Cpp_ThemeManager.colors["button"]
    palette.midlight: Cpp_ThemeManager.colors["midlight"]
    palette.highlight: Cpp_ThemeManager.colors["highlight"]
    palette.windowText: Cpp_ThemeManager.colors["window_text"]
    palette.brightText: Cpp_ThemeManager.colors["bright_text"]
    palette.buttonText: Cpp_ThemeManager.colors["button_text"]
    palette.toolTipBase: Cpp_ThemeManager.colors["tooltip_base"]
    palette.toolTipText: Cpp_ThemeManager.colors["tooltip_text"]
    palette.linkVisited: Cpp_ThemeManager.colors["link_visited"]
    palette.alternateBase: Cpp_ThemeManager.colors["alternate_base"]
    palette.placeholderText: Cpp_ThemeManager.colors["placeholder_text"]
    palette.highlightedText: Cpp_ThemeManager.colors["highlighted_text"]
  }
}
