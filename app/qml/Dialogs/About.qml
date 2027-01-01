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

  objectName: "about"

  //
  // Custom properties
  //
  readonly property string appName: Cpp_CommercialBuild ? "Serial Studio Pro" : "Serial Studio"
  readonly property int year: new Date().getFullYear()
  readonly property string buildTag: Cpp_AppCommit !== ""
                                     ? Cpp_AppCommit.substring(0, 7)
                                     : qsTr("local build")
  readonly property string buildIdentity: root.appName + " " + Cpp_AppVersion + " ("
                                          + (Cpp_AppCommit !== "" ? Cpp_AppCommit : buildTag)
                                          + ")"
  readonly property bool licensed: Cpp_CommercialBuild && Cpp_Licensing_Polar.isActivated

  //
  // Window options
  //
  preferredWidth: 420
  title: qsTr("About")
  preferredHeight: layout.implicitHeight

  //
  // Window controls
  //
  dialogContent: Item {
    implicitWidth: root.preferredWidth
    implicitHeight: layout.implicitHeight

    ColumnLayout {
      id: layout

      spacing: 0
      anchors.fill: parent

      //
      // Identity: logo, name, version and license status
      //
      RowLayout {
        spacing: 16
        Layout.topMargin: 4
        Layout.fillWidth: true

        Image {
          mipmap: true
          smooth: true
          Layout.preferredWidth: 72
          Layout.preferredHeight: 72
          sourceSize: Qt.size(144, 144)
          Layout.alignment: Qt.AlignVCenter
          source: Qt.platform.os === "osx" ? "qrc:/logo/icon-macOS.png" :
                                             "qrc:/logo/icon.svg"
        }

        ColumnLayout {
          spacing: 4
          Layout.fillWidth: true
          Layout.alignment: Qt.AlignVCenter

          Label {
            text: root.appName
            Layout.fillWidth: true
            elide: Label.ElideRight
            color: Cpp_ThemeManager.colors["text"]
            font: Cpp_Misc_CommonFonts.customUiFont(1.7, true)
          }

          RowLayout {
            spacing: 8
            Layout.fillWidth: true

            Label {
              text: qsTr("Version %1").arg(Cpp_AppVersion)
              color: Cpp_ThemeManager.colors["placeholder_text"]
              font: Cpp_Misc_CommonFonts.customUiFont(1.08, false)
            }

            Rectangle {
              id: _build

              border.width: 1
              color: "transparent"
              radius: height / 2
              implicitHeight: 22
              implicitWidth: _buildLabel.implicitWidth + 18
              border.color: Cpp_ThemeManager.colors["groupbox_border"]

              ToolTip.delay: 700
              ToolTip.visible: _buildMouse.containsMouse
              ToolTip.text: qsTr("Click to copy build identity")

              Label {
                id: _buildLabel

                anchors.centerIn: parent
                color: Cpp_ThemeManager.colors["placeholder_text"]
                font: Cpp_Misc_CommonFonts.customMonoFont(0.85, false)
                text: _copied.running ? qsTr("Copied") : root.buildTag
              }

              Timer {
                id: _copied

                interval: 1500
              }

              MouseArea {
                id: _buildMouse

                hoverEnabled: true
                anchors.fill: parent
                cursorShape: Qt.PointingHandCursor
                onClicked: {
                  Cpp_Misc_Utilities.copyText(root.buildIdentity)
                  _copied.restart()
                }
              }
            }

            Item {
              Layout.fillWidth: true
            }
          }

          RowLayout {
            spacing: 6
            Layout.topMargin: 2
            Layout.fillWidth: true

            Label {
              Layout.fillWidth: true
              elide: Label.ElideRight
              color: Cpp_ThemeManager.colors["placeholder_text"]
              text: {
                if (!Cpp_CommercialBuild)
                  return qsTr("GPLv3 edition")

                return root.licensed ? qsTr("Licensed for commercial use")
                                     : qsTr("Personal and evaluation use only")
              }
            }
          }
        }
      }

      //
      // This copy: license and updates
      //
      Widgets.ActionGroup {
        Layout.topMargin: 22

        Widgets.ActionRow {
          objectName: "about.manageLicense"

          text: qsTr("Manage License")
          onClicked: app.showLicenseDialog()
          visible: Cpp_CommercialBuild && !app.runtimeMode
        }

        Widgets.ActionRow {
          objectName: "about.donate"

          text: qsTr("Donate")
          visible: !app.proVersion
          onClicked: donateDialog.activate()
        }

        Widgets.ActionRow {
          objectName: "about.checkForUpdates"

          last: true
          text: qsTr("Check for Updates")
          onClicked: app.checkForUpdates()
        }
      }

      //
      // The project: links, credits and the benchmark
      //
      Widgets.ActionGroup {
        Layout.topMargin: 12

        Widgets.ActionRow {
          objectName: "about.website"

          text: qsTr("Website")
          onClicked: Qt.openUrlExternally("https://serial-studio.com/")
        }

        Widgets.ActionRow {
          objectName: "about.reportBug"

          text: qsTr("Report Bug")
          onClicked: Qt.openUrlExternally("https://github.com/Serial-Studio/Serial-Studio/issues")
        }

        Widgets.ActionRow {
          objectName: "about.licenseAgreement"

          last: app.runtimeMode
          text: qsTr("License Agreement")
          onClicked: Qt.openUrlExternally("https://github.com/Serial-Studio/Serial-Studio/blob/master/LICENSE.md")
        }

        Widgets.ActionRow {
          objectName: "about.acknowledgements"

          visible: !app.runtimeMode
          text: qsTr("Acknowledgements")
          onClicked: app.showAcknowledgements()
        }

        Widgets.ActionRow {
          objectName: "about.benchmark"

          last: true
          text: qsTr("Benchmark")
          visible: !app.runtimeMode
          onClicked: app.showBenchmarkDialog()
          detail: qsTr("Measure how many frames per second this computer can process.")
        }
      }

      //
      // Legal notice
      //
      Label {
        lineHeight: 1.15
        Layout.topMargin: 18
        Layout.fillWidth: true
        wrapMode: Label.WordWrap
        color: Cpp_ThemeManager.colors["placeholder_text"]
        font: Cpp_Misc_CommonFonts.customUiFont(0.88, false)
        text: Cpp_CommercialBuild
              ? qsTr("Provided as is, without warranty of any kind.")
              : qsTr("Free software under the GNU General Public License, version 3 or later. Distributed without any warranty.")
      }

      Label {
        Layout.topMargin: 4
        Layout.fillWidth: true
        wrapMode: Label.WordWrap
        color: Cpp_ThemeManager.colors["placeholder_text"]
        font: Cpp_Misc_CommonFonts.customUiFont(0.88, false)
        text: Cpp_CommercialBuild
              ? qsTr("Copyright © %1 %2").arg(root.year).arg(Cpp_AppOrganization)
                + ". " + qsTr("All Rights Reserved")
              : qsTr("Copyright © %1 %2").arg(root.year).arg(Cpp_AppOrganization)
      }
    }
  }
}
