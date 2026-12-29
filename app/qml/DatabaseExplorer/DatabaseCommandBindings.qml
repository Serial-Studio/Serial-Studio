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
  // Report-options dialog opened by the Export PDF command.
  //
  property var reportDialog: null

  //
  // Session explorer window opened by the Explore and Compare With commands (spec 0147).
  //
  property var explorerWindow: null

  //
  // The session being recorded is not explored: its blocks are still being written.
  //
  readonly property bool explorable: Cpp_Sessions_Manager.isOpen
                                     && root.explorerWindow !== null
                                     && Cpp_Sessions_Manager.selectedSessionId >= 0
                                     && Cpp_Sessions_Manager.selectedSessionId
                                        !== Cpp_Sessions_Export.currentSessionId

  //
  // Operator mode (deployed shortcut) keeps the explorer read-only: only the
  // export commands stay reachable.
  //
  readonly property bool operatorMode: typeof app !== "undefined" && app.runtimeMode

  //
  // Historian command behavior, keyed by manifest id (Sessions is a Pro-only
  // surface, so this file is loaded solely inside the commercial Historian dialog).
  //
  readonly property var map: ({
    "db.open": root.cmdDbOpen,
    "db.close": root.cmdDbClose,
    "db.replay": root.cmdDbReplay,
    "db.explore": root.cmdDbExplore,
    "db.compareSession": root.cmdDbCompareSession,
    "db.delete": root.cmdDbDelete,
    "db.lock": root.cmdDbLock,
    "db.exportCsv": root.cmdDbExportCsv,
    "db.exportPdf": root.cmdDbExportPdf,
    "db.restoreProject": root.cmdDbRestoreProject,
    "db.compareProject": root.cmdDbCompareProject,
    "db.help": root.cmdDbHelp
  })

  readonly property QtObject cmdDbOpen: QtObject {
    function run() { Cpp_Sessions_Manager.openDatabase() }
  }

  readonly property QtObject cmdDbClose: QtObject {
    readonly property bool enabled: Cpp_Sessions_Manager.isOpen
    function run() { Cpp_Sessions_Manager.closeDatabase() }
  }

  readonly property QtObject cmdDbReplay: QtObject {
    readonly property bool visible: !root.operatorMode
    readonly property bool enabled: Cpp_Sessions_Manager.isOpen
                                    && Cpp_Sessions_Manager.selectedSessionId >= 0
    function run() { Cpp_Sessions_Manager.replaySelectedSession() }
  }

  readonly property QtObject cmdDbExplore: QtObject {
    readonly property bool enabled: root.explorable
    function run() { root.explorerWindow.openFor(Cpp_Sessions_Manager.selectedSessionId) }
  }

  readonly property QtObject cmdDbCompareSession: QtObject {
    readonly property bool enabled: root.explorable && Cpp_Sessions_Manager.sessionCount > 1
    function run() { root.explorerWindow.compareFor(Cpp_Sessions_Manager.selectedSessionId) }
  }

  readonly property QtObject cmdDbDelete: QtObject {
    readonly property bool visible: !root.operatorMode
    readonly property bool enabled: Cpp_Sessions_Manager.isOpen
                                    && Cpp_Sessions_Manager.selectedSessionId >= 0
                                    && !Cpp_Sessions_Manager.locked
    readonly property string tooltip: Cpp_Sessions_Manager.locked
                                      ? qsTr("Unlock the session file to delete sessions")
                                      : qsTr("Delete the selected session")
    function run() {
      Cpp_Sessions_Manager.confirmDeleteSession(Cpp_Sessions_Manager.selectedSessionId)
    }
  }

  readonly property QtObject cmdDbLock: QtObject {
    readonly property bool checked: Cpp_Sessions_Manager.locked
    readonly property bool enabled: Cpp_Sessions_Manager.isOpen
    readonly property string tooltip: Cpp_Sessions_Manager.locked
                                      ? qsTr("Unlock the session file to allow deletions")
                                      : qsTr("Set a password to prevent session deletions")
    function run() {
      if (Cpp_Sessions_Manager.locked)
        Cpp_Sessions_Manager.unlockDatabase()
      else
        Cpp_Sessions_Manager.lockDatabase()
    }
  }

  readonly property QtObject cmdDbExportCsv: QtObject {
    readonly property bool enabled: Cpp_Sessions_Manager.isOpen
                                    && Cpp_Sessions_Manager.selectedSessionId >= 0
                                    && !Cpp_Sessions_Manager.csvExportBusy
    function run() {
      Cpp_Sessions_Manager.exportSessionToCsv(Cpp_Sessions_Manager.selectedSessionId)
    }
  }

  readonly property QtObject cmdDbExportPdf: QtObject {
    readonly property bool enabled: Cpp_Sessions_Manager.isOpen
                                    && Cpp_Sessions_Manager.selectedSessionId >= 0
                                    && !Cpp_Sessions_Manager.pdfExportBusy
    function run() {
      if (root.reportDialog)
        root.reportDialog.openFor(Cpp_Sessions_Manager.selectedSessionId)
    }
  }

  readonly property QtObject cmdDbRestoreProject: QtObject {
    readonly property bool visible: !root.operatorMode
    readonly property bool enabled: Cpp_Sessions_Manager.isOpen
                                    && Cpp_Sessions_Manager.selectedSessionId >= 0
    function run() { Cpp_Sessions_Manager.restoreProjectFromDb() }
  }

  readonly property QtObject cmdDbCompareProject: QtObject {
    readonly property bool visible: !root.operatorMode
    readonly property bool enabled: Cpp_Sessions_Manager.isOpen
                                    && Cpp_Sessions_Manager.selectedSessionId >= 0
                                    && !Cpp_Sessions_Manager.verificationBusy
    readonly property string tooltip: Cpp_Sessions_Manager.regressionBusy
                                      ? qsTr("Comparing the session against the current project…")
                                      : qsTr("Compare this session against the project currently "
                                             + "open in the editor")
    function run() {
      Cpp_Sessions_Manager.regressSession(Cpp_Sessions_Manager.selectedSessionId)
    }
  }

  readonly property QtObject cmdDbHelp: QtObject {
    readonly property bool visible: typeof app !== "undefined"
    function run() {
      if (typeof app !== "undefined")
        app.showHelpCenter("session-database")
    }
  }
}
