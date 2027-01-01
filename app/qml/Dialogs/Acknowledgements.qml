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

  objectName: "acknowledgements"

  //
  // Window options
  //
  title: qsTr("Acknowledgements")

  //
  // Fixed width; the height follows the layout
  //
  preferredWidth: 640
  preferredHeight: layout.implicitHeight

  //
  // Window controls
  //
  dialogContent: Item {
    implicitWidth: root.preferredWidth
    implicitHeight: layout.implicitHeight

    ColumnLayout {
      id: layout

      spacing: 12
      anchors.fill: parent

      ScrollView {
        Layout.fillWidth: true
        Layout.preferredHeight: 480

        TextArea {
          readOnly: true
          textFormat: TextArea.MarkdownText
          text: Cpp_Misc_Translator.acknowledgementsText
          wrapMode: TextArea.WrapAtWordBoundaryOrAnywhere
        }
      }

      RowLayout {
        spacing: 8
        Layout.topMargin: 8
        Layout.fillWidth: true

        Widgets.IconButton {
          objectName: "acknowledgements.aboutQt"

          text: qsTr("About Qt…")
          onClicked: Cpp_Misc_Utilities.aboutQt()
          icon.source: "qrc:/icons/buttons/info.svg"
        }

        Item {
          Layout.fillWidth: true
        }

        Widgets.IconButton {
          objectName: "acknowledgements.close"

          text: qsTr("Close")
          onClicked: root.close()
          icon.source: "qrc:/icons/buttons/close.svg"
        }
      }
    }
  }
}
