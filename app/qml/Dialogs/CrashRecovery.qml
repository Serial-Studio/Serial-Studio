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

  objectName: "crashRecovery"

  preferredWidth: 480
  title: qsTr("Recovery Options")
  preferredHeight: layout.implicitHeight

  //
  // Action handler: applies the recovery and quits so the next launch is clean
  //
  function applyAndQuit(action) {
    Cpp_Misc_CrashTracker.applyRecovery(action)
    Qt.quit()
  }

  dialogContent: Item {
    implicitWidth: root.preferredWidth
    implicitHeight: layout.implicitHeight

    ColumnLayout {
      id: layout

      spacing: 0
      anchors.fill: parent

      //
      // Header
      //
      RowLayout {
        spacing: 14
        Layout.topMargin: 4
        Layout.fillWidth: true

        Widgets.StatusMark {
          size: 40
          kind: "warn"
          Layout.alignment: Qt.AlignTop
        }

        ColumnLayout {
          spacing: 8
          Layout.fillWidth: true

          Label {
            Layout.fillWidth: true
            wrapMode: Label.WordWrap
            text: qsTr("Serial Studio keeps crashing")
            color: Cpp_ThemeManager.colors["text"]
            font: Cpp_Misc_CommonFonts.customUiFont(1.7, true)
          }

          Label {
            lineHeight: 1.15
            Layout.fillWidth: true
            wrapMode: Label.WordWrap
            color: Cpp_ThemeManager.colors["placeholder_text"]
            font: Cpp_Misc_CommonFonts.customUiFont(1.08, false)
            text: qsTr("It has closed unexpectedly %1 times in a row. Pick a fix; Serial Studio quits after applying it so the next launch starts clean.")
                    .arg(Cpp_Misc_CrashTracker.consecutiveCrashes)
          }
        }
      }

      //
      // Recovery options
      //
      Widgets.ActionGroup {
        Layout.topMargin: 22

        Widgets.ActionRow {
          objectName: "crashRecovery.resetBackend"

          icon.source: "qrc:/icons/buttons/refresh.svg"
          onClicked: root.applyAndQuit(1)
          text: qsTr("Reset the Rendering Backend")
          detail: qsTr("Go back to the default graphics backend.")
        }

        Widgets.ActionRow {
          objectName: "crashRecovery.skipProject"

          icon.source: "qrc:/icons/buttons/refresh.svg"
          onClicked: root.applyAndQuit(2)
          text: qsTr("Skip the Last Project")
          detail: qsTr("Start without reopening the project that was loaded.")
        }

        Widgets.ActionRow {
          objectName: "crashRecovery.resetPreferences"

          last: true
          danger: true
          icon.source: "qrc:/icons/buttons/refresh.svg"
          onClicked: root.applyAndQuit(3)
          text: qsTr("Reset All Preferences")
          detail: qsTr("Return every setting to its default. Your license stays activated.")
        }
      }

      //
      // Context block
      //
      Rectangle {
        radius: 8
        border.width: 1
        Layout.topMargin: 12
        Layout.fillWidth: true
        implicitHeight: detailsLayout.implicitHeight + 24
        color: Cpp_ThemeManager.colors["groupbox_background"]
        border.color: Cpp_ThemeManager.colors["groupbox_border"]
        visible: Cpp_Misc_CrashTracker.lastCheckpoint.length > 0
                 || Cpp_Misc_CrashTracker.lastCrashAt.length > 0

        ColumnLayout {
          id: detailsLayout

          spacing: 4
          anchors.margins: 12
          anchors.fill: parent

          Label {
            Layout.fillWidth: true
            elide: Label.ElideRight
            color: Cpp_ThemeManager.colors["placeholder_text"]
            font: Cpp_Misc_CommonFonts.customMonoFont(0.9, false)
            visible: Cpp_Misc_CrashTracker.lastCheckpoint.length > 0
            text: qsTr("Last reported stage: %1").arg(Cpp_Misc_CrashTracker.lastCheckpoint)
          }

          Label {
            Layout.fillWidth: true
            elide: Label.ElideRight
            color: Cpp_ThemeManager.colors["placeholder_text"]
            font: Cpp_Misc_CommonFonts.customMonoFont(0.9, false)
            visible: Cpp_Misc_CrashTracker.lastCrashAt.length > 0
            text: qsTr("Detected at: %1").arg(Cpp_Misc_CrashTracker.lastCrashAt)
          }
        }
      }

      //
      // Continue
      //
      RowLayout {
        Layout.topMargin: 16
        Layout.fillWidth: true

        Item {
          Layout.fillWidth: true
        }

        Widgets.SecondaryButton {
          objectName: "crashRecovery.continue"

          text: qsTr("Continue Anyway")
          icon.source: "qrc:/icons/buttons/apply.svg"
          onClicked: {
            Cpp_Misc_CrashTracker.acknowledge()
            root.close()
            app.continueBoot()
          }
        }
      }
    }
  }
}
