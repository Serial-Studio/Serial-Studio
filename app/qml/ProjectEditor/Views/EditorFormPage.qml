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
import QtQml.Models
import QtQuick.Layouts
import QtQuick.Controls

import SerialStudio

//
// Body of one editor page: a headline with the item's own actions, its form in a card, then
// any further sections the page adds below it
//
ScrollView {
  id: root

  property var formModel: null
  property bool searchable: true
  property real parameterMaximum: 256
  property alias banner: _banner.data
  property real parameterFraction: 0.3
  property alias leading: _leading.data
  property alias actions: _actions.data
  property alias tableDelegate: _delegate
  default property alias sections: _sections.data

  //
  // Where the selected item sits in the project tree, outermost first; empty at the top level
  //
  readonly property var breadcrumb: {
    const selection = Cpp_JSON_ProjectEditor.selectionModel
    if (!selection || !selection.model)
      return []

    const parts = []
    const model = selection.model
    let index = model.parent(selection.currentIndex)
    while (index.valid && parts.length < 16) {
      parts.unshift({ "text": model.data(index, ProjectEditor.TreeViewText), "index": index })
      index = model.parent(index)
    }

    return parts
  }

  //
  // Open the page of one ancestor named in the breadcrumb
  //
  function openAncestor(index) {
    const selection = Cpp_JSON_ProjectEditor.selectionModel
    if (selection && index.valid)
      selection.setCurrentIndex(index, ItemSelectionModel.ClearAndSelect)
  }

  contentWidth: width
  Layout.fillWidth: true
  Layout.fillHeight: true
  contentHeight: _content.implicitHeight + 32
  ScrollBar.vertical.policy: _content.implicitHeight + 32 > root.height ? ScrollBar.AlwaysOn
                                                                        : ScrollBar.AsNeeded

  ColumnLayout {
    id: _content

    x: 16
    y: 16
    spacing: 8
    width: root.width - 32 - (_content.implicitHeight + 32 > root.height ? 10 : 0)

    //
    // Top row: where the item sits in the project, and what can be done with it as a whole.
    // The item's own name is the pane caption above, so it is not repeated here.
    //
    RowLayout {
      spacing: 8
      Layout.fillWidth: true
      visible: root.breadcrumb.length > 0 || _actions.visibleChildren.length > 0

      Item {
        clip: true
        Layout.fillWidth: true
        implicitHeight: _crumbs.implicitHeight

        Row {
          id: _crumbs

          spacing: 6

          Repeater {
            model: root.breadcrumb

            delegate: Row {
              id: _crumb

              required property int index
              required property var modelData

              spacing: 6

              Label {
                text: "\u203a"
                visible: _crumb.index > 0
                color: Cpp_ThemeManager.colors["placeholder_text"]
              }

              Label {
                text: _crumb.modelData.text
                font.underline: _crumbHover.hovered
                Accessible.role: Accessible.Link
                Accessible.name: _crumb.modelData.text
                color: _crumbHover.hovered ? Cpp_ThemeManager.colors["text"]
                                           : Cpp_ThemeManager.colors["placeholder_text"]

                HoverHandler {
                  id: _crumbHover

                  cursorShape: Qt.PointingHandCursor
                }

                TapHandler {
                  onTapped: root.openAncestor(_crumb.modelData.index)
                }
              }
            }
          }
        }
      }

      RowLayout {
        id: _actions

        spacing: 8
      }
    }

    //
    // Optional status line of the page, between the headline and the form
    //
    RowLayout {
      id: _banner

      spacing: 8
      Layout.fillWidth: true
      visible: visibleChildren.length > 0
    }

    //
    // Sections that decide what the form below is about, such as the widget tiles
    //
    ColumnLayout {
      id: _leading

      spacing: 8
      Layout.fillWidth: true
      visible: visibleChildren.length > 0
    }

    //
    // Form of the selected item
    //
    Rectangle {
      radius: 8
      border.width: 1
      Layout.topMargin: 4
      Layout.fillWidth: true
      implicitHeight: _delegate.implicitHeight + 2
      color: Cpp_ThemeManager.colors["groupbox_background"]
      border.color: Cpp_ThemeManager.colors["groupbox_border"]

      TableDelegate {
        id: _delegate

        x: 1
        y: 1
        flat: true
        headerVisible: false
        spacerVisible: false
        width: parent.width - 2
        searchable: root.searchable
        parameterWidth: Math.min(_delegate.width * root.parameterFraction, root.parameterMaximum)

        Binding {
          target: _delegate
          value: root.formModel
          property: "modelPointer"
        }
      }
    }

    //
    // Sections the page adds under its form
    //
    ColumnLayout {
      id: _sections

      spacing: 8
      Layout.fillWidth: true
    }
  }
}
