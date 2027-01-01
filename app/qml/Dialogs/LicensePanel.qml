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

import "../Widgets" as Widgets

Item {
  id: root

  //
  // Custom properties
  //
  readonly property bool busy: Cpp_Licensing_Polar.busy
  readonly property bool offline: Cpp_Licensing_OfflineLicense.activated
  readonly property bool expiring: offline && Cpp_Licensing_OfflineLicense.daysRemaining < 14
  readonly property bool activated: Cpp_Licensing_Polar.isActivated
                                    || Cpp_Licensing_OfflineLicense.activated

  //
  // Sized by its content; the host gives it a width
  //
  implicitWidth: 500
  implicitHeight: column.implicitHeight

  //
  // A label/value line of the license details; identifiers get a copy action
  //
  component Detail: RowLayout {
    id: _detail

    property string label
    property string value
    property bool mono: false
    property string shown: value
    property bool copyable: false

    spacing: 12
    Layout.fillWidth: true

    Label {
      text: _detail.label
      Layout.preferredWidth: 96
      color: Cpp_ThemeManager.colors["placeholder_text"]
    }

    Label {
      text: _detail.shown
      Layout.fillWidth: true
      elide: Label.ElideMiddle
      color: Cpp_ThemeManager.colors["text"]
      font: _detail.mono ? Cpp_Misc_CommonFonts.customMonoFont(0.95, false)
                         : Cpp_Misc_CommonFonts.uiFont
    }

    Label {
      visible: _detail.copyable
      color: Cpp_ThemeManager.colors["link"]
      text: _copied.running ? qsTr("Copied") : qsTr("Copy")

      Timer {
        id: _copied

        interval: 1500
      }

      MouseArea {
        anchors.fill: parent
        cursorShape: Qt.PointingHandCursor
        onClicked: {
          Cpp_Misc_Utilities.copyText(_detail.value)
          _copied.restart()
        }
      }
    }
  }

  //
  // License status, details and actions
  //
  ColumnLayout {
    id: column

    spacing: 0
    anchors.top: parent.top
    anchors.left: parent.left
    anchors.right: parent.right

    //
    // Not activated: one field, one primary action
    //
    Label {
      Layout.topMargin: 4
      Layout.fillWidth: true
      visible: !root.activated
      wrapMode: Label.WordWrap
      text: qsTr("Activate Serial Studio Pro")
      color: Cpp_ThemeManager.colors["text"]
      font: Cpp_Misc_CommonFonts.customUiFont(1.7, true)
    }

    Label {
      lineHeight: 1.15
      Layout.topMargin: 8
      Layout.fillWidth: true
      visible: !root.activated
      wrapMode: Label.WordWrap
      color: Cpp_ThemeManager.colors["placeholder_text"]
      font: Cpp_Misc_CommonFonts.customUiFont(1.08, false)
      text: qsTr("Paste the license key from your purchase email.")
    }

    RowLayout {
      spacing: 4
      Layout.topMargin: 22
      Layout.fillWidth: true
      visible: !root.activated

      Widgets.LineField {
        id: _key

        objectName: "licenseManagement.key"

        property string storedKey: Cpp_Licensing_Polar.license

        enabled: !root.busy
        Layout.fillWidth: true
        echoMode: TextInput.Password
        Component.onCompleted: text = storedKey
        placeholderText: qsTr("Paste your license key here…")
        onTextEdited: {
          if (Cpp_Licensing_Polar.license !== text)
            Cpp_Licensing_Polar.license = text
        }

        onStoredKeyChanged: {
          if (!activeFocus)
            text = storedKey
        }

        onAccepted: {
          if (_activate.enabled)
            _activate.clicked()
        }

        MouseArea {
          anchors.fill: parent
          acceptedButtons: Qt.RightButton
          onPressed: (mouse) => {
                       if (mouse.button === Qt.RightButton) {
                         _keyContextMenu.popup()
                       }
                     }

          Menu {
            id: _keyContextMenu

            MenuItem {
              text: qsTr("Copy")
              onTriggered: _key.copy()
              enabled: _key.selectedText.length > 0
            }

            MenuItem {
              text: qsTr("Paste")
              enabled: _key.canPaste
              onTriggered: _key.paste()
            }

            MenuItem {
              text: qsTr("Select All")
              enabled: _key.length > 0
              onTriggered: _key.selectAll()
            }
          }
        }
      }

      Widgets.IconButton {
        objectName: "licenseManagement.showKey"
        ToolTip.text: checked ? qsTr("Hide the license key") : qsTr("Show the license key")

        iconSize: 16
        checkable: true
        icon.color: palette.text
        Layout.maximumWidth: height
        Layout.alignment: Qt.AlignVCenter
        icon.source: checked ? "qrc:/icons/buttons/invisible.svg" :
                               "qrc:/icons/buttons/visible.svg"
        onCheckedChanged: _key.echoMode = (checked ? TextField.Normal :
                                                     TextField.Password)
      }
    }

    Widgets.PrimaryButton {
      id: _activate

      objectName: "licenseManagement.activate"

      busy: root.busy
      Layout.topMargin: 14
      Layout.fillWidth: true
      visible: !root.activated
      icon.source: "qrc:/icons/buttons/activate.svg"
      onClicked: Cpp_Licensing_Polar.activate()
      text: busy ? qsTr("Please wait…") : qsTr("Activate")
      enabled: Cpp_Licensing_Polar.canActivate && !root.busy
    }

    RowLayout {
      spacing: 8
      Layout.topMargin: 8
      Layout.fillWidth: true
      visible: !root.activated

      Widgets.SecondaryButton {
        objectName: "licenseManagement.activateOffline"

        enabled: !root.busy
        Layout.fillWidth: true
        Layout.preferredWidth: 1
        text: qsTr("Activate Offline…")
        icon.source: "qrc:/icons/buttons/activate.svg"
        onClicked: _offlineWizard.show()
      }

      Widgets.SecondaryButton {
        objectName: "licenseManagement.plans"

        Layout.fillWidth: true
        text: qsTr("See Plans")
        Layout.preferredWidth: 1
        icon.source: "qrc:/icons/buttons/buy.svg"
        onClicked: Cpp_Licensing_Polar.buy()
      }

      Widgets.SecondaryButton {
        objectName: "licenseManagement.portal"

        Layout.fillWidth: true
        Layout.preferredWidth: 1
        text: qsTr("Customer Portal")
        icon.source: "qrc:/icons/buttons/polar.svg"
        onClicked: Cpp_Licensing_Polar.openCustomerPortal()
      }
    }

    //
    // Activated: status first, details second, deactivation last and quiet
    //
    RowLayout {
      spacing: 14
      Layout.topMargin: 4
      Layout.fillWidth: true
      visible: root.activated

      Widgets.StatusMark {
        size: 40
        Layout.alignment: Qt.AlignTop
        kind: root.expiring ? "warn" : "ok"
      }

      ColumnLayout {
        spacing: 8
        Layout.fillWidth: true

        Label {
          Layout.fillWidth: true
          wrapMode: Label.WordWrap
          text: qsTr("Serial Studio Pro is active")
          color: Cpp_ThemeManager.colors["text"]
          font: Cpp_Misc_CommonFonts.customUiFont(1.7, true)
        }

        Label {
          lineHeight: 1.15
          Layout.fillWidth: true
          wrapMode: Label.WordWrap
          color: Cpp_ThemeManager.colors["placeholder_text"]
          font: Cpp_Misc_CommonFonts.customUiFont(1.08, false)
          text: {
            if (root.expiring)
              return qsTr("Your offline license expires soon. Request a new certificate to stay activated.")

            if (root.offline)
              return qsTr("Offline license, valid for %1 more days.")
                       .arg(Cpp_Licensing_OfflineLicense.daysRemaining)

            if (Cpp_Licensing_Polar.customerName.length > 0)
              return qsTr("Licensed to %1.").arg(Cpp_Licensing_Polar.customerName)

            return qsTr("Serial Studio %1").arg(Cpp_Licensing_Polar.variantName)
          }
        }
      }
    }

    //
    // Online license details
    //
    Rectangle {
      radius: 8
      border.width: 1
      Layout.topMargin: 22
      Layout.fillWidth: true
      visible: root.activated && !root.offline
      implicitHeight: _online.implicitHeight + 28
      color: Cpp_ThemeManager.colors["groupbox_background"]
      border.color: Cpp_ThemeManager.colors["groupbox_border"]

      ColumnLayout {
        id: _online

        spacing: 10
        anchors.margins: 14
        anchors.fill: parent

        Detail {
          label: qsTr("Product")
          value: qsTr("Serial Studio %1").arg(Cpp_Licensing_Polar.variantName)
        }

        Detail {
          label: qsTr("Licensee")
          value: Cpp_Licensing_Polar.customerName
          visible: Cpp_Licensing_Polar.customerName.length > 0
        }

        Detail {
          label: qsTr("Licensee E-Mail")
          value: Cpp_Licensing_Polar.customerEmail
        }

        RowLayout {
          spacing: 12
          Layout.fillWidth: true

          Label {
            text: qsTr("Device Usage")
            Layout.preferredWidth: 96
            color: Cpp_ThemeManager.colors["placeholder_text"]
          }

          Row {
            id: _seats

            readonly property int used: Cpp_Licensing_Polar.seatUsage
            readonly property int limit: Cpp_Licensing_Polar.seatLimit

            spacing: 3
            Layout.alignment: Qt.AlignVCenter
            visible: used >= 0 && limit > 0 && limit <= 10

            Repeater {
              model: _seats.visible ? _seats.limit : 0

              Rectangle {
                required property int index

                width: 18
                height: 6
                radius: 3
                color: index < _seats.used ? Cpp_ThemeManager.colors["highlight"]
                                           : Cpp_ThemeManager.colors["mid"]
              }
            }
          }

          Label {
            Layout.fillWidth: true
            elide: Label.ElideRight
            color: Cpp_ThemeManager.colors["text"]
            text: {
              const used  = Cpp_Licensing_Polar.seatUsage
              const limit = Cpp_Licensing_Polar.seatLimit
              if (used < 0)
                return limit < 0 ? qsTr("Unlimited devices") : qsTr("Up to %1 devices").arg(limit)

              return limit < 0 ? qsTr("%1 devices in use (Unlimited plan)").arg(used)
                               : qsTr("%1 of %2 devices used").arg(used).arg(limit)
            }
          }
        }

        Detail {
          mono: true
          copyable: true
          label: qsTr("Device ID")
          value: Cpp_Licensing_Polar.instanceName
        }

        Detail {
          mono: true
          copyable: true
          label: qsTr("License Key")
          value: Cpp_Licensing_Polar.license
          visible: Cpp_Licensing_Polar.isOnlineActivated
          shown: "\u2022\u2022\u2022\u2022 \u2022\u2022\u2022\u2022 " + Cpp_Licensing_Polar.license.slice(-4)
        }
      }
    }

    //
    // Offline license details
    //
    Rectangle {
      radius: 8
      border.width: 1
      Layout.topMargin: 22
      Layout.fillWidth: true
      visible: root.activated && root.offline
      implicitHeight: _offline.implicitHeight + 28
      color: Cpp_ThemeManager.colors["groupbox_background"]
      border.color: Cpp_ThemeManager.colors["groupbox_border"]

      ColumnLayout {
        id: _offline

        spacing: 10
        anchors.margins: 14
        anchors.fill: parent

        Detail {
          label: qsTr("Product")
          value: qsTr("Serial Studio %1 (Offline)").arg(Cpp_Licensing_OfflineLicense.variantName)
        }

        Detail {
          mono: true
          copyable: true
          label: qsTr("Device ID")
          value: Cpp_Licensing_OfflineLicense.machineId
        }

        Detail {
          label: qsTr("Expires")
          value: qsTr("%1 (%2 days left)")
                   .arg(Cpp_Licensing_OfflineLicense.expiresAt.toLocaleDateString(Qt.locale()))
                   .arg(Cpp_Licensing_OfflineLicense.daysRemaining)
        }
      }
    }

    RowLayout {
      spacing: 8
      Layout.topMargin: 16
      Layout.fillWidth: true
      visible: root.activated

      Widgets.SecondaryButton {
        objectName: "licenseManagement.deactivate"

        enabled: !root.busy
        text: qsTr("Deactivate")
        visible: Cpp_Licensing_Polar.isActivated
        icon.source: "qrc:/icons/buttons/deactivate.svg"
        onClicked: Cpp_Licensing_Polar.deactivate()
        danger: true
      }

      Item {
        Layout.fillWidth: true
      }

      Widgets.SecondaryButton {
        objectName: "licenseManagement.portalActive"

        text: qsTr("Customer Portal")
        icon.source: "qrc:/icons/buttons/polar.svg"
        onClicked: Cpp_Licensing_Polar.openCustomerPortal()
      }

      Widgets.SecondaryButton {
        objectName: "licenseManagement.plansActive"

        text: qsTr("See Plans")
        icon.source: "qrc:/icons/buttons/buy.svg"
        onClicked: Cpp_Licensing_Polar.buy()
      }

    }
  }

  OfflineActivation {
    id: _offlineWizard
  }
}
