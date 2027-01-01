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
  implicitHeight: startupLayout.implicitHeight

  //
  // Width shared by every combo box and field, so the controls line up across the cards
  //
  readonly property int controlWidth: 280

  ColumnLayout {
    id: startupLayout

    spacing: 12
    anchors.fill: parent

    readonly property bool graphicsSection: Cpp_Misc_GraphicsBackend.configurable
                                            || Cpp_Misc_GraphicsBackend.hdrSupported

    //
    // Graphics (hidden where neither the backend nor HDR can be chosen)
    //
    GroupBox {
      Layout.fillWidth: true
      title: qsTr("Graphics")
      visible: startupLayout.graphicsSection

      GridLayout {
        columns: 2
        rowSpacing: 8
        columnSpacing: 12
        anchors.fill: parent

        Label {
          text: qsTr("Rendering Backend")
          Layout.fillWidth: true
          visible: Cpp_Misc_GraphicsBackend.configurable
          color: Cpp_ThemeManager.colors["text"]
        } Widgets.Combo {
          id: _rhiBackend

          objectName: "settings.startup.graphicsBackend"

          Layout.preferredWidth: root.controlWidth
          visible: Cpp_Misc_GraphicsBackend.configurable
          model: Cpp_Misc_GraphicsBackend.availableBackends.map(e => e.label)
          currentIndex: {
            const list = Cpp_Misc_GraphicsBackend.availableBackends
            for (let i = 0; i < list.length; ++i)
              if (list[i].id === Cpp_Misc_GraphicsBackend.currentBackend)
                return i

            return 0
          }

          onActivated: (index) => {
            const list = Cpp_Misc_GraphicsBackend.availableBackends
            if (index < 0 || index >= list.length)
              return

            const id = list[index].id
            if (id === Cpp_Misc_GraphicsBackend.currentBackend)
              return

            Cpp_Misc_GraphicsBackend.currentBackend = id
            Cpp_Misc_GraphicsBackend.promptRestartAndQuit()
          }
        }

        Label {
          text: qsTr("Display Scaling")
          visible: Cpp_Misc_HighDpiScaling.configurable
          color: Cpp_ThemeManager.colors["text"]
        } Widgets.Combo {
          id: _hidpiScaling

          objectName: "settings.startup.highDpiMode"

          Layout.preferredWidth: root.controlWidth
          visible: Cpp_Misc_HighDpiScaling.configurable
          model: Cpp_Misc_HighDpiScaling.availableModes.map(e => e.label)
          currentIndex: {
            const list = Cpp_Misc_HighDpiScaling.availableModes
            for (let i = 0; i < list.length; ++i)
              if (list[i].id === Cpp_Misc_HighDpiScaling.currentMode)
                return i

            return 0
          }

          onActivated: (index) => {
            const list = Cpp_Misc_HighDpiScaling.availableModes
            if (index < 0 || index >= list.length)
              return

            const id = list[index].id
            if (id === Cpp_Misc_HighDpiScaling.currentMode)
              return

            Cpp_Misc_HighDpiScaling.currentMode = id
            Cpp_Misc_HighDpiScaling.promptRestartAndQuit()
          }
        }

        Label {
          text: qsTr("Custom Scale (%)")
          visible: Cpp_Misc_HighDpiScaling.configurable
                   && Cpp_Misc_HighDpiScaling.customSelected
          color: Cpp_ThemeManager.colors["text"]
        } Widgets.SpinBox {
          id: _hidpiPercent

          objectName: "settings.startup.highDpiCustomPercent"

          from: Cpp_Misc_HighDpiScaling.minimumPercent
          to: Cpp_Misc_HighDpiScaling.maximumPercent
          stepSize: 25
          editable: true
          Layout.preferredWidth: root.controlWidth
          value: Cpp_Misc_HighDpiScaling.customPercent
          visible: Cpp_Misc_HighDpiScaling.configurable
                   && Cpp_Misc_HighDpiScaling.customSelected
          onValueModified: {
            if (value === Cpp_Misc_HighDpiScaling.customPercent)
              return

            Cpp_Misc_HighDpiScaling.customPercent = value
            Cpp_Misc_HighDpiScaling.promptRestartAndQuit()
          }

          Connections {
            target: Cpp_Misc_HighDpiScaling
            function onCustomPercentChanged() {
              _hidpiPercent.value = Cpp_Misc_HighDpiScaling.customPercent
            }
          }
        }

        Label {
          Layout.fillWidth: true
          text: qsTr("HDR Output")
          visible: Cpp_Misc_GraphicsBackend.hdrSupported
          color: Cpp_ThemeManager.colors["text"]
        } Widgets.Toggle {
          id: _hdrOutput

          objectName: "settings.startup.hdrEnabled"

          Layout.rightMargin: -8
          Layout.alignment: Qt.AlignRight
          visible: Cpp_Misc_GraphicsBackend.hdrSupported
          checked: Cpp_Misc_GraphicsBackend.hdrEnabled
          palette.highlight: Cpp_ThemeManager.colors["switch_highlight"]
          onCheckedChanged: {
            if (checked !== Cpp_Misc_GraphicsBackend.hdrEnabled) {
              Cpp_Misc_GraphicsBackend.hdrEnabled = checked
              Cpp_Misc_GraphicsBackend.promptRestartAndQuit()
            }
          }

          Connections {
            target: Cpp_Misc_GraphicsBackend
            function onHdrEnabledChanged() {
              _hdrOutput.checked = Cpp_Misc_GraphicsBackend.hdrEnabled
            }
          }
        }

      }
    }

    //
    // System
    //
    GroupBox {
      title: qsTr("System")
      Layout.fillWidth: true

      GridLayout {
        columns: 2
        rowSpacing: 8
        columnSpacing: 12
        anchors.fill: parent

        Label {
          text: qsTr("SIMD Instruction Set")
          Layout.fillWidth: true
          color: Cpp_ThemeManager.colors["text"]
        } Widgets.Combo {
          id: _simdLevel

          objectName: "settings.startup.simdLevel"

          Layout.preferredWidth: root.controlWidth
          model: Cpp_Misc_SimdSettings.availableLevels.map(e => e.label)
          currentIndex: {
            const list = Cpp_Misc_SimdSettings.availableLevels
            for (let i = 0; i < list.length; ++i)
              if (list[i].id === Cpp_Misc_SimdSettings.currentLevel)
                return i

            return 0
          }

          onActivated: (index) => {
            const list = Cpp_Misc_SimdSettings.availableLevels
            if (index < 0 || index >= list.length)
              return

            const id = list[index].id
            if (id === Cpp_Misc_SimdSettings.currentLevel)
              return

            Cpp_Misc_SimdSettings.currentLevel = id
          }
        }

        Label {
          text: qsTr("Reduce Motion")
          color: Cpp_ThemeManager.colors["text"]
        } Widgets.Toggle {
          id: _reduceMotion

          objectName: "settings.startup.reduceMotion"

          Layout.rightMargin: -8
          Layout.alignment: Qt.AlignRight
          checked: Cpp_Misc_GraphicsBackend.reduceMotion
          palette.highlight: Cpp_ThemeManager.colors["switch_highlight"]
          onCheckedChanged: {
            if (checked !== Cpp_Misc_GraphicsBackend.reduceMotion)
              Cpp_Misc_GraphicsBackend.reduceMotion = checked
          }

          Connections {
            target: Cpp_Misc_GraphicsBackend
            function onReduceMotionChanged() {
              _reduceMotion.checked = Cpp_Misc_GraphicsBackend.reduceMotion
            }
          }
        }

        Label {
          color: Cpp_ThemeManager.colors["text"]
          text: qsTr("Apply Performance Hints")
        } Widgets.Toggle {
          id: _performanceMode

          objectName: "settings.startup.performanceMode"

          Layout.rightMargin: -8
          Layout.alignment: Qt.AlignRight
          checked: Cpp_Misc_ModuleManager.performanceMode
          palette.highlight: Cpp_ThemeManager.colors["switch_highlight"]
          onCheckedChanged: {
            if (checked !== Cpp_Misc_ModuleManager.performanceMode)
              Cpp_Misc_ModuleManager.performanceMode = checked
          }

          Connections {
            target: Cpp_Misc_ModuleManager
            function onPerformanceModeChanged() {
              _performanceMode.checked = Cpp_Misc_ModuleManager.performanceMode
            }
          }
        }

        Label {
          color: Cpp_ThemeManager.colors["text"]
          text: qsTr("Keep Display Awake")
        } Widgets.Toggle {
          id: _inhibitIdleSleep

          objectName: "settings.startup.inhibitIdleSleep"

          Layout.rightMargin: -8
          Layout.alignment: Qt.AlignRight
          checked: Cpp_Misc_ModuleManager.inhibitIdleSleep
          palette.highlight: Cpp_ThemeManager.colors["switch_highlight"]
          onCheckedChanged: {
            if (checked !== Cpp_Misc_ModuleManager.inhibitIdleSleep)
              Cpp_Misc_ModuleManager.inhibitIdleSleep = checked
          }

          Connections {
            target: Cpp_Misc_ModuleManager
            function onInhibitIdleSleepChanged() {
              _inhibitIdleSleep.checked = Cpp_Misc_ModuleManager.inhibitIdleSleep
            }
          }
        }

        Label {
          Layout.columnSpan: 2
          Layout.fillWidth: true
          wrapMode: Text.WordWrap
          color: Cpp_ThemeManager.colors["placeholder_text"]
          font: Cpp_Misc_CommonFonts.customUiFont(0.85, false)
          text: qsTr("Runs Serial Studio at a higher priority and keeps the system from slowing it "
                     + "down to save power. Takes effect the next time Serial Studio starts.")
        }

      }
    }

    //
    // Updates and news
    //
    GroupBox {
      Layout.fillWidth: true
      title: qsTr("Updates & News")

      GridLayout {
        columns: 2
        rowSpacing: 8
        columnSpacing: 12
        anchors.fill: parent

        Label {
          Layout.fillWidth: true
          color: Cpp_ThemeManager.colors["text"]
          text: qsTr("Automatically Check for Updates")
        } Widgets.Toggle {
          id: _automaticUpdates

          objectName: "settings.startup.automaticUpdates"

          Layout.rightMargin: -8
          Layout.alignment: Qt.AlignRight
          checked: Cpp_Misc_ModuleManager.automaticUpdates
          palette.highlight: Cpp_ThemeManager.colors["switch_highlight"]
          onCheckedChanged: {
            if (checked !== Cpp_Misc_ModuleManager.automaticUpdates)
              Cpp_Misc_ModuleManager.automaticUpdates = checked
          }

          Connections {
            target: Cpp_Misc_ModuleManager
            function onAutomaticUpdatesChanged() {
              _automaticUpdates.checked = Cpp_Misc_ModuleManager.automaticUpdates
            }
          }
        }

        Label {
          color: Cpp_ThemeManager.colors["text"]
          text: qsTr("Check for Extension Updates")
        } Widgets.Toggle {
          id: _extensionUpdateCheck

          objectName: "settings.startup.extensionUpdateCheck"

          Layout.rightMargin: -8
          Layout.alignment: Qt.AlignRight
          checked: Cpp_ExtensionManager.updateCheckEnabled
          palette.highlight: Cpp_ThemeManager.colors["switch_highlight"]
          onCheckedChanged: {
            if (checked !== Cpp_ExtensionManager.updateCheckEnabled)
              Cpp_ExtensionManager.updateCheckEnabled = checked
          }

          Connections {
            target: Cpp_ExtensionManager
            function onUpdatePolicyChanged() {
              _extensionUpdateCheck.checked = Cpp_ExtensionManager.updateCheckEnabled
            }
          }
        }

        Label {
          color: Cpp_ThemeManager.colors["text"]
          opacity: Cpp_ExtensionManager.updateCheckEnabled ? 1 : 0.5
          text: qsTr("Install Extension Updates Automatically")
        } Widgets.Toggle {
          id: _extensionAutoUpdate

          objectName: "settings.startup.extensionAutomaticUpdates"

          Layout.rightMargin: -8
          Layout.alignment: Qt.AlignRight
          checked: Cpp_ExtensionManager.automaticUpdates
          enabled: Cpp_ExtensionManager.updateCheckEnabled
          palette.highlight: Cpp_ThemeManager.colors["switch_highlight"]
          onCheckedChanged: {
            if (checked !== Cpp_ExtensionManager.automaticUpdates)
              Cpp_ExtensionManager.automaticUpdates = checked
          }

          Connections {
            target: Cpp_ExtensionManager
            function onUpdatePolicyChanged() {
              _extensionAutoUpdate.checked = Cpp_ExtensionManager.automaticUpdates
            }
          }
        }

        Label {
          Layout.columnSpan: 2
          Layout.fillWidth: true
          wrapMode: Text.WordWrap
          color: Cpp_ThemeManager.colors["placeholder_text"]
          font: Cpp_Misc_CommonFonts.customUiFont(0.85, false)
          text: qsTr("Installed extensions and themes are checked when Serial Studio "
                     + "starts, together with application updates. Serial Studio asks "
                     + "before installing them unless automatic installation is enabled.")
        }

      }
    }

    Item {
      Layout.fillHeight: true
    }
  }
}
