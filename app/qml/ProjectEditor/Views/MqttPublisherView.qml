/*
 * Serial Studio - https://serial-studio.com/
 *
 * Copyright (C) 2020–2025 Alex Spataru <https://aspatru.com>
 *
 * This file is part of the proprietary feature set of Serial Studio
 * and is licensed under the Serial Studio Commercial License.
 *
 * Redistribution, modification, or use of this file in any form
 * is permitted only under the terms of a valid commercial license
 * obtained from the author.
 *
 * This file may NOT be used in any build distributed under the
 * GNU General Public License (GPL) unless explicitly authorized
 * by a separate commercial agreement.
 *
 * For license terms, see:
 * https://github.com/Serial-Studio/Serial-Studio/blob/master/LICENSE.md
 *
 * SPDX-License-Identifier: LicenseRef-SerialStudio-Commercial
 */

import QtQuick
import QtQuick.Layouts
import QtQuick.Controls

import SerialStudio
import "../../Widgets" as Widgets

Widgets.Pane {
  implicitWidth: 0
  implicitHeight: 0
  title: qsTr("MQTT Publisher")
  icon: Cpp_Misc_IconRegistry.icon("editor", "mqtt-publisher", 16)

  actionComponent: EditorNavActions {}

  //
  // Row that is live only with publishing and TLS on; tlsTip is the working tooltip
  //
  component TlsRow: Widgets.ActionRow {
    property string tlsTip

    nativeIconColors: true
    enabled: Cpp_MQTT_Publisher.enabled && Cpp_MQTT_Publisher.sslEnabled
    icon.source: Cpp_Misc_IconRegistry.icon("editor", "load-ca-certs", 24)
    detail: !Cpp_MQTT_Publisher.enabled
            ? qsTr("Enable publishing first")
            : (Cpp_MQTT_Publisher.sslEnabled ? tlsTip : qsTr("Enable SSL/TLS first"))
  }

  Widgets.ThemedPage {
    anchors {
      fill: parent
      leftMargin: -9
      topMargin: -16
      rightMargin: -9
      bottomMargin: -10
    }

    ColumnLayout {
      spacing: 0
      anchors.fill: parent

      //
      // Search band: above the secondary toolbar, aligned with the tree search
      //
      EditorSearchBand {
        tableDelegate: view.tableDelegate
      }

      //
      // Action header: connection status + test/connect/CA-cert buttons
      //
      // Publisher editor: connection state, the form, then the TLS files
      //
      EditorFormPage {
        id: view

        formModel: Cpp_JSON_ProjectEditor.mqttPublisherModel
        actions: [
          EditorButton {
            iconName: "test-connection"
            text: qsTr("Test Connection")
            enabled: Cpp_MQTT_Publisher.enabled
            objectName: "mqttPublisherView.test"
            onClicked: Cpp_MQTT_Publisher.testConnection()
            ToolTip.text: Cpp_MQTT_Publisher.enabled
                          ? qsTr("Probe the broker with the current settings")
                          : qsTr("Enable publishing first")
          },
          EditorButton {
            iconName: "edit-code"
            text: qsTr("Edit Script")
            enabled: Cpp_MQTT_Publisher.enabled
            visible: Cpp_MQTT_Publisher.mode === 1
            objectName: "mqttPublisherView.editScript"
            onClicked: Cpp_JSON_ProjectEditor.openMqttScriptEditor()
            ToolTip.text: Cpp_MQTT_Publisher.enabled
                          ? qsTr("Edit the publisher script (Lua or JavaScript)")
                          : qsTr("Enable publishing first")
          }
        ]
        banner: [
          Widgets.LedIndicator {
            diameter: 12
            Layout.leftMargin: 3
            on: Cpp_MQTT_Publisher.isConnected
            Layout.alignment: Qt.AlignVCenter
            offColor: Cpp_ThemeManager.colors["alarm"]
            onColor: Cpp_ThemeManager.colors["alarm_ok"]
          },
          Label {
            Layout.fillWidth: true
            Layout.alignment: Qt.AlignVCenter
            color: Cpp_ThemeManager.colors["placeholder_text"]
            text: Cpp_MQTT_Publisher.isConnected ? qsTr("Connected to broker")
                                                 : qsTr("Not connected")
          }
        ]

        EditorSectionLabel {
          text: qsTr("TLS Files")
        }

        Widgets.ActionGroup {
          TlsRow {
            text: qsTr("Load CA Certs…")
            objectName: "mqttPublisherView.caCerts"
            tlsTip: qsTr("Add PEM certificates from a folder")
            onClicked: Cpp_MQTT_Publisher.addCaCertificates()
          }

          TlsRow {
            text: qsTr("Client Certificate")
            objectName: "mqttPublisherView.clientCertificate"
            onClicked: Cpp_MQTT_Publisher.selectClientCertificate()
            tlsTip: qsTr("Select the PEM client certificate for mutual TLS")
          }

          TlsRow {
            last: true
            text: qsTr("Private Key")
            objectName: "mqttPublisherView.privateKey"
            onClicked: Cpp_MQTT_Publisher.selectPrivateKey()
            tlsTip: qsTr("Select the PEM private key for mutual TLS")
          }
        }
      }
    }
  }
}
