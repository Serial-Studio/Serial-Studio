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

import "../../Widgets" as Widgets

Item {
  id: root

  Layout.fillWidth: true
  Layout.fillHeight: true
  implicitHeight: generalLayout.implicitHeight

  //
  // Width shared by every combo box and field, so the controls line up across the cards
  //
  readonly property int controlWidth: 280

  ColumnLayout {
    id: generalLayout

    spacing: 12
    anchors.fill: parent

    //
    // Appearance
    //
    GroupBox {
      Layout.fillWidth: true
      title: qsTr("Appearance")

      GridLayout {
        columns: 2
        rowSpacing: 8
        columnSpacing: 12
        anchors.fill: parent

        Label {
          Layout.fillWidth: true
          text: qsTr("Language")
          opacity: enabled ? 1 : 0.5
          enabled: !Cpp_IO_Manager.isConnected
          color: Cpp_ThemeManager.colors["text"]
        } Widgets.Combo {
          objectName: "settings.general.language"

          opacity: enabled ? 1 : 0.5
          enabled: !Cpp_IO_Manager.isConnected
          Layout.preferredWidth: root.controlWidth
          currentIndex: Cpp_Misc_Translator.language
          model: Cpp_Misc_Translator.availableLanguages
          onActivated: {
            Cpp_Misc_Translator.language = currentIndex
          }
        }

        Label {
          text: qsTr("Theme")
          Layout.fillWidth: true
          color: Cpp_ThemeManager.colors["text"]
        } RowLayout {
          spacing: 8
          Layout.fillWidth: false
          Layout.preferredWidth: root.controlWidth

          Widgets.Combo {
            id: _themeCombo

            objectName: "settings.general.theme"

            Layout.fillWidth: true
            currentIndex: Cpp_ThemeManager.theme
            model: Cpp_ThemeManager.availableThemes
            onActivated: {
              Cpp_ThemeManager.theme = currentIndex
            }

            Connections {
              target: Cpp_ThemeManager
              function onThemeChanged() {
                _themeCombo.currentIndex = Cpp_ThemeManager.theme
              }
            }
          }

          Widgets.PushButton {
            objectName: "settings.general.getThemes"

            text: qsTr("Get Themes…")
            Layout.alignment: Qt.AlignVCenter
            onClicked: app.showThemeExtensions()
          }
        }

        Label {
          Layout.fillWidth: true
          text: qsTr("Icon Pack")
          color: Cpp_ThemeManager.colors["text"]
        } Widgets.Combo {
          id: _iconPackCombo

          objectName: "settings.general.iconPack"

          Layout.preferredWidth: root.controlWidth
          currentIndex: Cpp_Misc_IconRegistry.pack
          model: Cpp_Misc_IconRegistry.availablePacks
          onActivated: {
            Cpp_Misc_IconRegistry.pack = currentIndex
          }

          Connections {
            target: Cpp_Misc_IconRegistry
            function onPackChanged() {
              _iconPackCombo.currentIndex = Cpp_Misc_IconRegistry.pack
            }
          }
        }

        Label {
          Layout.fillWidth: true
          text: qsTr("Widget Toolbar Icons")
          color: Cpp_ThemeManager.colors["text"]
        } Widgets.Combo {
          id: _widgetIconPackCombo

          objectName: "settings.general.widgetIconPack"

          Layout.preferredWidth: root.controlWidth
          currentIndex: Cpp_Misc_IconRegistry.widgetPack
          model: Cpp_Misc_IconRegistry.availableWidgetPacks
          onActivated: {
            Cpp_Misc_IconRegistry.widgetPack = currentIndex
          }

          Connections {
            target: Cpp_Misc_IconRegistry
            function onWidgetPackChanged() {
              _widgetIconPackCombo.currentIndex = Cpp_Misc_IconRegistry.widgetPack
            }
          }
        }
      }
    }

    //
    // Window (never on macOS, where the system draws the decorations)
    //
    GroupBox {
      title: qsTr("Window")
      Layout.fillWidth: true
      visible: Qt.platform.os !== "osx" || Cpp_NativeWindow.csdAvailable

      GridLayout {
        columns: 2
        rowSpacing: 8
        columnSpacing: 12
        anchors.fill: parent

        Label {
          Layout.fillWidth: true
          visible: Cpp_NativeWindow.csdAvailable
          text: qsTr("Custom Window Decorations")
          color: Cpp_ThemeManager.colors["text"]
        } Widgets.Toggle {
          objectName: "settings.general.csdEnabled"

          Layout.rightMargin: -8
          Layout.alignment: Qt.AlignRight
          visible: Cpp_NativeWindow.csdAvailable
          checked: Cpp_NativeWindow.csdEnabled
          palette.highlight: Cpp_ThemeManager.colors["switch_highlight"]
          onCheckedChanged: {
            if (checked !== Cpp_NativeWindow.csdEnabled)
              Cpp_NativeWindow.csdEnabled = checked
          }
        }

        Label {
          Layout.columnSpan: 2
          Layout.fillWidth: true
          wrapMode: Text.WordWrap
          visible: Cpp_NativeWindow.csdAvailable
          color: Cpp_ThemeManager.colors["placeholder_text"]
          font: Cpp_Misc_CommonFonts.customUiFont(0.85, false)
          text: qsTr("Window decoration changes apply after restarting %1.").arg(Cpp_AppName)
        }
      }
    }

    //
    // Files
    //
    GroupBox {
      title: qsTr("Files")
      Layout.fillWidth: true

      RowLayout {
        spacing: 12
        anchors.fill: parent

        Label {
          Layout.fillWidth: true
          opacity: enabled ? 1 : 0.5
          text: qsTr("Workspace Folder")
          enabled: !Cpp_IO_Manager.isConnected
          color: Cpp_ThemeManager.colors["text"]
        } RowLayout {
          spacing: 4
          Layout.fillWidth: false
          opacity: enabled ? 1 : 0.5
          enabled: !Cpp_IO_Manager.isConnected
          Layout.preferredWidth: root.controlWidth

          Widgets.LineField {
            objectName: "settings.general.workspacePath"

            readOnly: true
            Layout.fillWidth: true
            Layout.alignment: Qt.AlignVCenter
            text: Cpp_Misc_WorkspaceManager.shortPath
          }

          Widgets.IconButton {
            objectName: "settings.general.browseWorkspace"
            ToolTip.text: qsTr("Choose the workspace folder")

            Layout.fillWidth: false
            Layout.maximumWidth: 24
            Layout.maximumHeight: 24
            Layout.alignment: Qt.AlignVCenter
            onClicked: Cpp_Misc_WorkspaceManager.selectPath()
            icon.source: "qrc:/icons/buttons/open.svg"
          }
        }
      }
    }

    //
    // API server and plugins
    //
    GroupBox {
      Layout.fillWidth: true
      title: qsTr("API & Plugins")

      GridLayout {
        columns: 2
        rowSpacing: 8
        columnSpacing: 12
        anchors.fill: parent

        Label {
          Layout.fillWidth: true
          color: Cpp_ThemeManager.colors["text"]
          text: qsTr("Enable API Server")
        } Widgets.Toggle {
          id: _apiServer

          objectName: "settings.general.apiServerEnabled"

          Layout.rightMargin: -8
          Layout.alignment: Qt.AlignRight
          checked: Cpp_API_Server.enabled
          palette.highlight: Cpp_ThemeManager.colors["switch_highlight"]
          onCheckedChanged: {
            if (checked !== Cpp_API_Server.enabled)
              Cpp_API_Server.enabled = checked
          }

          Connections {
            target: Cpp_API_Server
            function onEnabledChanged() {
              _apiServer.checked = Cpp_API_Server.enabled
            }
          }
        }

        Label {
          Layout.fillWidth: true
          enabled: _apiServer.checked
          opacity: enabled ? 1 : 0.5
          color: Cpp_ThemeManager.colors["text"]
          text: qsTr("API Server Port")
        } Widgets.SpinBox {
          id: _apiPort

          objectName: "settings.general.apiServerPort"

          to: 65535
          from: 1024
          editable: true
          value: Cpp_API_Server.port
          opacity: enabled ? 1 : 0.5
          enabled: _apiServer.checked
          Layout.alignment: Qt.AlignRight
          onValueModified: Cpp_API_Server.port = value
          textFromValue: (value) => String(value)
          valueFromText: (text) => {
            const parsed = parseInt(text, 10)
            return isNaN(parsed) ? value : parsed
          }

          Connections {
            target: Cpp_API_Server
            function onPortChanged() {
              _apiPort.value = Cpp_API_Server.port
            }
          }
        }

        Label {
          Layout.fillWidth: true
          enabled: _apiServer.checked
          opacity: enabled ? 1 : 0.5
          color: Cpp_ThemeManager.colors["text"]
          text: qsTr("Allow External API Connections")
        } Widgets.Toggle {
          id: _apiExternal

          objectName: "settings.general.apiServerExternalConnections"

          Layout.rightMargin: -8
          opacity: enabled ? 1 : 0.5
          enabled: _apiServer.checked
          Layout.alignment: Qt.AlignRight
          checked: Cpp_API_Server.externalConnections
          palette.highlight: Cpp_ThemeManager.colors["switch_highlight"]
          onCheckedChanged: {
            if (checked !== Cpp_API_Server.externalConnections)
              Cpp_API_Server.externalConnections = checked
          }

          Connections {
            target: Cpp_API_Server
            function onExternalConnectionsChanged() {
              _apiExternal.checked = Cpp_API_Server.externalConnections
            }
          }
        }

        Label {
          Layout.fillWidth: true
          opacity: enabled ? 1 : 0.5
          text: qsTr("API Access Token")
          color: Cpp_ThemeManager.colors["text"]
          enabled: _apiServer.checked && Cpp_API_Server.externalConnections
        } RowLayout {
          spacing: 4
          Layout.fillWidth: false
          opacity: enabled ? 1 : 0.5
          Layout.preferredWidth: root.controlWidth
          enabled: _apiServer.checked && Cpp_API_Server.externalConnections

          Widgets.LineField {
            objectName: "settings.general.authToken"

            readOnly: true
            Layout.fillWidth: true
            text: Cpp_API_Server.authToken
            Layout.alignment: Qt.AlignVCenter
          }

          Widgets.IconButton {
            ToolTip.text: qsTr("Generate a new token")
            objectName: "settings.general.regenerateAuthToken"

            Layout.fillWidth: false
            Layout.maximumWidth: 24
            Layout.maximumHeight: 24
            Layout.alignment: Qt.AlignVCenter
            icon.source: "qrc:/icons/buttons/refresh.svg"
            onClicked: Cpp_API_Server.regenerateAuthToken()
          }
        }

        Label {
          Layout.fillWidth: true
          visible: Cpp_GrpcAvailable
          opacity: enabled ? 1 : 0.5
          enabled: _apiServer.checked
          color: Cpp_ThemeManager.colors["text"]
          text: qsTr("Export Protobuf File")
        } Widgets.PushButton {
          objectName: "settings.general.exportProto"

          text: qsTr("Export…")
          visible: Cpp_GrpcAvailable
          opacity: enabled ? 1 : 0.5
          enabled: _apiServer.checked
          Layout.alignment: Qt.AlignRight
          onClicked: {
            if (Cpp_GrpcAvailable && Cpp_GRPC_Server)
              Cpp_GRPC_Server.exportProto()
          }
        }
      }
    }

    Item {
      Layout.fillHeight: true
    }
  }
}
