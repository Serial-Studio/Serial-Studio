/*
 * Serial Studio
 * https://serial-studio.com/
 *
 * Copyright (C) 2020-2026 Alex Spataru
 *
 * SPDX-License-Identifier: GPL-3.0-or-later OR LicenseRef-SerialStudio-Commercial
 */

import QtQuick
import QtQuick.Effects
import QtQuick.Layouts
import QtQuick.Controls

/**
 * @brief A section within a RibbonToolbar.
 *
 * Groups related buttons with a right-side separator.
 * Supports collapsing to a single icon+dropdown when the toolbar is tight.
 */
RowLayout {
  id: root

  spacing: 4
  Layout.alignment: Qt.AlignVCenter

  //
  // Collapse configuration
  //
  property bool collapsed: false
  property bool collapsible: false
  property string collapsedIcon: ""
  property string collapsedText: ""
  property bool compactCollapse: false

  //
  // Priority for collapse ordering (lower = collapses first)
  //
  property int collapsePriority: 0

  //
  // Hide the right separator (for the last section)
  //
  property bool showSeparator: true

  //
  // Resolve the enclosing RibbonToolbar so sections can inherit secondaryToolbar.
  //
  readonly property var parentRibbonToolbar: {
    var p = parent
    while (p) {
      if (p && p.secondaryToolbar !== undefined && p.fadeColor !== undefined)
        return p

      p = p.parent
    }
    return null
  }
  readonly property bool secondaryToolbar: parentRibbonToolbar
                                           ? parentRibbonToolbar.secondaryToolbar
                                           : false

  //
  // Color overrides: defaults flip based on `secondaryToolbar`. Call sites
  // can set any of these explicitly to override.
  //
  property color separatorColor: secondaryToolbar
                                 ? Cpp_ThemeManager.colors["groupbox_border"]
                                 : Cpp_ThemeManager.colors["toolbar_separator"]
  property color collapsedTextColor: secondaryToolbar
                                     ? Cpp_ThemeManager.colors["text"]
                                     : Cpp_ThemeManager.colors["toolbar_text"]
  property color collapsedHoverColor: Cpp_ThemeManager.colors["highlight"]
  property color popupBackgroundColor: secondaryToolbar
                                       ? Cpp_ThemeManager.colors["groupbox_background"]
                                       : Cpp_ThemeManager.colors["toolbar_bottom"]
  property color popupBorderColor: secondaryToolbar
                                   ? Cpp_ThemeManager.colors["groupbox_border"]
                                   : Cpp_ThemeManager.colors["toolbar_border"]

  //
  // Default content
  //
  default property alias content: contentRow.data

  //
  // Width when expanded vs collapsed (for RibbonToolbar math)
  //
  readonly property real expandedWidth: contentRow.implicitWidth + 4 + (showSeparator ? 1 : 0)
  readonly property real collapsedWidth: collapsedBtn.implicitWidth + 4 + (showSeparator ? 1 : 0)

  //
  // Content row: visible when NOT collapsed
  //
  RowLayout {
    id: contentRow

    spacing: 4
    visible: !root.collapsed
    Layout.alignment: Qt.AlignVCenter
  }

  //
  // Collapsed button
  //
  AbstractButton {
    id: collapsedBtn

    Layout.alignment: Qt.AlignVCenter
    visible: root.collapsed && root.collapsible
    implicitWidth: collapsedContent.implicitWidth + 16
    implicitHeight: collapsedContent.implicitHeight + 8
    onClicked: sectionPopup.open()

    opacity: 1

    background: Rectangle {
      radius: 4
      color: collapsedBtn.hovered
             ? Qt.rgba(root.collapsedHoverColor.r,
                       root.collapsedHoverColor.g,
                       root.collapsedHoverColor.b, 0.15)
             : "transparent"
    }

    //
    // Stacked icon-over-label by default; a compact single-row icon+label
    // (for short toolbars, e.g. the 48px console bar) when compactCollapse is set.
    //
    contentItem: Loader {
      id: collapsedContent

      sourceComponent: root.compactCollapse
                       ? compactCollapsedComponent
                       : stackedCollapsedComponent
    }

    Component {
      id: stackedCollapsedComponent

      ColumnLayout {
        spacing: 4

        RowLayout {
          spacing: 4
          Layout.alignment: Qt.AlignHCenter

          Image {
            opacity: 1
            sourceSize: Qt.size(32, 32)
            Layout.alignment: Qt.AlignVCenter
            source: Cpp_Misc_IconRegistry.retint(root.collapsedIcon, root.collapsedTextColor)
          }

          IconButton {
            enabled: false
            iconSize: 12
            background: Item {}
            icon.source: "qrc:/icons/buttons/dropdown.svg"
            icon.color: root.collapsedTextColor
          }
        }

        Label {
          text: root.collapsedText
          color: root.collapsedTextColor
          Layout.alignment: Qt.AlignHCenter
          font: Cpp_Misc_CommonFonts.uiFont
        }
      }
    }

    Component {
      id: compactCollapsedComponent

      RowLayout {
        spacing: 6

        Image {
          opacity: 1
          sourceSize: Qt.size(18, 18)
          Layout.alignment: Qt.AlignVCenter
          source: Cpp_Misc_IconRegistry.retint(root.collapsedIcon, root.collapsedTextColor)
        }

        Label {
          text: root.collapsedText
          color: root.collapsedTextColor
          font: Cpp_Misc_CommonFonts.uiFont
          Layout.alignment: Qt.AlignVCenter
        }

        IconButton {
          enabled: false
          iconSize: 12
          background: Item {}
          icon.source: "qrc:/icons/buttons/dropdown.svg"
          icon.color: root.collapsedTextColor
          Layout.alignment: Qt.AlignVCenter
        }
      }
    }
  }

  //
  // Popup showing the full section content when collapsed
  //
  Popup {
    id: sectionPopup

    transformOrigin: Popup.Top
    enter: PopupEnter {}
    exit: PopupExit {}

    padding: 8
    modal: false
    y: root.height
    closePolicy: Popup.CloseOnEscape | Popup.CloseOnPressOutside

    //
    // Left-align with the collapsed button (mirrored in RTL), then clamp so the
    // popup never spills past a window edge when the section sits near the edge.
    //
    x: {
      var base = Cpp_Misc_Translator.rtl
                 ? collapsedBtn.x + collapsedBtn.width - width
                 : collapsedBtn.x

      var winWidth = root.Window.width
      if (winWidth <= 0)
        return base

      var margin = 8
      var offset = root.mapToItem(null, 0, 0).x
      var maxX = winWidth - margin - width - offset
      var minX = margin - offset
      return Math.max(minX, Math.min(base, maxX))
    }

    background: Item {
      Rectangle {
        id: bgRect

        radius: 6
        opacity: 0.95
        border.width: 1
        anchors.fill: parent
        color: root.popupBackgroundColor
        border.color: root.popupBorderColor

        layer.enabled: Cpp_Misc_GraphicsBackend.effectsEnabled
        layer.effect: MultiEffect {
          shadowBlur: 0.5
          shadowEnabled: true
          shadowVerticalOffset: 4
          shadowHorizontalOffset: 1
          shadowColor: Qt.rgba(0, 0, 0, 0.35)
        }
      }

      Canvas {
        id: arrow

        width: 16
        height: 8
        opacity: 0.95
        x: {
          var center = collapsedBtn.x + collapsedBtn.width / 2 - sectionPopup.x - 8
          return Math.max(4, Math.min(center, parent.width - 20))
        }
        y: -7

        Connections {
          target: Cpp_ThemeManager
          function onThemeChanged() { arrow.requestPaint() }
        }

        Connections {
          target: root
          function onPopupBackgroundColorChanged() { arrow.requestPaint() }
          function onPopupBorderColorChanged()     { arrow.requestPaint() }
        }

        onPaint: {
          var ctx = getContext("2d")
          ctx.clearRect(0, 0, width, height)

          var bg = root.popupBackgroundColor.toString()
          var border = root.popupBorderColor.toString()

          // Outer border triangle
          ctx.beginPath()
          ctx.moveTo(0, height + 1)
          ctx.lineTo(width / 2, 0)
          ctx.lineTo(width, height + 1)
          ctx.closePath()
          ctx.fillStyle = border
          ctx.fill()

          // Inner fill triangle (covers border at bottom to merge with rect)
          ctx.beginPath()
          ctx.moveTo(1.5, height + 1)
          ctx.lineTo(width / 2, 1.5)
          ctx.lineTo(width - 1.5, height + 1)
          ctx.closePath()
          ctx.fillStyle = bg
          ctx.fill()
        }
      }
    }

    contentItem: RowLayout {
      id: popupContent

      spacing: 4
      LayoutMirroring.childrenInherit: true
      LayoutMirroring.enabled: Cpp_Misc_Translator.rtl
    }

    function connectClicks(item) {
      if (item.clicked !== undefined)
        item.clicked.connect(sectionPopup.close)

      if (item.children) {
        for (var i = 0; i < item.children.length; ++i)
          connectClicks(item.children[i])
      }
    }

    function disconnectClicks(item) {
      if (item.clicked !== undefined)
        item.clicked.disconnect(sectionPopup.close)

      if (item.children) {
        for (var i = 0; i < item.children.length; ++i)
          disconnectClicks(item.children[i])
      }
    }

    onAboutToShow: {
      while (contentRow.children.length > 0)
        contentRow.children[0].parent = popupContent

      for (var i = 0; i < popupContent.children.length; ++i)
        connectClicks(popupContent.children[i])
    }

    onClosed: {
      for (var i = 0; i < popupContent.children.length; ++i)
        disconnectClicks(popupContent.children[i])

      while (popupContent.children.length > 0)
        popupContent.children[0].parent = contentRow
    }
  }

  //
  // Right separator (can be hidden for the last section)
  //
  Rectangle {
    width: 1
    Layout.fillHeight: true
    Layout.maximumHeight: 64
    color: root.separatorColor
    visible: root.showSeparator
    Layout.alignment: Qt.AlignVCenter
  }
}
