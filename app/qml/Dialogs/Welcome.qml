/*
 * Serial Studio - https://serial-studio.com/
 *
 * Copyright (C) 2020-2025 Alex Spataru <https://aspatru.com>
 *
 * This program is free software: you can redistribute it and/or modify
 * it under the terms of the GNU General Public License as published by
 * the Free Software Foundation, either version 3 of the License, or
 * (at your option) any later version.
 *
 * This program is distributed in the hope that it will be useful,
 * but WITHOUT ANY WARRANTY; without even the implied warranty of
 * MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE. See the
 * GNU General Public License for more details.
 *
 * You should have received a copy of the GNU General Public License
 * along with this program. If not, see <https://www.gnu.org/licenses/>.
 *
 * SPDX-License-Identifier: GPL-3.0-or-later
 */

import QtQuick
import QtQuick.Layouts
import QtQuick.Controls

import "../Widgets" as Widgets

Widgets.SmartDialog {
  id: root

  objectName: "dlgWelcome"

  //
  // True while a registered machine waits for the server to say whether this version's trial
  // is still running: the expired page is never shown on stored dates alone
  //
  readonly property bool checking: Cpp_Licensing_Trial.busy
                                   && !Cpp_Licensing_Trial.firstRun
                                   && !Cpp_Licensing_Trial.trialEnabled

  //
  // The page shown: first run, trial running, trial expired, or waiting for the server
  //
  readonly property string view: {
    if (root.checking)
      return "checking"

    if (Cpp_Licensing_Trial.firstRun)
      return "first"

    if (Cpp_Licensing_Trial.trialEnabled)
      return "trial"

    return Cpp_Licensing_Trial.trialExpired ? "expired" : "first"
  }

  readonly property int trialLength: 14
  readonly property var colors: Cpp_ThemeManager.colors
  readonly property int days: Cpp_Licensing_Trial.daysRemaining
  readonly property bool lastDays: root.view === "trial" && root.days <= 3
  readonly property int dayNumber: Math.min(root.trialLength, root.trialLength + 1 - root.days)

  //
  // Window options: the content runs edge to edge, and the preview pane already names the app,
  // so the titlebar caption is hidden where the dialog draws it
  //
  contentPadding: 0
  title: Cpp_AppName
  preferredWidth: 780
  preferredHeight: 452
  titleColor: "transparent"
  onViewChanged: _fade.restart()

  //
  // Quit app
  //
  onClosing: {
    if (Cpp_CommercialBuild)
      if (!mainWindow.visible)
        Qt.quit()
  }

  //
  // Activation while the dialog is up opens the main window. Follows the license itself and not
  // activatedChanged, which stays silent when a key is activated during a running trial
  //
  readonly property bool licensed: Cpp_Licensing_Polar.isActivated
  onLicensedChanged: {
    if (root.licensed && root.visible) {
      app.showMainWindow()
      root.close()
    }
  }

  //
  // Leaves the dialog for the main window
  //
  function openMainWindow() {
    app.showMainWindow()
    root.close()
  }

  //
  // Return runs whichever primary action the page shows
  //
  Shortcut {
    sequences: ["Return", "Enter"]
    onActivated: {
      if (_upgrade.visible)
        _upgrade.clicked()

      else if (_continue.enabled)
        _continue.clicked()
    }
  }

  //
  // The one primary action of a page
  //
  component PrimaryButton: Widgets.PushButton {
    id: _pb

    property bool busy: false

    opacity: 1
    hoverEnabled: true
    implicitHeight: 42
    Layout.fillWidth: true
    font: Cpp_Misc_CommonFonts.customUiFont(1.08, true)

    background: Rectangle {
      radius: 7
      border.width: _pb.visualFocus ? 2 : 0
      border.color: Cpp_ThemeManager.colors["text"]
      color: {
        const base = Cpp_ThemeManager.colors["highlight"]
        if (!_pb.enabled)
          return Cpp_ThemeManager.colors["mid"]

        if (_pb.down)
          return Qt.darker(base, 1.18)

        return _pb.hovered ? Qt.lighter(base, 1.1) : base
      }

      Behavior on color {ColorAnimation{duration: 90}}
    }

    contentItem: Item {
      implicitWidth: _pbRow.implicitWidth
      implicitHeight: _pbRow.implicitHeight

      RowLayout {
        id: _pbRow

        spacing: 8
        anchors.centerIn: parent

        BusyIndicator {
          padding: 0
          visible: _pb.busy
          running: _pb.busy
          Layout.preferredWidth: 20
          Layout.preferredHeight: 20
        }

        Label {
          text: _pb.text
          font: _pb.font
          color: _pb.enabled ? Cpp_ThemeManager.colors["highlighted_text"]
                             : Cpp_ThemeManager.colors["placeholder_text"]
        }
      }
    }
  }

  //
  // One line of a "what you get" list: a drawn mark, a title and an optional detail
  //
  component Point: RowLayout {
    id: _pt

    property string title
    property string detail
    property bool available: true

    spacing: 12
    Layout.fillWidth: true

    Rectangle {
      radius: 11
      implicitWidth: 22
      implicitHeight: 22
      Layout.alignment: Qt.AlignTop
      border.width: _pt.available ? 0 : 1.5
      border.color: Cpp_ThemeManager.colors["placeholder_text"]
      color: _pt.available ? Cpp_ThemeManager.colors["alarm_ok"] : "transparent"

      Item {
        width: 6
        height: 11
        rotation: 45
        visible: _pt.available
        anchors.centerIn: parent
        anchors.verticalCenterOffset: -1

        Rectangle {
          width: 2
          radius: 1
          height: parent.height
          anchors.right: parent.right
          color: Cpp_ThemeManager.colors["highlighted_text"]
        }

        Rectangle {
          height: 2
          radius: 1
          width: parent.width
          anchors.bottom: parent.bottom
          color: Cpp_ThemeManager.colors["highlighted_text"]
        }
      }

      Rectangle {
        width: 9
        height: 2
        radius: 1
        visible: !_pt.available
        anchors.centerIn: parent
        color: Cpp_ThemeManager.colors["placeholder_text"]
      }
    }

    ColumnLayout {
      spacing: 1
      Layout.fillWidth: true

      Label {
        text: _pt.title
        Layout.fillWidth: true
        font: Cpp_Misc_CommonFonts.customUiFont(1, true)
        color: _pt.available ? Cpp_ThemeManager.colors["text"]
                             : Cpp_ThemeManager.colors["placeholder_text"]
      }

      Label {
        text: _pt.detail
        Layout.fillWidth: true
        wrapMode: Label.WordWrap
        visible: text.length > 0
        color: Cpp_ThemeManager.colors["placeholder_text"]
      }
    }
  }

  //
  // A numeric tile of the preview dashboard
  //
  component Readout: Rectangle {
    id: _ro

    property string label
    property string value
    property string unit
    property color tint

    radius: 6
    border.width: 1
    implicitHeight: 58
    Layout.fillWidth: true
    Layout.preferredWidth: 1
    color: Cpp_ThemeManager.colors["widget_base"]
    border.color: Cpp_ThemeManager.colors["widget_border"]

    ColumnLayout {
      spacing: 2
      anchors.leftMargin: 10
      anchors.left: parent.left
      anchors.verticalCenter: parent.verticalCenter

      Label {
        text: _ro.label
        font: Cpp_Misc_CommonFonts.customUiFont(0.82, false)
        color: Cpp_ThemeManager.colors["placeholder_text"]
      }

      RowLayout {
        spacing: 4

        Label {
          text: _ro.value
          color: _ro.tint
          Layout.alignment: Qt.AlignBaseline
          font: Cpp_Misc_CommonFonts.customMonoFont(1.35, true)
        }

        Label {
          text: _ro.unit
          Layout.alignment: Qt.AlignBaseline
          font: Cpp_Misc_CommonFonts.customMonoFont(0.85, false)
          color: Cpp_ThemeManager.colors["placeholder_text"]
        }
      }
    }
  }

  dialogContent: Item {
    implicitWidth: root.preferredWidth
    implicitHeight: root.preferredHeight

    RowLayout {
      spacing: 0
      anchors.fill: parent

      //
      // The product running a motor speed loop on generated data. It spins down when the trial
      // is over, because no device connection is what limited mode means
      //
      Rectangle {
        id: _hero

        readonly property real span: 8
        readonly property real period: 2.5
        readonly property bool live: root.view !== "expired"
        readonly property real cycle: _hero.period * _hero.levels.length
        readonly property var levels: [0.3, 0.72, 0.5, 0.86, 0.4, 0.62]
        readonly property real seconds: _hero.cycle * (1 + _hero.phase)
        readonly property bool still: Cpp_Misc_GraphicsBackend.reduceMotion
        readonly property bool running: root.visible && _hero.live && !_hero.still
        readonly property color trace: _hero.live ? root.colors["widget_colors"][0]
                                                  : root.colors["placeholder_text"]

        property real phase: 0
        property real sampled: _hero.cycle
        property real gain: _hero.live ? 1 : 0

        function level(k) {
          const n = _hero.levels.length
          return _hero.levels[((k % n) + n) % n]
        }

        function setpoint(t) {
          return _hero.level(Math.floor(t / _hero.period))
        }

        function measured(t) {
          const k = Math.floor(t / _hero.period)
          const w = 2 * Math.PI / _hero.cycle
          var v = _hero.level(k - 3)
          for (var j = k - 2; j <= k; ++j) {
            const tau = t - j * _hero.period
            const ring = Math.cos(5.6 * tau) + 0.34 * Math.sin(5.6 * tau)
            v += (_hero.level(j) - _hero.level(j - 1)) * (1 - Math.exp(-1.9 * tau) * ring)
          }

          return v + Math.sin(t * w * 98) * 0.004 + Math.sin(t * w * 160) * 0.003
        }

        function current(t) {
          const speed = _hero.measured(t)
          return 6.2 + speed * 9 + Math.abs(_hero.setpoint(t) - speed) * 38
        }

        implicitWidth: 320
        Layout.fillHeight: true
        color: root.colors["dashboard_background"]

        Behavior on gain {
          enabled: !_hero.still

          NumberAnimation {
            duration: 900
            easing.type: Easing.OutCubic
          }
        }

        NumberAnimation {
          to: 1
          from: 0
          target: _hero
          property: "phase"
          running: _hero.running
          loops: Animation.Infinite
          duration: _hero.cycle * 1000
        }

        Timer {
          repeat: true
          interval: 200
          running: _hero.running
          onTriggered: _hero.sampled = _hero.seconds
        }

        Connections {
          target: Cpp_ThemeManager

          function onThemeChanged() {
            _traces.requestPaint()
          }
        }

        Rectangle {
          color: _hero.color
          width: parent.width
          y: -root.titlebarHeight
          height: root.titlebarHeight
        }

        ColumnLayout {
          spacing: 10
          anchors.margins: 18
          anchors.fill: parent

          RowLayout {
            spacing: 10
            Layout.bottomMargin: 6

            Image {
              Layout.preferredWidth: 32
              Layout.preferredHeight: 32
              sourceSize: Qt.size(64, 64)
              source: "qrc:/logo/icon.svg"
            }

            Label {
              text: Cpp_AppName
              Layout.fillWidth: true
              elide: Label.ElideRight
              color: root.colors["widget_text"]
              font: Cpp_Misc_CommonFonts.customUiFont(1.25, true)
            }

            Rectangle {
              border.width: 1
              color: "transparent"
              implicitHeight: 22
              radius: height / 2
              implicitWidth: _pill.implicitWidth + 18
              border.color: root.colors["widget_border"]

              RowLayout {
                id: _pill

                spacing: 6
                anchors.centerIn: parent

                Rectangle {
                  radius: 4
                  implicitWidth: 7
                  implicitHeight: 7
                  color: _hero.live ? root.colors["alarm_ok"] : root.colors["placeholder_text"]
                }

                Label {
                  color: root.colors["placeholder_text"]
                  font: Cpp_Misc_CommonFonts.customUiFont(0.82, false)
                  text: _hero.live ? qsTr("Demo data") : qsTr("Not connected")
                }
              }
            }
          }

          Rectangle {
            radius: 6
            border.width: 1
            Layout.fillWidth: true
            Layout.fillHeight: true
            color: root.colors["widget_base"]
            border.color: root.colors["widget_border"]

            Label {
              x: 10
              y: 8
              text: qsTr("Motor Speed (rpm)")
              color: root.colors["placeholder_text"]
              font: Cpp_Misc_CommonFonts.customUiFont(0.82, false)
            }

            RowLayout {
              y: 8
              spacing: 5
              anchors.rightMargin: 10
              anchors.right: parent.right

              Rectangle {
                implicitWidth: 10
                implicitHeight: 2
                color: root.colors["placeholder_text"]
              }

              Label {
                rightPadding: 6
                text: qsTr("Setpoint")
                color: root.colors["placeholder_text"]
                font: Cpp_Misc_CommonFonts.customUiFont(0.82, false)
              }

              Rectangle {
                implicitWidth: 10
                implicitHeight: 2
                color: _hero.trace
              }

              Label {
                text: qsTr("Measured")
                color: root.colors["placeholder_text"]
                font: Cpp_Misc_CommonFonts.customUiFont(0.82, false)
              }
            }

            Repeater {
              model: [3000, 2000, 1000, 0]

              Label {
                required property int index
                required property int modelData

                width: 34
                text: modelData
                horizontalAlignment: Label.AlignRight
                color: Cpp_ThemeManager.colors["placeholder_text"]
                y: _plot.y + _plot.height * index / 3 - height / 2
                font: Cpp_Misc_CommonFonts.customMonoFont(0.75, false)
              }
            }

            Item {
              id: _plot

              readonly property real pxPerSecond: width / _hero.span

              clip: true
              anchors.fill: parent
              anchors.topMargin: 36
              anchors.leftMargin: 42
              anchors.rightMargin: 12
              anchors.bottomMargin: 14

              Repeater {
                model: 4

                Rectangle {
                  required property int index

                  height: 1
                  opacity: 0.5
                  width: _plot.width
                  color: Cpp_ThemeManager.colors["widget_border"]
                  y: Math.min(_plot.height - 1, Math.round(_plot.height * index / 3))
                }
              }

              //
              // Two periods of the loop drawn once; scrolling it is a translation, not a repaint
              //
              Item {
                height: _plot.height
                width: 2 * _hero.cycle * _plot.pxPerSecond
                x: _plot.width - _hero.seconds * _plot.pxPerSecond

                Repeater {
                  model: 2 * _hero.levels.length

                  Rectangle {
                    required property int index

                    width: 1
                    opacity: 0.5
                    height: _plot.height
                    x: Math.round(index * _hero.period * _plot.pxPerSecond)
                    color: Cpp_ThemeManager.colors["widget_border"]
                  }
                }

                Canvas {
                  id: _traces

                  anchors.fill: parent
                  onWidthChanged: requestPaint()
                  onHeightChanged: requestPaint()

                  transform: Scale {
                    yScale: _hero.gain
                    origin.y: _traces.height
                  }

                  function trace(c, fn, tint, thickness) {
                    const h = height
                    c.lineWidth = thickness
                    c.strokeStyle = tint
                    c.beginPath()
                    c.moveTo(0, h - fn(0) * h)
                    for (var x = 2; x <= width; x += 2)
                      c.lineTo(x, h - fn(x / _plot.pxPerSecond) * h)

                    c.stroke()
                  }

                  onPaint: {
                    var c = getContext("2d")
                    c.reset()
                    c.lineJoin = "round"
                    c.globalAlpha = 0.9
                    _traces.trace(c, _hero.setpoint, root.colors["placeholder_text"], 1.2)
                    c.globalAlpha = 1
                    _traces.trace(c, _hero.measured, root.colors["widget_colors"][0], 1.8)
                  }
                }
              }

              Rectangle {
                height: 2
                width: _plot.width
                y: _plot.height - 2
                visible: !_hero.live
                color: root.colors["placeholder_text"]
              }
            }
          }

          RowLayout {
            spacing: 10
            Layout.fillWidth: true

            Readout {
              unit: qsTr("rpm")
              tint: _hero.trace
              label: qsTr("Speed")
              value: _hero.live ? Math.round(_hero.measured(_hero.sampled) * 3000) : "----"
            }

            Readout {
              unit: qsTr("A")
              label: qsTr("Phase Current")
              value: _hero.live ? _hero.current(_hero.sampled).toFixed(1) : "--.-"
              tint: _hero.live ? root.colors["widget_colors"][2]
                               : root.colors["placeholder_text"]
            }
          }
        }
      }

      Rectangle {
        implicitWidth: 1
        Layout.fillHeight: true
        color: root.colors["groupbox_border"]

        Rectangle {
          width: 1
          color: parent.color
          y: -root.titlebarHeight
          height: root.titlebarHeight
        }
      }

      //
      // One headline, one sentence, one primary action
      //
      ColumnLayout {
        id: _content

        spacing: 0
        Layout.margins: 32
        Layout.topMargin: 20
        Layout.fillWidth: true
        Layout.bottomMargin: 24
        Layout.fillHeight: true

        NumberAnimation {
          id: _fade

          to: 1
          from: 0
          duration: 220
          target: _content
          property: "opacity"
          easing.type: Easing.OutCubic
        }

        Label {
          Layout.fillWidth: true
          wrapMode: Label.WordWrap
          font: Cpp_Misc_CommonFonts.customUiFont(1.7, true)
          text: {
            if (root.view === "checking")
              return qsTr("Checking your trial…")

            if (root.view === "expired")
              return qsTr("Your trial has ended")

            if (root.view === "first")
              return qsTr("Welcome to %1").arg(Cpp_AppName)

            return root.days <= 1 ? qsTr("Last day of your trial")
                                  : qsTr("%1 days left in your trial").arg(root.days)
          }
        }

        Label {
          lineHeight: 1.15
          Layout.topMargin: 8
          Layout.fillWidth: true
          wrapMode: Label.WordWrap
          color: root.colors["placeholder_text"]
          font: Cpp_Misc_CommonFonts.customUiFont(1.08, false)
          text: {
            if (root.view === "checking")
              return qsTr("One moment while %1 confirms this version's trial.").arg(Cpp_AppName)

            if (root.view === "expired")
              return qsTr("%1 still opens, but it no longer connects to a device.").arg(Cpp_AppName)

            if (root.view === "trial")
              return qsTr("Every feature stays unlocked until the trial ends. " +
                          "A license keeps it that way.")

            return qsTr("See what your device is sending, live. " +
                        "Try every feature free for %1 days.").arg(root.trialLength)
          }
        }

        //
        // First run: what the trial is
        //
        ColumnLayout {
          spacing: 14
          Layout.topMargin: 26
          visible: root.view === "first"

          Point {
            title: qsTr("Everything is unlocked")
            detail: qsTr("Every driver, widget and export, with nothing held back.")
          }

          Point {
            title: qsTr("No account, no card")
            detail: qsTr("The trial starts on this computer with one click.")
          }

          Point {
            title: qsTr("Open source at the core")
            detail: qsTr("The GPLv3 edition is always free to build from source.")
          }
        }

        //
        // Trial running: where the user is in the trial
        //
        ColumnLayout {
          spacing: 8
          Layout.topMargin: 30
          visible: root.view === "trial"

          RowLayout {
            spacing: 3
            Layout.fillWidth: true

            Repeater {
              model: root.trialLength

              Rectangle {
                required property int index

                radius: 3
                implicitHeight: 6
                Layout.fillWidth: true
                color: {
                  if (index < root.trialLength - root.days)
                    return Cpp_ThemeManager.colors["mid"]

                  return root.lastDays ? Cpp_ThemeManager.colors["alarm_warning"]
                                       : Cpp_ThemeManager.colors["highlight"]
                }
              }
            }
          }

          RowLayout {
            Layout.fillWidth: true

            Label {
              color: root.colors["placeholder_text"]
              text: qsTr("Day %1 of %2").arg(root.dayNumber).arg(root.trialLength)
            }

            Item {
              Layout.fillWidth: true
            }

            Label {
              color: root.colors["placeholder_text"]
              text: qsTr("Personal, non-commercial use")
            }
          }
        }

        //
        // What limited mode keeps and what it drops: announced during the trial, stated after it
        //
        Label {
          Layout.topMargin: 22
          visible: root.view === "trial"
          text: qsTr("When the trial ends")
          font: Cpp_Misc_CommonFonts.customUiFont(1, true)
        }

        ColumnLayout {
          spacing: 12
          Layout.topMargin: root.view === "trial" ? 12 : 26
          visible: root.view === "expired" || root.view === "trial"

          Point {
            title: qsTr("Play back recorded files")
          }

          Point {
            title: qsTr("Open and edit projects")
          }

          Point {
            available: false
            title: qsTr("Connect to a device")
            detail: qsTr("Needs a license, or the GPLv3 edition built from source.")
          }
        }

        BusyIndicator {
          Layout.topMargin: 30
          running: root.view === "checking"
          visible: root.view === "checking"
        }

        Item {
          Layout.fillHeight: true
        }

        CheckBox {
          id: _dontNag

          objectName: "welcome.dontRemind"

          leftPadding: -6
          Layout.bottomMargin: 6
          text: qsTr("Skip this window at startup")
          visible: root.view === "trial" && root.days > 1
        }

        PrimaryButton {
          id: _continue

          objectName: "welcome.continue"

          visible: root.view !== "expired"
          enabled: !Cpp_Licensing_Trial.busy
          busy: root.view === "first" && Cpp_Licensing_Trial.busy
          text: {
            if (root.view !== "first")
              return qsTr("Continue")

            return busy ? qsTr("Starting your trial…") : qsTr("Start Free Trial")
          }

          onClicked: {
            if (root.view === "first") {
              Cpp_Licensing_Trial.enableTrial()
              return
            }

            app.dontNag = _dontNag.checked
            root.openMainWindow()
          }
        }

        PrimaryButton {
          id: _upgrade

          objectName: "welcome.upgrade"

          text: qsTr("See Plans")
          visible: root.view === "expired"
          onClicked: Cpp_Licensing_Polar.buy()
        }

        RowLayout {
          spacing: 8
          Layout.topMargin: 8
          Layout.fillWidth: true

          Widgets.PushButton {
            objectName: "welcome.activate"

            Layout.fillWidth: true
            Layout.preferredWidth: 1
            Layout.preferredHeight: 30
            text: qsTr("Enter License Key")
            onClicked: app.showLicenseDialog()
          }

          Widgets.PushButton {
            objectName: "welcome.plans"

            Layout.fillWidth: true
            text: qsTr("See Plans")
            Layout.preferredWidth: 1
            Layout.preferredHeight: 30
            visible: root.view !== "expired"
            onClicked: Cpp_Licensing_Polar.buy()
          }

          Widgets.PushButton {
            objectName: "welcome.limitedMode"

            Layout.fillWidth: true
            Layout.preferredWidth: 1
            Layout.preferredHeight: 30
            visible: root.view === "expired"
            text: qsTr("Open in Limited Mode")
            onClicked: root.openMainWindow()
          }
        }
      }
    }
  }
}
