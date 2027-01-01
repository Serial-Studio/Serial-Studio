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

import "Settings" as Pages
import "../Widgets" as Widgets

Widgets.SmartDialog {
  id: root

  objectName: "settings"

  //
  // Window options
  //
  title: qsTr("Preferences")

  //
  // Direct CSD size hints (bypasses Page implicit-size propagation)
  //
  contentPadding: 0
  captionOverlay: true
  titleColor: "transparent"
  preferredWidth: layout.implicitWidth
  preferredHeight: layout.implicitHeight

  //
  // Section shown on the right, picked from the sidebar
  //
  property int pageIndex: 0
  onPageIndexChanged: Cpp_UI_Alarms.playEvent("button")

  //
  // One sidebar row: selects the page at `page` in the stack
  //
  component SectionRow: ItemDelegate {
    property int page: 0
    property string iconName: ""
    property string category: "commands"

    topPadding: 6
    icon.width: 20
    icon.height: 20
    bottomPadding: 6
    Layout.fillWidth: true
    icon.color: "transparent"
    focusPolicy: Qt.StrongFocus
    icon.source: Cpp_Misc_IconRegistry.icon(category, iconName, 24)
    onClicked: root.pageIndex = page
    highlighted: root.pageIndex === page
    Keys.onUpPressed: root.stepSection(page, -1)
    Keys.onDownPressed: root.stepSection(page, 1)
    Keys.onPressed: (event) => {
      if (event.key === Qt.Key_Home)
        root.stepSection(-1, 1)
      else if (event.key === Qt.Key_End)
        root.stepSection(sidebar.children.length, -1)
      else
        return

      event.accepted = true
    }

    Rectangle {
      radius: 5
      border.width: 2
      color: "transparent"
      anchors.fill: parent
      visible: parent.visualFocus
      border.color: Cpp_ThemeManager.colors["text"]
    }
  }

  //
  // Keyboard navigation: moves to the nearest visible section from `page` in direction `step`
  // and gives it focus, as the tab bar this sidebar replaced did with the arrow keys
  //
  function stepSection(page, step) {
    for (let target = page + step; target >= 0 && target < sidebar.children.length; target += step) {
      const row = sidebar.children[target]
      if (row.visible && row.page === target) {
        root.pageIndex = target
        row.forceActiveFocus(Qt.TabFocusReason)
        return
      }
    }
  }

  //
  // Window controls
  //
  dialogContent: RowLayout {
    id: layout

    spacing: 0
    anchors.centerIn: parent

    //
    // Sidebar: one row per section
    //
    Rectangle {
      Layout.fillHeight: true
      color: root.sidebarColor
      Layout.preferredWidth: 200

      Rectangle {
        width: parent.width
        color: parent.color
        y: -root.titlebarHeight
        height: root.titlebarHeight
      }

      ColumnLayout {
        id: sidebar

        spacing: 2
        anchors.margins: 10
        anchors.fill: parent

        SectionRow {
          objectName: "settings.page.general"

          page: 0
          iconName: "settings"
          text: qsTr("General")
        }

        SectionRow {
          objectName: "settings.page.startup"

          page: 1
          iconName: "startup"
          text: qsTr("Startup")
        }

        SectionRow {
          objectName: "settings.page.plotting"

          page: 2
          iconName: "plotting"
          text: qsTr("Plotting")
        }

        SectionRow {
          objectName: "settings.page.layout"

          page: 3
          text: qsTr("Layout")
          iconName: "auto-layout"
        }

        SectionRow {
          objectName: "settings.page.taskbar"

          page: 4
          iconName: "taskbar"
          text: qsTr("Taskbar")
        }

        SectionRow {
          objectName: "settings.page.console"

          page: 5
          iconName: "console"
          text: qsTr("Console")
        }

        SectionRow {
          objectName: "settings.page.export"

          page: 6
          iconName: "export"
          text: qsTr("Export")
        }

        SectionRow {
          objectName: "settings.page.sounds"

          page: 7
          text: qsTr("Sounds")
          iconName: "sound-unmute"
        }

        SectionRow {
          objectName: "settings.page.notifications"

          page: 8
          iconName: "notifications"
          text: qsTr("Notifications")
          visible: Cpp_CommercialBuild
        }

        SectionRow {
          objectName: "settings.page.licensing"

          page: 9
          iconName: "key"
          category: "licensing"
          text: qsTr("Licensing")
          visible: Cpp_CommercialBuild
        }

        Item {
          Layout.fillHeight: true
        }
      }

    }

    Rectangle {
      implicitWidth: 1
      Layout.fillHeight: true
      color: Cpp_ThemeManager.colors["groupbox_border"]

      Rectangle {
        width: 1
        color: parent.color
        y: -root.titlebarHeight
        height: root.titlebarHeight
      }
    }

    ColumnLayout {
      spacing: 12
      Layout.margins: 16
      Layout.topMargin: 8

      //
      // Section contents
      //
      StackLayout {
        id: stack

        clip: true
        Layout.fillWidth: true
        Layout.minimumWidth: 480
        currentIndex: root.pageIndex
        implicitHeight: Math.max(
                          generalTab.implicitHeight,
                          startupTab.implicitHeight,
                          plottingTab.implicitHeight,
                          layoutTab.implicitHeight,
                          taskbarTab.implicitHeight,
                          consoleTab.implicitHeight,
                          exportTab.implicitHeight,
                          soundsTab.implicitHeight,
                          Cpp_CommercialBuild ? notificationsTab.implicitHeight : 0,
                          licensingTab.implicitHeight
                          )

        Pages.SettingsGeneralPage {
          id: generalTab
        }

        Pages.SettingsStartupPage {
          id: startupTab
        }

        Pages.SettingsPlottingPage {
          id: plottingTab
        }

        Pages.SettingsLayoutPage {
          id: layoutTab
        }

        Pages.SettingsTaskbarPage {
          id: taskbarTab
        }

        Pages.SettingsConsolePage {
          id: consoleTab
        }

        Pages.SettingsExportPage {
          id: exportTab
        }

        Pages.SettingsSoundsPage {
          id: soundsTab
        }

        Pages.SettingsNotificationsPage {
          id: notificationsTab
        }

        Loader {
          id: licensingTab

          source: "LicensePanel.qml"
          active: Cpp_CommercialBuild
        }
      }

      //
      // Buttons
      //
      RowLayout {
        spacing: 8
        Layout.topMargin: 8
        Layout.fillWidth: true

        Widgets.IconButton {
          objectName: "settings.reset"

          text: qsTr("Reset")
          opacity: enabled ? 1 : 0.5
          icon.source: "qrc:/icons/buttons/refresh.svg"
          onClicked: {
            if (!Cpp_Misc_Utilities.confirmDestructive(
                  qsTr("Reset all preferences?"),
                  qsTr("Every setting returns to its default. Your license is not affected."),
                  qsTr("Reset Preferences")))
              return

            Cpp_ThemeManager.theme = Cpp_ThemeManager.availableThemes.length - 1
            if (Cpp_NativeWindow.csdAvailable)
              Cpp_NativeWindow.csdEnabled = true

            Cpp_API_Server.enabled = false
            Cpp_API_Server.externalConnections = false
            if (Cpp_Misc_GraphicsBackend.configurable)
              Cpp_Misc_GraphicsBackend.currentBackend = 0

            Cpp_Misc_GraphicsBackend.reduceMotion = !Cpp_Misc_GraphicsBackend.effectsEnabled

            if (Cpp_Misc_HighDpiScaling.configurable) {
              Cpp_Misc_HighDpiScaling.currentMode = 1
              Cpp_Misc_HighDpiScaling.customPercent = 100
            }
            Cpp_Misc_ModuleManager.automaticUpdates = true
            Cpp_Misc_ModuleManager.performanceMode = true
            Cpp_Misc_ModuleManager.inhibitIdleSleep = true
            Cpp_UI_Dashboard.plotTimeRange = 10
            Cpp_UI_Dashboard.points = 1000
            Cpp_Misc_TimerEvents.fps = 60
            Cpp_JSON_DeclarationWatch.requestOnConnect = false
            Cpp_UI_Dashboard.autoHideToolbar = false
            Cpp_UI_Dashboard.showActionPanel = true
            Cpp_UI_Dashboard.showAlignmentGuides = false
            Cpp_UI_Dashboard.layoutMargin = 0
            Cpp_UI_Dashboard.layoutSpacing = -1
            Cpp_UI_TaskbarSettings.resetToDefaults()
            Cpp_Console_Handler.fontFamily = Cpp_Misc_CommonFonts.monoFont.family
            Cpp_Console_Handler.fontSize = Cpp_Misc_CommonFonts.monoFont.pointSize
            Cpp_Console_Handler.scrollbackLines = 1000
            Cpp_Console_Handler.echo = true
            Cpp_Console_Handler.showTimestamp = false
            Cpp_Console_Handler.vt100Emulation = true
            Cpp_Console_Handler.ansiColors = true
            Cpp_Console_Handler.dataMode = 0
            Cpp_Console_Handler.displayMode = 0
            Cpp_Console_Handler.lineEnding = 0
            Cpp_Console_Handler.encoding = 0
            Cpp_Console_Handler.checksumMethod = 0
            Cpp_Misc_CommonFonts.widgetFontScale = 1.0
            Cpp_Misc_CommonFonts.widgetFontFamily = Cpp_Misc_CommonFonts.monoFont.family
            Cpp_Notifications.systemNotificationsEnabled = false
            Cpp_Notifications.routeWarningsToNotifications = false
            Cpp_UI_Alarms.resetToDefaults()
            if (Cpp_CommercialBuild)
              Cpp_Image_Export.exportEnabled = false
          }
        }

        Item {
          Layout.fillWidth: true
        }

        Widgets.IconButton {
          objectName: "settings.close"

          text: qsTr("Close")
          onClicked: root.close()
          icon.source: "qrc:/icons/buttons/close.svg"
        }
      }
    }
  }
}
