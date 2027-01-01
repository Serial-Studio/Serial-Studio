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
import QtQuick.Layouts
import QtQuick.Controls

import "../Widgets" as Widgets

Widgets.SmartDialog {
  id: root

  objectName: "remoteAttach"

  //
  // Window properties
  //
  preferredWidth: 460
  preferredHeight: layout.implicitHeight
  title: qsTr("Attach to Remote Dashboard")

  //
  // Connection parameters
  //
  property int port: 7777
  property string host: "127.0.0.1"

  //
  // Remote credential: remembered per endpoint in the application settings
  //
  property string token: ""

  //
  // Reopen with the last used endpoint and its stored token filled in
  //
  Component.onCompleted: {
    const recents = Cpp_API_Mirror.recentEndpoints
    if (recents.length > 0)
      applyEndpoint(String(recents[0]))
  }

  //
  // Human-readable reason the Attach button is unavailable, empty when it is not
  //
  readonly property string blockReason: {
    if (Cpp_API_Mirror.attached)
      return ""

    if (!Cpp_API_Mirror.canAttach)
      return qsTr("Disconnect the local device or close the open recording first.")

    return ""
  }

  //
  // Live status line: the attach failure if there is one, otherwise the link state
  //
  readonly property string statusText: {
    if (Cpp_API_Mirror.lastError.length > 0)
      return Cpp_API_Mirror.lastError

    if (!Cpp_API_Mirror.attached)
      return qsTr("Not attached.")

    if (Cpp_API_Mirror.stale)
      return qsTr("Attached to %1 - no response, the link may be down.")
             .arg(Cpp_API_Mirror.endpoint)

    if (!Cpp_API_Mirror.live)
      return qsTr("Attached to %1 - connected, the remote is not producing data.")
             .arg(Cpp_API_Mirror.endpoint)

    return qsTr("Attached to %1 - live, %2 datasets at %3 Hz.")
           .arg(Cpp_API_Mirror.endpoint)
           .arg(Cpp_API_Mirror.datasetCount)
           .arg(Cpp_API_Mirror.hz)
  }

  //
  // Status mark beside the status line: warn on a failure or a silent link, ok while live
  //
  readonly property string statusKind: {
    if (Cpp_API_Mirror.lastError.length > 0 || (Cpp_API_Mirror.attached && Cpp_API_Mirror.stale))
      return "warn"

    return Cpp_API_Mirror.attached && Cpp_API_Mirror.live ? "ok" : "off"
  }

  //
  // Splits a remembered "host:port" entry back into the fields, with its stored token
  //
  function applyEndpoint(text) {
    const cut = text.lastIndexOf(":")
    if (cut <= 0)
      return

    root.host = text.substring(0, cut)
    root.port = parseInt(text.substring(cut + 1)) || 7777
    root.token = Cpp_API_Mirror.tokenFor(text)
  }

  //
  // Starts the attach with the current field contents
  //
  function attachNow() {
    Cpp_API_Mirror.attach(root.host, root.port, root.token)
  }

  //
  // Dialog contents
  //
  dialogContent: Item {
    implicitWidth: root.preferredWidth
    implicitHeight: layout.implicitHeight

    ColumnLayout {
      id: layout

      spacing: 12
      anchors.fill: parent

      //
      // What this dialog does, and what it does not
      //
      Label {
        wrapMode: Text.WordWrap
        Layout.fillWidth: true
        color: Cpp_ThemeManager.colors["text"]
        text: qsTr("Watch another Serial Studio instance's dashboard over the network. The view is "
                 + "read-only: nothing you do here reaches the remote device.")
      }

      //
      // Connection parameters
      //
      GroupBox {
        Layout.fillWidth: true

        GridLayout {
          columns: 2
          rowSpacing: 8
          columnSpacing: 12
          anchors.fill: parent

          Label {
            text: qsTr("Recent")
            visible: recentCombo.visible
            color: Cpp_ThemeManager.colors["placeholder_text"]
          }

          Widgets.Combo {
            id: recentCombo

            objectName: "remoteAttach.recent"

            Layout.fillWidth: true
            opacity: enabled ? 1 : 0.5
            enabled: !Cpp_API_Mirror.attached
            model: Cpp_API_Mirror.recentEndpoints
            visible: Cpp_API_Mirror.recentEndpoints.length > 0

            onCurrentIndexChanged: {
              if (count <= 0)
                return

              root.applyEndpoint(String(currentText))
            }
          }

          Label {
            text: qsTr("Host")
            color: Cpp_ThemeManager.colors["placeholder_text"]
          }

          Widgets.LineField {
            objectName: "remoteAttach.host"

            text: root.host
            Layout.fillWidth: true
            opacity: enabled ? 1 : 0.5
            onTextEdited: root.host = text
            enabled: !Cpp_API_Mirror.attached
            placeholderText: qsTr("Host name or IP address")
          }

          Label {
            text: qsTr("Port")
            color: Cpp_ThemeManager.colors["placeholder_text"]
          }

          Widgets.SpinBox {
            objectName: "remoteAttach.port"

            from: 1
            to: 65535
            editable: true
            value: root.port
            Layout.fillWidth: true
            opacity: enabled ? 1 : 0.5
            enabled: !Cpp_API_Mirror.attached
            onValueModified: root.port = value
            textFromValue: (value) => String(value)
            valueFromText: (text) => {
              const parsed = parseInt(text, 10)
              return isNaN(parsed) ? value : parsed
            }
          }

          Label {
            text: qsTr("Token")
            color: Cpp_ThemeManager.colors["placeholder_text"]
          }

          Widgets.LineField {
            objectName: "remoteAttach.token"

            text: root.token
            Layout.fillWidth: true
            opacity: enabled ? 1 : 0.5
            onTextEdited: root.token = text
            enabled: !Cpp_API_Mirror.attached
            echoMode: TextInput.PasswordEchoOnEdit
            placeholderText: qsTr("Required only for connections from another machine")
          }
      }
      }

      //
      // Status and refusal reason
      //
      GroupBox {
        Layout.fillWidth: true

        RowLayout {
          spacing: 10
          anchors.fill: parent

          Widgets.StatusMark {
            size: 18
            kind: root.statusKind
            Layout.alignment: Qt.AlignTop
          }

          ColumnLayout {
            spacing: 4
            Layout.fillWidth: true

            Label {
              wrapMode: Text.WordWrap
              Layout.fillWidth: true
              text: root.statusText
              color: Cpp_ThemeManager.colors["text"]
            }

            Label {
              wrapMode: Text.WordWrap
              Layout.fillWidth: true
              text: root.blockReason
              visible: root.blockReason.length > 0
              font: Cpp_Misc_CommonFonts.customUiFont(0.9)
              color: Cpp_ThemeManager.colors["placeholder_text"]
            }
          }
        }
      }

      //
      // The v1 trust model, stated where the credential is typed
      //
      Label {
        wrapMode: Text.WordWrap
        Layout.fillWidth: true
        font: Cpp_Misc_CommonFonts.customUiFont(0.9)
        color: Cpp_ThemeManager.colors["placeholder_text"]
        text: qsTr("The link is not encrypted. The token authorizes the connection but does not "
                 + "protect what travels over it, so use this on a trusted network or through a "
                 + "tunnel.")
      }

      //
      // Actions
      //
      RowLayout {
        spacing: 8
        Layout.topMargin: 8
        Layout.fillWidth: true

        Item {
          Layout.fillWidth: true
        }

        Widgets.IconButton {
          objectName: "remoteAttach.close"

          text: qsTr("Close")
          onClicked: root.close()
          icon.source: "qrc:/icons/buttons/close.svg"
        }

        Widgets.IconButton {
          objectName: "remoteAttach.detach"

          text: qsTr("Detach")
          visible: Cpp_API_Mirror.attached
          onClicked: Cpp_API_Mirror.detach()
          icon.source: "qrc:/icons/buttons/cancel.svg"
        }

        Widgets.IconButton {
          objectName: "remoteAttach.attach"

          highlighted: true
          text: qsTr("Attach")
          onClicked: root.attachNow()
          visible: !Cpp_API_Mirror.attached
          icon.source: "qrc:/icons/buttons/apply.svg"
          enabled: Cpp_API_Mirror.canAttach && root.host.length > 0
        }
      }
    }
  }
}
