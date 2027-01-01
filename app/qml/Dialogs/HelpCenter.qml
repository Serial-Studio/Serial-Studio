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
import QtQuick.Layouts
import QtQuick.Controls

import "../Widgets" as Widgets

Widgets.SmartDialog {
  id: root

  objectName: "helpCenter"

  fixedSize: false
  title: qsTr("Help Center")

  //
  // Direct CSD size hints (bypasses Page implicit-size propagation)
  //
  preferredWidth: layout.implicitWidth
  preferredHeight: layout.implicitHeight

  //
  // Allow resizing and maximizing
  //
  width: 920
  height: 620
  minimumWidth: 720
  minimumHeight: 480
  maximumWidth: 10000
  maximumHeight: 10000

  //
  // Fetch manifest when dialog opens
  //
  onVisibleChanged: {
    if (visible)
      Cpp_HelpCenter.fetchManifest()
  }

  //
  // Reset state on close
  //
  onClosing: {
    searchField.text = ""
    Cpp_HelpCenter.currentIndex = -1
    Cpp_HelpCenter.searchFilter = ""
  }

  //
  // True only while the very first version + manifest fetch is in flight; a
  // version switch keeps the sidebar up and spins in the content pane instead
  //
  property bool fetchingData: Cpp_HelpCenter.loading && Cpp_HelpCenter.versions.length === 0

  dialogContent: ColumnLayout {
    id: layout

    spacing: 12

    //
    // Busy indicator while fetching manifest
    //
    ColumnLayout {
      spacing: 8
      Layout.fillWidth: true
      Layout.fillHeight: true
      visible: root.fetchingData

      Item { Layout.fillHeight: true }

      BusyIndicator {
        running: parent.visible
        Layout.alignment: Qt.AlignHCenter
      }

      Label {
        text: qsTr("Fetching help pages…")
        font: Cpp_Misc_CommonFonts.boldUiFont
        color: Cpp_ThemeManager.colors["text"]
        Layout.alignment: Qt.AlignHCenter
      }

      Item { Layout.fillHeight: true }
    }

    //
    // Warning shown while browsing a version other than the one that matches
    // this build of the application
    //
    Rectangle {
      id: notice

      readonly property color accent: Cpp_ThemeManager.colors["alarm_warning"]

      radius: 8
      border.width: 1
      Layout.fillWidth: true
      implicitHeight: noticeLabel.implicitHeight + 12
      visible: !root.fetchingData && Cpp_HelpCenter.versionNotice !== ""
      color: Qt.rgba(notice.accent.r, notice.accent.g, notice.accent.b, 0.15)
      border.color: Qt.rgba(notice.accent.r, notice.accent.g, notice.accent.b, 0.5)

      Label {
        id: noticeLabel

        anchors.fill: parent
        anchors.margins: 6
        wrapMode: Text.WordWrap
        text: Cpp_HelpCenter.versionNotice
        font: Cpp_Misc_CommonFonts.uiFont
        color: Cpp_ThemeManager.colors["text"]
        verticalAlignment: Text.AlignVCenter
      }
    }

    //
    // Main content area: sidebar + page content
    //
    RowLayout {
      spacing: 12
      Layout.fillWidth: true
      Layout.fillHeight: true
      visible: !root.fetchingData

      //
      // Left sidebar
      //
      ColumnLayout {
        spacing: 8
        Layout.fillHeight: true
        Layout.minimumWidth: 220
        Layout.maximumWidth: 220

        //
        // Documentation version selector
        //
        ComboBox {
          id: versionBox

          objectName: "helpCenter.version"

          Layout.fillWidth: true
          model: Cpp_HelpCenter.versions
          font: Cpp_Misc_CommonFonts.uiFont
          displayText: Cpp_HelpCenter.versionLabel
          currentIndex: Cpp_HelpCenter.versionIndex
          onActivated: (index) => {
            if (count <= 0)
              return

            Cpp_UI_Alarms.playEvent("toggle")
            Cpp_HelpCenter.versionIndex = index
          }

          delegate: ItemDelegate {
            text: modelData.label
            width: versionBox.width
            font: Cpp_Misc_CommonFonts.uiFont
            highlighted: versionBox.highlightedIndex === index
          }
        }

        //
        // Search bar
        //
        Widgets.SearchField {
          id: searchField

          objectName: "helpCenter.search"

          Layout.fillWidth: true
          placeholderText: qsTr("Search…")
          onTextChanged: Cpp_HelpCenter.searchFilter = text
        }

        //
        // Page list with section headers
        //
        Rectangle {
          radius: 8
          border.width: 1
          Layout.fillWidth: true
          Layout.fillHeight: true
          color: Cpp_ThemeManager.colors["groupbox_background"]
          border.color: Cpp_ThemeManager.colors["groupbox_border"]

          ListView {
            id: sidebarList

            objectName: "helpCenter.pages"

            clip: true
            anchors.margins: 5
            anchors.fill: parent
            model: Cpp_HelpCenter.pages
            currentIndex: Cpp_HelpCenter.currentIndex

            section.property: "section"
            section.delegate: Item {
              width: sidebarList.width
              height: sectionLabel.implicitHeight + 12

              Label {
                id: sectionLabel

                y: 8
                anchors.left: parent.left
                anchors.right: parent.right
                anchors.leftMargin: 4
                anchors.rightMargin: 4
                text: section
                LayoutMirroring.enabled: false
                horizontalAlignment: Cpp_Misc_Translator.rtl ? Text.AlignRight : Text.AlignLeft
                font: Cpp_Misc_CommonFonts.customUiFont(0.75, true)
                color: Cpp_ThemeManager.colors["pane_section_label"]
                Component.onCompleted: font.capitalization = Font.AllUppercase
              }
            }

            delegate: Rectangle {
              radius: 5
              width: sidebarList.width
              height: pageLabel.implicitHeight + 8
              color: {
                const ink = Cpp_ThemeManager.colors["text"]
                if (index === Cpp_HelpCenter.currentIndex)
                  return Qt.rgba(ink.r, ink.g, ink.b, 0.14)

                return pageMouse.containsMouse ? Qt.rgba(ink.r, ink.g, ink.b, 0.06) : "transparent"
              }

              Label {
                id: pageLabel

                anchors.left: parent.left
                anchors.right: parent.right
                anchors.margins: 6
                anchors.verticalCenter: parent.verticalCenter
                text: modelData.title
                elide: Text.ElideRight
                LayoutMirroring.enabled: false
                horizontalAlignment: Cpp_Misc_Translator.rtl ? Text.AlignRight : Text.AlignLeft
                font: Cpp_Misc_CommonFonts.uiFont
                color: Cpp_ThemeManager.colors["text"]
              }

              MouseArea {
                id: pageMouse

                hoverEnabled: true
                anchors.fill: parent
                cursorShape: Qt.PointingHandCursor
                onClicked: Cpp_HelpCenter.currentIndex = index
              }
            }
          }
        }
      }

      //
      // Right content area: markdown viewer
      //
      Item {
        Layout.fillWidth: true
        Layout.fillHeight: true

        Rectangle {
          radius: 8
          border.width: 1
          anchors.fill: parent
          color: Cpp_ThemeManager.colors["groupbox_background"]
          border.color: Cpp_ThemeManager.colors["groupbox_border"]
        }

        //
        // Busy indicator while loading
        //
        ColumnLayout {
          spacing: 8
          anchors.centerIn: parent
          visible: Cpp_HelpCenter.loading && Cpp_HelpCenter.pageContent === ""

          BusyIndicator {
            running: parent.visible
            Layout.alignment: Qt.AlignHCenter
          }

          Label {
            text: qsTr("Loading…")
            font: Cpp_Misc_CommonFonts.boldUiFont
            color: Cpp_ThemeManager.colors["text"]
            Layout.alignment: Qt.AlignHCenter
          }
        }

        //
        // Rendered markdown: WebEngine when available, plain rich-text otherwise. Fades via
        // opacity (never visible: false) so the view keeps its layout slot and loads eagerly.
        //
        Loader {
          id: contentLoader

          anchors.margins: 5
          anchors.fill: parent
          enabled: Cpp_HelpCenter.pageContent !== ""
          opacity: Cpp_HelpCenter.pageContent !== "" ? 1 : 0

          Component.onCompleted: {
            contentLoader.setSource(
              Cpp_HasWebEngine
                ? "qrc:/serial-studio.com/gui/qml/Widgets/MarkdownWebView.qml"
                : "qrc:/serial-studio.com/gui/qml/Widgets/MarkdownTextView.qml",
              { "markdown": Qt.binding(function() { return Cpp_HelpCenter.pageContent }) })
          }

          onLoaded: {
            if (Cpp_HasWebEngine && contentLoader.item) {
              contentLoader.item.copyRequested.connect(copyToast.show)
              contentLoader.item.navigationRejected.connect(function(link) {
                var decoded = decodeURIComponent(link)
                if (!Cpp_HelpCenter.navigateToPage(decoded))
                  contentLoader.item.openExternal(decoded)
              })
            }
          }
        }

        //
        // Placeholder when no page selected
        //
        Label {
          anchors.centerIn: parent
          text: qsTr("Select a page from the sidebar")
          visible: !Cpp_HelpCenter.loading && Cpp_HelpCenter.pageContent === "" && Cpp_HelpCenter.currentIndex < 0
          color: Cpp_ThemeManager.colors["placeholder_text"]
          font: Cpp_Misc_CommonFonts.uiFont
        }

        //
        // "Copied to Clipboard" toast notification
        //
        Rectangle {
          id: copyToast

          opacity: 0
          radius: 5
          anchors.bottom: parent.bottom
          anchors.horizontalCenter: parent.horizontalCenter
          anchors.bottomMargin: 24
          width: copyToastLabel.implicitWidth + 24
          height: copyToastLabel.implicitHeight + 12
          color: Cpp_ThemeManager.colors["highlight"]

          function show() {
            copyToast.opacity = 1
            copyToastTimer.restart()
          }

          Label {
            id: copyToastLabel

            anchors.centerIn: parent
            text: qsTr("Copied to Clipboard")
            font: Cpp_Misc_CommonFonts.uiFont
            color: Cpp_ThemeManager.colors["highlighted_text"]
          }

          Timer {
            id: copyToastTimer

            interval: 1500
            onTriggered: copyToast.opacity = 0
          }

          Behavior on opacity {
            NumberAnimation {
              duration: 150
            }
          }
        }
      }
    }

    //
    // Bottom row: View on GitHub + count + close
    //
    RowLayout {
      spacing: 8
      Layout.topMargin: 8
      Layout.fillWidth: true
      visible: !root.fetchingData

      Widgets.IconButton {
        objectName: "helpCenter.viewOnline"

        horizontalPadding: 8
        text: qsTr("View Online")
        Layout.alignment: Qt.AlignVCenter
        icon.source: "qrc:/icons/buttons/website.svg"
        onClicked: Qt.openUrlExternally(Cpp_HelpCenter.onlineUrl())
      }

      Item {
        Layout.fillWidth: true
      }

      Label {
        font: Cpp_Misc_CommonFonts.uiFont
        text: qsTr("%1 pages").arg(Cpp_HelpCenter.count)
        color: Cpp_ThemeManager.colors["placeholder_text"]
      }

      Item {
        Layout.fillWidth: true
      }

      Widgets.IconButton {
        objectName: "helpCenter.close"

        text: qsTr("Close")
        horizontalPadding: 8
        onClicked: root.close()
        Layout.alignment: Qt.AlignVCenter
        icon.source: "qrc:/icons/buttons/close.svg"
      }
    }
  }
}
