/*
 * Serial Studio
 * https://serial-studio.com/
 *
 * Copyright (C) 2020–2025 Alex Spataru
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

  objectName: "playerDialog"

  //
  // Player backend interface: subclasses bind the backend object plus the
  // optional busy/indexing/loading knobs their backend supports
  //
  required property var player
  property bool busy: false
  property bool marksUi: false
  property bool indexing: false
  property real indexProgress: 0
  property bool loadingUi: false
  property string loadingText: ""

  //
  // Window options
  //
  staysOnTop: true

  //
  // Fixed width; the height follows the layout
  //
  preferredWidth: 320
  preferredHeight: column.implicitHeight

  //
  // Automatically display the window when the underlying file is opened
  //
  Connections {
    target: root.player
    function onOpenChanged() {
      if (root.player.isOpen && !root.visible)
        root.showNormal()
      else if (!root.player.isOpen && !root.busy)
        root.hide()
    }
  }

  //
  // Show the window while background work (decode/load) runs so its progress
  // is visible; hide it again when the work ends without the file opening
  //
  onBusyChanged: {
    if (busy && !visible)
      showNormal()
    else if (!busy && !player.isOpen && visible)
      hide()
  }

  //
  // Automatically close the file (or cancel in-flight work) when hidden
  //
  onVisibilityChanged: {
    if (!visible && (player.isOpen || busy))
      player.closeFile()
  }

  //
  // Window controls
  //
  dialogContent: Item {
    implicitWidth: root.preferredWidth
    implicitHeight: column.implicitHeight

    ColumnLayout {
      id: column

      spacing: 8
      anchors.fill: parent

      //
      // Loading placeholder: shown while a worker thread loads the file,
      // swapped for the playback controls once isOpen flips true
      //
      ColumnLayout {
        spacing: 12
        Layout.fillWidth: true
        visible: root.loadingUi && root.busy && !root.player.isOpen

        BusyIndicator {
          running: parent.visible
          Layout.preferredWidth: 48
          Layout.preferredHeight: 48
          Layout.alignment: Qt.AlignHCenter
        }

        Label {
          text: root.loadingText
          Layout.alignment: Qt.AlignHCenter
          font: Cpp_Misc_CommonFonts.uiFont
          color: Cpp_ThemeManager.colors["text"]
        }
      }

      //
      // Timestamp display
      //
      Label {
        text: root.player.timestamp
        Layout.alignment: Qt.AlignHCenter
        color: Cpp_ThemeManager.colors["text"]
        font: Cpp_Misc_CommonFonts.customMonoFont(1.15, false)
        visible: !root.loadingUi || root.player.isOpen
      }

      //
      // Progress display
      //
      Slider {
        objectName: "player.progress"

        Layout.fillWidth: true
        value: root.player.progress
        visible: !root.loadingUi || root.player.isOpen
        onMoved: {
          if (!isNaN(value) && value !== root.player.progress)
            root.player.setProgress(value)
        }
      }

      //
      // Background indexing progress stripe
      //
      Item {
        clip: true
        visible: root.indexing
        Layout.fillWidth: true
        Layout.preferredHeight: 2

        Rectangle {
          opacity: 0.4
          anchors.fill: parent
          color: Cpp_ThemeManager.colors["groupbox_border"]
        }

        Rectangle {
          height: parent.height
          radius: height / 2
          color: Cpp_ThemeManager.colors["highlight"]
          width: parent.width * Math.max(0, Math.min(1, root.indexProgress))
        }
      }

      //
      // Play/pause buttons
      //
      RowLayout {
        spacing: 8
        Layout.alignment: Qt.AlignHCenter
        visible: !root.loadingUi || root.player.isOpen

        Widgets.IconButton {
          Layout.alignment: Qt.AlignVCenter
          objectName: "player.previousMark"
          ToolTip.text: qsTr("Previous mark")
          onClicked: root.player.previousMark()
          Layout.preferredWidth: 40
          icon.source: "qrc:/icons/buttons/backward.svg"
          visible: root.marksUi && root.player.markCount > 0
        }

        Widgets.IconButton {
          objectName: "player.previousFrame"
          ToolTip.text: qsTr("Previous frame")

          opacity: enabled ? 1 : 0.5
          Layout.alignment: Qt.AlignVCenter
          onClicked: root.player.previousFrame()
          Layout.preferredWidth: 40
          icon.source: "qrc:/icons/buttons/media-prev.svg"
          enabled: root.player.framePosition > 0 && !root.player.isPlaying
        }

        Widgets.IconButton {
          objectName: "player.toggle"
          ToolTip.text: root.player.isPlaying ? qsTr("Pause") : qsTr("Play")

          iconSize: 32
          onClicked: root.player.toggle()
          Layout.alignment: Qt.AlignVCenter
          icon.source: (root.player.framePosition >= root.player.frameCount - 1)
                       ? "qrc:/icons/buttons/media-stop.svg"
                       : (root.player.isPlaying
                          ? "qrc:/icons/buttons/media-pause.svg"
                          : "qrc:/icons/buttons/media-play.svg")
          Layout.preferredWidth: 56
        }

        Widgets.IconButton {
          objectName: "player.nextFrame"
          ToolTip.text: qsTr("Next frame")

          opacity: enabled ? 1 : 0.5
          Layout.alignment: Qt.AlignVCenter
          onClicked: root.player.nextFrame()
          icon.source: "qrc:/icons/buttons/media-next.svg"
          enabled: (root.player.framePosition < root.player.frameCount - 1)
                   && !root.player.isPlaying
          Layout.preferredWidth: 40
        }

        Widgets.IconButton {
          objectName: "player.nextMark"
          ToolTip.text: qsTr("Next mark")
          Layout.alignment: Qt.AlignVCenter
          onClicked: root.player.nextMark()
          Layout.preferredWidth: 40
          icon.source: "qrc:/icons/buttons/forward.svg"
          visible: root.marksUi && root.player.markCount > 0
        }
      }
    }
  }
}
