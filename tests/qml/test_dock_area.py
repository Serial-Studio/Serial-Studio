# SPDX-License-Identifier: GPL-3.0-or-later
# Copyright (C) 2020-2026 Alex Spataru
"""
Offscreen checks of the docking component (spec 0135): app/qml/Widgets/Docking.

Loads the real QML under PySide6 with stub theme and font objects, so it needs neither a
build nor a running app. The panes are stand-ins shaped like the overview's two: a scrolled
Flickable, and a form behind a Loader holding a text field.

Run: pytest tests/qml -v
"""

import os
import sys
from pathlib import Path

import pytest

os.environ.setdefault("QT_QPA_PLATFORM", "offscreen")
os.environ.setdefault("QT_QUICK_CONTROLS_STYLE", "Fusion")

pytest.importorskip("PySide6")

from PySide6.QtCore import Property, QObject, QPoint, QSettings, Qt, QUrl  # noqa: E402
from PySide6.QtGui import QFont, QGuiApplication  # noqa: E402
from PySide6.QtQml import QQmlExpression  # noqa: E402
from PySide6.QtQuick import QQuickItem, QQuickView  # noqa: E402
from PySide6.QtTest import QTest  # noqa: E402

DOCK_DIR = Path(__file__).resolve().parents[2] / "app" / "qml" / "Widgets" / "Docking"

HARNESS = """
import QtQuick
import QtQuick.Controls
import "%(dock)s"

Item {
  id: harness

  property alias dock: dock

  DockArea {
    id: dock

    mirrored: %(mirrored)s
    anchors.fill: parent
    settingsKey: "%(key)s"
    content: canvas

    DockPane {
      paneId: "palette"
      title: "Palette"
      preferredSize: 172
      minimumSize: 140
      defaultEdge: "left"

      Flickable {
        property int built: 0

        objectName: "flick"
        anchors.fill: parent
        contentHeight: 2000
        Component.onCompleted: built++
      }
    }

    DockPane {
      paneId: "inspector"
      title: "Inspector"
      preferredSize: 320
      minimumSize: 220
      defaultEdge: "right"

      Loader {
        active: true
        anchors.fill: parent
        sourceComponent: ScrollView {
          TextField {
            property int built: 0

            objectName: "field"
            Component.onCompleted: built++
          }
        }
      }
    }
  }

  Rectangle {
    id: canvas

    objectName: "canvas"
  }
}
"""


class Theme(QObject):
    def _colors(self):
        return {
            "groupbox_background": "#f0f0f0",
            "groupbox_border": "#b0b0b0",
            "highlight": "#2a82da",
            "text": "#202020",
        }

    colors = Property("QVariantMap", _colors, constant=True)


class Fonts(QObject):
    def _ui(self):
        return QFont()

    def _bold(self):
        font = QFont()
        font.setBold(True)
        return font

    uiFont = Property(QFont, _ui, constant=True)
    boldUiFont = Property(QFont, _bold, constant=True)


@pytest.fixture(scope="session")
def app(tmp_path_factory):
    instance = QGuiApplication.instance() or QGuiApplication(sys.argv)
    instance.setOrganizationName("SerialStudioDockTest")
    instance.setApplicationName("dock-area")
    QSettings.setDefaultFormat(QSettings.IniFormat)
    QSettings.setPath(
        QSettings.IniFormat,
        QSettings.UserScope,
        str(tmp_path_factory.mktemp("settings")),
    )
    return instance


class Area:
    """One harness window and the DockArea inside it."""

    def __init__(self, app, tmp_path, key="", mirrored=False, width=1000, height=600):
        self.app = app
        self.theme = Theme()
        self.fonts = Fonts()
        source = tmp_path / f"harness_{key or 'unsaved'}_{int(mirrored)}.qml"
        source.write_text(
            HARNESS
            % {
                "dock": DOCK_DIR.as_uri(),
                "key": key,
                "mirrored": "true" if mirrored else "false",
            }
        )

        self.view = QQuickView()
        self.view.rootContext().setContextProperty("Cpp_ThemeManager", self.theme)
        self.view.rootContext().setContextProperty("Cpp_Misc_CommonFonts", self.fonts)
        self.view.setResizeMode(QQuickView.SizeRootObjectToView)
        self.view.resize(width, height)
        self.view.setSource(QUrl.fromLocalFile(str(source)))
        assert self.view.status() == QQuickView.Ready, self.view.errors()
        self.view.show()
        self.settle()

    def settle(self):
        QTest.qWait(30)
        self.app.processEvents()

    def js(self, code):
        expression = QQmlExpression(
            self.view.rootContext(), self.view.rootObject(), code
        )
        result = expression.evaluate()
        assert not expression.hasError(), expression.error().toString()
        self.settle()
        return result[0] if isinstance(result, tuple) else result

    def item(self, name):
        pending = [self.view.rootObject()]
        while pending:
            candidate = pending.pop()
            if candidate.objectName() == name:
                return candidate

            pending.extend(candidate.childItems())

        raise AssertionError(f"no item named {name}")

    def edge_of(self, pane):
        return self.js(f"dock.edgeOf('{pane}')")

    def resize(self, width, height=600):
        self.view.resize(width, height)
        self.settle()

    def close(self):
        self.view.setSource(QUrl())
        self.view.close()
        self.view.deleteLater()
        self.settle()


@pytest.fixture
def area(app, tmp_path):
    instance = Area(app, tmp_path)
    yield instance
    instance.close()


def test_first_run_matches_the_old_fixed_strips(area):
    assert area.edge_of("palette") == "left"
    assert area.edge_of("inspector") == "right"
    assert area.js("dock.folded") is False
    assert area.item("flick").width() == 172
    assert area.item("canvas").width() == 1000 - 172 - 320 - 2


def test_first_run_mirrors_in_a_right_to_left_language(app, tmp_path):
    mirrored = Area(app, tmp_path, mirrored=True)
    try:
        assert mirrored.edge_of("palette") == "right"
        assert mirrored.edge_of("inspector") == "left"
    finally:
        mirrored.close()


def test_pane_state_survives_every_move_and_a_stack(area):
    flick = area.item("flick")
    field = area.item("field")
    flick.setProperty("contentY", 321)
    field.setProperty("text", "half-typed")

    for pane, edge in [
        ("palette", "right"),
        ("palette", "bottom"),
        ("inspector", "left"),
        ("inspector", "bottom"),
        ("palette", "left"),
        ("inspector", "left"),
        ("inspector", "right"),
    ]:
        area.js(f"dock.movePane('{pane}', '{edge}')")
        assert area.edge_of(pane) == edge
        assert area.item("flick") is flick
        assert area.item("field") is field
        assert flick.property("contentY") == 321
        assert field.property("text") == "half-typed"

    assert flick.property("built") == 1
    assert field.property("built") == 1


def test_stacked_panes_share_one_edge_and_show_one_at_a_time(area):
    area.js("dock.movePane('inspector', 'left')")
    assert area.js("dock.leftPanes.length") == 2
    assert area.js("dock.rightPanes.length") == 0
    assert area.js("dock.currentOf('left')") == "inspector"
    assert area.item("field").isVisible()
    assert not area.item("flick").isVisible()

    area.js("dock.selectPane('palette')")
    assert area.item("flick").isVisible()
    assert not area.item("field").isVisible()
    assert area.item("canvas").width() == 1000 - 220 - 1


def test_hidden_pane_leaves_its_stack_and_returns_to_its_place(area):
    area.js("dock.movePane('palette', 'right')")
    area.js("dock.paneById('palette').shown = false")
    assert area.js("dock.rightPanes.length") == 1
    assert not area.item("flick").isVisible()

    area.js("dock.paneById('palette').shown = true")
    assert area.edge_of("palette") == "right"
    assert area.js("dock.rightPanes.length") == 2

    area.js("dock.paneById('inspector').shown = false")
    area.js("dock.paneById('palette').shown = false")
    assert area.item("canvas").width() == 1000


def test_narrow_area_folds_to_rails_and_unfolds_at_the_former_sizes(area):
    area.resize(603)
    assert area.js("dock.folded") is True
    assert area.item("canvas").width() == 603 - 2 * 28
    assert area.item("canvas").width() >= 240
    assert not area.item("flick").isVisible()

    area.js("dock.toggleRail('left', 'palette')")
    assert area.js("dock.openEdge") == "left"
    assert area.item("flick").isVisible()
    assert area.item("canvas").width() == 603 - 2 * 28

    area.js("dock.toggleRail('left', 'palette')")
    assert area.js("dock.openEdge") == ""
    assert not area.item("flick").isVisible()

    area.resize(1000)
    assert area.js("dock.folded") is False
    assert area.item("flick").width() == 172
    assert area.item("field").isVisible()


def test_rail_button_is_reachable_by_name_and_opens_its_pane(area):
    area.resize(603)
    button = area.item("dock..rail.inspector")
    center = button.mapToScene(button.boundingRect().center()).toPoint()
    QTest.mouseClick(area.view, Qt.LeftButton, Qt.NoModifier, center)
    area.settle()
    assert area.js("dock.openEdge") == "right"
    assert area.item("field").isVisible()


def test_drop_targets_and_a_drop_onto_the_other_stack(area):
    area.js("dock.beginDrag('inspector')")
    edges = sorted(area.js("dock.dropTargets.map(t => t.edge).join(',')").split(","))
    assert edges == ["bottom", "left"]

    area.js("dock.dragTo(500, 300)")
    assert area.js("dock.hoverEdge") == ""
    area.js("dock.endDrag(500, 300)")
    assert area.edge_of("inspector") == "right"

    area.js("dock.beginDrag('inspector')")
    area.js("dock.dragTo(40, 300)")
    assert area.js("dock.hoverEdge") == "left"
    area.js("dock.endDrag(40, 300)")
    assert area.edge_of("inspector") == "left"
    assert area.js("dock.dragId") == ""


def test_pointer_drag_of_a_caption_moves_the_pane(area):
    tab = area.item("dock..tab.inspector")
    start = tab.mapToScene(tab.boundingRect().center()).toPoint()
    QTest.mousePress(area.view, Qt.LeftButton, Qt.NoModifier, start)
    for step in range(1, 9):
        QTest.mouseMove(area.view, QPoint(start.x(), start.y() + step * 70))
        area.settle()

    assert area.js("dock.dragId") == "inspector"
    assert area.js("dock.hoverEdge") == "bottom"
    QTest.mouseRelease(
        area.view, Qt.LeftButton, Qt.NoModifier, QPoint(start.x(), start.y() + 560)
    )
    area.settle()
    assert area.edge_of("inspector") == "bottom"


def test_pointer_drag_of_a_background_tab_separates_it(area):
    area.js("dock.movePane('inspector', 'left')")
    tab = area.item("dock..tab.palette")
    start = tab.mapToScene(tab.boundingRect().center()).toPoint()
    QTest.mousePress(area.view, Qt.LeftButton, Qt.NoModifier, start)
    for step in range(1, 9):
        QTest.mouseMove(
            area.view, QPoint(start.x() + step * 115, start.y() + step * 30)
        )
        area.settle()

    assert area.js("dock.dragId") == "palette"
    assert area.js("dock.hoverEdge") == "right"
    QTest.mouseRelease(
        area.view,
        Qt.LeftButton,
        Qt.NoModifier,
        QPoint(start.x() + 920, start.y() + 240),
    )
    area.settle()
    assert area.edge_of("palette") == "right"
    assert area.edge_of("inspector") == "left"


def test_saved_state_round_trips_through_a_fresh_instance(app, tmp_path):
    first = Area(app, tmp_path)
    first.js("dock.movePane('inspector', 'left')")
    first.js("dock.selectPane('palette')")
    first.js("dock.setSize('left', 260)")
    state = first.js("dock.saveState()")
    first.close()

    second = Area(app, tmp_path)
    try:
        assert second.js(f"dock.restoreState('{state}')") is True
        assert second.js("dock.layout.left.panes.join(',')") == "palette,inspector"
        assert second.js("dock.currentOf('left')") == "palette"
        assert second.item("flick").width() == 260
    finally:
        second.close()


def test_unreadable_or_stale_state_falls_back_safely(area):
    assert area.js("dock.restoreState('not json')") is False
    assert area.edge_of("palette") == "left"

    stale = '{"version":1,"edges":{"left":{"panes":["gone","palette","palette"]}},"sizes":{}}'
    assert area.js(f"dock.restoreState('{stale}')") is True
    assert area.js("dock.layout.left.panes.join(',')") == "palette"
    assert area.edge_of("inspector") == "right"


def test_arrangement_persists_under_the_settings_key(app, tmp_path):
    first = Area(app, tmp_path, key="HarnessOverview")
    first.js("dock.movePane('palette', 'bottom')")
    first.close()

    second = Area(app, tmp_path, key="HarnessOverview")
    try:
        assert second.edge_of("palette") == "bottom"
        assert second.edge_of("inspector") == "right"
    finally:
        second.close()
