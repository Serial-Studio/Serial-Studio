/*
 * Serial Studio
 * https://serial-studio.com/
 *
 * Copyright (C) 2020-2026 Alex Spataru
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

import SerialStudio

QtObject {
  id: root

  //
  // Host references supplied by MainWindow; entries stay hidden or disabled
  // via their own guards until each ref is assigned.
  //
  property var dashboard: null
  property var mwPalette: null
  property bool dashboardVisible: false

  //
  // Shared with the Toolbar driver buttons: only one bus may bind while a
  // multi-source ProjectFile is loaded.
  //
  readonly property bool driverSelectionEnabled: app.ioEnabled
      && (Cpp_AppState.operationMode !== SerialStudio.ProjectFile
          || Cpp_JSON_ProjectModel.sourceCount <= 1)

  //
  // Command id -> behavior entry, consumed by CommandModel.join().
  //
  readonly property var map: ({
    "app.projectEditor": root.cmdAppProjectEditor,
    "project.open": root.cmdProjectOpen,
    "csv.open": root.cmdCsvOpen,
    "mdf4.open": root.cmdMdf4Open,
    "app.deploy": root.cmdAppDeploy,
    "app.extensions": root.cmdAppExtensions,
    "app.examples": root.cmdAppExamples,
    "app.about": root.cmdAppAbout,
    "app.problems": root.cmdAppProblems,
    "app.connectionDiagnostics": root.cmdAppConnectionDiagnostics,
    "app.remoteAttach": root.cmdAppRemoteAttach,
    "app.macros": root.cmdAppMacros,
    "app.deepwiki": root.cmdAppDeepwiki,
    "app.quit": root.cmdAppQuit,
    "license.activate": root.cmdLicenseActivate,
    "mode.quickPlot": root.cmdModeQuickPlot,
    "quickplot.saveAsProject": root.cmdQuickPlotSaveAsProject,
    "mode.consoleOnly": root.cmdModeConsoleOnly,
    "mode.projectFile": root.cmdModeProjectFile,
    "io.toggleConnection": root.cmdIoToggleConnection,
    "palette.open": root.cmdPaletteOpen,
    "dashboard.startMenu": root.cmdDashboardStartMenu,
    "dashboard.focusSearch": root.cmdDashboardFocusSearch,
    "workspace.next": root.cmdWorkspaceNext,
    "workspace.previous": root.cmdWorkspacePrevious,
    "window.closeActive": root.cmdWindowCloseActive,
    "window.minimizeActive": root.cmdWindowMinimizeActive,
    "window.clearActive": root.cmdWindowClearActive,
    "dashboard.autoLayout": root.cmdDashboardAutoLayout,
    "dashboard.freeze": root.cmdDashboardFreeze,
    "driver.uart": root.cmdDriverUart,
    "driver.audio": root.cmdDriverAudio,
    "driver.usb": root.cmdDriverUsb,
    "driver.network": root.cmdDriverNetwork,
    "driver.modbus": root.cmdDriverModbus,
    "driver.hid": root.cmdDriverHid,
    "driver.bluetooth": root.cmdDriverBluetooth,
    "driver.canbus": root.cmdDriverCanbus,
    "driver.process": root.cmdDriverProcess,
    "driver.opcua": root.cmdDriverOpcUa,
    "driver.s7": root.cmdDriverS7,
    "driver.ethernetip": root.cmdDriverEthernetIp,
    "driver.iec104": root.cmdDriverIec104,
    "alarms.acknowledge": root.cmdAlarmsAcknowledge,
    "alarms.silence": root.cmdAlarmsSilence,
    "alarms.reset": root.cmdAlarmsReset,
    "alarms.test": root.cmdAlarmsTest,
    "alarms.mute": root.cmdAlarmsMute,
    "edit.cut": root.cmdEditCut,
    "edit.copy": root.cmdEditCopy,
    "edit.paste": root.cmdEditPaste,
    "edit.selectAll": root.cmdEditSelectAll,
    "window.minimize": root.cmdWindowMinimize,
    "window.zoom": root.cmdWindowZoom,
    "window.closeFocused": root.cmdWindowCloseFocused,
    "window.bringAllToFront": root.cmdWindowBringAllToFront,
    "app.menuBar": root.cmdAppMenuBar
  })

  //
  // Toolbar / ribbon actions (MainWindowActions.qml).
  //
  readonly property QtObject cmdAppProjectEditor: QtObject {
    readonly property bool visible: !app.runtimeMode
    function run() { app.showProjectEditor() }
  }

  readonly property QtObject cmdProjectOpen: QtObject {
    readonly property bool visible: !app.runtimeMode
    readonly property bool enabled: !Cpp_IO_Manager.isConnected
    function run() {
      Cpp_AppState.requestOperationMode(SerialStudio.ProjectFile)
      Cpp_JSON_ProjectModel.openJsonFile()
    }
  }

  readonly property QtObject cmdCsvOpen: QtObject {
    readonly property bool visible: !app.runtimeMode
    readonly property bool enabled: !app.runtimeMode && !Cpp_CSV_Player.isOpen
        && !Cpp_IO_Manager.isConnected
    function run() { Cpp_CSV_Player.openFile() }
  }

  readonly property QtObject cmdMdf4Open: QtObject {
    readonly property bool visible: !app.runtimeMode
    readonly property bool enabled: !app.runtimeMode && !Cpp_MDF4_Player.isOpen
        && !Cpp_IO_Manager.isConnected
    function run() { Cpp_MDF4_Player.openFile() }
  }

  readonly property QtObject cmdAppDeploy: QtObject {
    readonly property bool visible: !app.runtimeMode
    function run() { app.showShortcutGenerator() }
  }

  readonly property QtObject cmdAppExtensions: QtObject {
    function run() { app.showExtensionManager() }
  }

  readonly property QtObject cmdAppExamples: QtObject {
    function run() { app.showExamplesBrowser() }
  }

  readonly property QtObject cmdAppAbout: QtObject {
    function run() { app.showAboutDialog() }
  }

  readonly property QtObject cmdAppProblems: QtObject {
    readonly property bool visible: !app.runtimeMode
    function run() { app.showProblemCenter() }
  }

  readonly property QtObject cmdAppConnectionDiagnostics: QtObject {
    readonly property bool visible: !app.runtimeMode
    readonly property bool enabled: !Cpp_Misc_ConnectionDiagnostics.running
    function run() { app.runConnectionDiagnostics() }
  }

  //
  // Remote attach stays reachable while attached: the same entry is how a
  // viewer gets back to the dialog to detach.
  //
  readonly property QtObject cmdAppRemoteAttach: QtObject {
    readonly property bool visible: !app.runtimeMode
    function run() { app.showRemoteAttach() }
  }

  readonly property QtObject cmdAppMacros: QtObject {
    readonly property bool visible: !app.runtimeMode
    function run() { app.showMacros() }
  }

  readonly property QtObject cmdAppDeepwiki: QtObject {
    function run() { Qt.openUrlExternally("https://deepwiki.com/Serial-Studio/Serial-Studio") }
  }

  readonly property QtObject cmdAppQuit: QtObject {
    readonly property bool visible: app.runtimeMode
    function run() { app.quitApplication() }
  }

  readonly property QtObject cmdLicenseActivate: QtObject {
    readonly property bool visible: Cpp_CommercialBuild
    function run() { app.showLicenseDialog() }
  }

  //
  // Operation-mode switches; checked marks the active mode, disabled while connected.
  //
  readonly property QtObject cmdModeQuickPlot: QtObject {
    readonly property bool enabled: !Cpp_IO_Manager.isConnected
    readonly property bool checked: Cpp_AppState.operationMode === SerialStudio.QuickPlot
    function run() { Cpp_AppState.operationMode = SerialStudio.QuickPlot }
  }

  //
  // Quick Plot to project conversion (spec 0100 R8); needs a live Quick Plot structure.
  //
  readonly property QtObject cmdQuickPlotSaveAsProject: QtObject {
    readonly property bool visible: !app.runtimeMode
    readonly property bool enabled: Cpp_AppState.operationMode === SerialStudio.QuickPlot
        && Cpp_IO_Manager.isConnected
    readonly property string tooltip: {
      if (Cpp_AppState.operationMode !== SerialStudio.QuickPlot)
        return qsTr("Available in Quick Plot mode")

      if (!Cpp_IO_Manager.isConnected)
        return qsTr("Connect and receive at least one line of data first")

      return qsTr("Turn the running Quick Plot session into a project you can edit")
    }
    function run() { Cpp_JSON_ProjectModel.saveQuickPlotAsProject() }
  }

  readonly property QtObject cmdModeConsoleOnly: QtObject {
    readonly property bool enabled: !Cpp_IO_Manager.isConnected
    readonly property bool checked: Cpp_AppState.operationMode === SerialStudio.ConsoleOnly
    function run() { Cpp_AppState.operationMode = SerialStudio.ConsoleOnly }
  }

  readonly property QtObject cmdModeProjectFile: QtObject {
    readonly property bool enabled: !Cpp_IO_Manager.isConnected
    readonly property bool checked: Cpp_AppState.operationMode === SerialStudio.ProjectFile
    function run() { Cpp_AppState.operationMode = SerialStudio.ProjectFile }
  }

  //
  // Connect/disconnect toggle (Toolbar.qml), incl. the MainWindow fallback.
  //
  readonly property QtObject cmdIoToggleConnection: QtObject {
    readonly property bool checked: Cpp_IO_Manager.isConnected
    readonly property bool visible: !Cpp_CommercialBuild || app.proVersion
                                    || Cpp_IO_Manager.isConnected
    readonly property bool enabled: (Cpp_IO_Manager.isConnected || Cpp_IO_Manager.configurationOk)
        && !Cpp_CSV_Player.isOpen && !Cpp_MDF4_Player.isOpen && !app.sessionPlayerOpen
        && !Cpp_API_Mirror.attached
    readonly property string tooltip: {
      if (Cpp_API_Mirror.attached)
        return qsTr("A remote dashboard is attached. Detach it to connect a device.")

      if (Cpp_CSV_Player.isOpen || Cpp_MDF4_Player.isOpen || app.sessionPlayerOpen)
        return qsTr("A file is being played back. Close it to connect a device.")

      if (!Cpp_IO_Manager.isConnected && !Cpp_IO_Manager.configurationOk)
        return qsTr("Select a device in Device Setup and complete its settings to connect.")

      return qsTr("Connect or disconnect from the configured device")
    }
    function run() {
      if (typeof mainWindow !== "undefined" && mainWindow.userToggleConnection)
        mainWindow.userToggleConnection()
      else
        Cpp_IO_Manager.toggleConnection()
    }
  }

  //
  // Palette and dashboard-pane delegation (MainWindow.qml shortcut bodies);
  // each null-guards the dashboard host ref.
  //
  readonly property QtObject cmdPaletteOpen: QtObject {
    function run() {
      if (root.mwPalette)
        root.mwPalette.toggle()
      else if (root.dashboard)
        root.dashboard.openWorkspaceSwitcher()
    }
  }

  readonly property QtObject cmdDashboardStartMenu: QtObject {
    readonly property bool enabled: root.dashboardVisible
    function run() { if (root.dashboard) root.dashboard.toggleStartMenu() }
  }

  readonly property QtObject cmdDashboardFocusSearch: QtObject {
    readonly property bool enabled: root.dashboardVisible && Cpp_UI_TaskbarSettings.searchEnabled
    function run() { if (root.dashboard) root.dashboard.focusTaskbarSearch() }
  }

  readonly property QtObject cmdWorkspaceNext: QtObject {
    readonly property bool enabled: root.dashboardVisible
    function run() { if (root.dashboard) root.dashboard.cycleWorkspace(+1) }
  }

  readonly property QtObject cmdWorkspacePrevious: QtObject {
    readonly property bool enabled: root.dashboardVisible
    function run() { if (root.dashboard) root.dashboard.cycleWorkspace(-1) }
  }

  readonly property QtObject cmdWindowCloseActive: QtObject {
    readonly property bool enabled: root.dashboardVisible
    function run() { if (root.dashboard) root.dashboard.closeActiveWindow() }
  }

  readonly property QtObject cmdWindowMinimizeActive: QtObject {
    readonly property bool enabled: root.dashboardVisible
    function run() { if (root.dashboard) root.dashboard.minimizeActiveWindow() }
  }

  readonly property QtObject cmdWindowClearActive: QtObject {
    readonly property bool enabled: root.dashboardVisible
    function run() { if (root.dashboard) root.dashboard.clearActiveWindow() }
  }

  readonly property QtObject cmdDashboardAutoLayout: QtObject {
    readonly property bool enabled: root.dashboardVisible
    function run() { if (root.dashboard) root.dashboard.toggleAutoLayout() }
  }

  readonly property QtObject cmdDashboardFreeze: QtObject {
    readonly property bool enabled: root.dashboardVisible
    function run() { if (root.dashboard) root.dashboard.toggleFreeze() }
  }

  //
  // Driver toggles (Toolbar.qml); enabled state is shared via
  // driverSelectionEnabled.
  //
  component DriverCommand: QtObject {
    required property int bus
    required property bool allowed
    readonly property bool enabled: allowed && bus >= 0
    readonly property bool checked: Cpp_IO_Manager.busType === bus
    function run() { if (bus >= 0) Cpp_IO_Manager.busType = bus }
  }

  readonly property QtObject cmdDriverUart: DriverCommand { bus: SerialStudio.UART; allowed: root.driverSelectionEnabled }
  readonly property QtObject cmdDriverAudio: DriverCommand { bus: SerialStudio.Audio ?? -1; allowed: root.driverSelectionEnabled }
  readonly property QtObject cmdDriverUsb: DriverCommand { bus: SerialStudio.RawUsb ?? -1; allowed: root.driverSelectionEnabled }
  readonly property QtObject cmdDriverNetwork: DriverCommand { bus: SerialStudio.Network; allowed: root.driverSelectionEnabled }
  readonly property QtObject cmdDriverModbus: DriverCommand { bus: SerialStudio.ModBus ?? -1; allowed: root.driverSelectionEnabled }
  readonly property QtObject cmdDriverHid: DriverCommand { bus: SerialStudio.HidDevice ?? -1; allowed: root.driverSelectionEnabled }
  readonly property QtObject cmdDriverBluetooth: DriverCommand { bus: SerialStudio.BluetoothLE; allowed: root.driverSelectionEnabled }
  readonly property QtObject cmdDriverCanbus: DriverCommand { bus: SerialStudio.CanBus ?? -1; allowed: root.driverSelectionEnabled }
  readonly property QtObject cmdDriverProcess: DriverCommand { bus: SerialStudio.Process ?? -1; allowed: root.driverSelectionEnabled }
  readonly property QtObject cmdDriverOpcUa: DriverCommand { bus: SerialStudio.OpcUa ?? -1; allowed: root.driverSelectionEnabled }
  readonly property QtObject cmdDriverS7: DriverCommand { bus: SerialStudio.S7 ?? -1; allowed: root.driverSelectionEnabled }
  readonly property QtObject cmdDriverEthernetIp: DriverCommand { bus: SerialStudio.EthernetIp ?? -1; allowed: root.driverSelectionEnabled }
  readonly property QtObject cmdDriverIec104: DriverCommand { bus: SerialStudio.Iec104 ?? -1; allowed: root.driverSelectionEnabled }

  //
  // Aural alerts (spec 0087): the ISA-18.1 operator actions on the root-owned annunciator.
  //
  readonly property QtObject cmdAlarmsAcknowledge: QtObject {
    readonly property bool enabled: Cpp_UI_Alarms.unacknowledgedCount > 0
    function run() { Cpp_UI_Alarms.acknowledge() }
  }

  readonly property QtObject cmdAlarmsSilence: QtObject {
    readonly property bool enabled: Cpp_UI_Alarms.sounding
    function run() { Cpp_UI_Alarms.silence() }
  }

  readonly property QtObject cmdAlarmsReset: QtObject {
    readonly property bool enabled: Cpp_UI_Alarms.highestPriority >= 0
    function run() { Cpp_UI_Alarms.reset() }
  }

  readonly property QtObject cmdAlarmsTest: QtObject {
    readonly property bool enabled: !Cpp_UI_Alarms.testing
    function run() { Cpp_UI_Alarms.test() }
  }

  readonly property QtObject cmdAlarmsMute: QtObject {
    readonly property bool checked: Cpp_UI_Alarms.muted
    function run() { Cpp_UI_Alarms.muted = !Cpp_UI_Alarms.muted }
  }

  //
  // Menu bar entries (spec 0141). The Edit items hand the standard key to whatever holds
  // focus, so they work on any text control; they exist only in the native macOS bar.
  //
  component EditCommand: QtObject {
    required property string action
    function run() { Cpp_NativeWindow.sendEditKey(action) }
  }

  readonly property QtObject cmdEditCut: EditCommand { action: "cut" }
  readonly property QtObject cmdEditCopy: EditCommand { action: "copy" }
  readonly property QtObject cmdEditPaste: EditCommand { action: "paste" }
  readonly property QtObject cmdEditSelectAll: EditCommand { action: "selectAll" }

  readonly property QtObject cmdWindowMinimize: QtObject {
    function run() {
      if (app.menuRouter.activeWindow)
        app.menuRouter.activeWindow.showMinimized()
    }
  }

  //
  // The standard macOS window commands act on the window that has the keyboard, a dialog
  // included, which is what Cmd+W and Zoom mean there.
  //
  readonly property QtObject cmdWindowZoom: QtObject {
    function run() { Cpp_NativeWindow.zoomFocusedWindow() }
  }

  readonly property QtObject cmdWindowCloseFocused: QtObject {
    function run() { Cpp_NativeWindow.closeFocusedWindow() }
  }

  readonly property QtObject cmdWindowBringAllToFront: QtObject {
    function run() { Cpp_NativeWindow.bringAllToFront() }
  }

  readonly property QtObject cmdAppMenuBar: QtObject {
    readonly property bool checked: Cpp_NativeWindow.menuBarVisible
    readonly property bool visible: Qt.platform.os !== "osx" && !app.runtimeMode
    function run() { Cpp_NativeWindow.menuBarVisible = !Cpp_NativeWindow.menuBarVisible }
  }
}
