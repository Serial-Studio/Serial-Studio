# SPDX-License-Identifier: GPL-3.0-or-later
# Copyright (C) 2020-2026 Alex Spataru
"""
Plot axis guards (found while fixing GHSA-m9wm-gpx8-3rfj): app/qml/Widgets/PlotWidget.

QtGraphs walks from an axis' tick anchor to its visible edge one tick at a time, with no bound.
A declared plot range of 1e17, or a recorded pan of 1e300, made that walk endless and froze the
window. Each case builds a real QtGraphs axis from the real PlotFormatter.qml guards in a child
process with a deadline, so a walk that never ends fails the test instead of hanging it.

Run: pytest tests/qml -v
"""

import os
import re
import subprocess
import sys
from pathlib import Path

import pytest

pytest.importorskip("PySide6")
pytest.importorskip("PySide6.QtGraphs")

WIDGETS = Path(__file__).resolve().parents[2] / "app" / "qml" / "Widgets"
PLOT_WIDGET = WIDGETS / "PlotWidget.qml"

DEADLINE_S = 15

HARNESS = """
import QtQuick
import QtGraphs
import "%(parts)s" as Parts

Item {
  id: root

  width: 400
  height: 300

  property real yMin: %(min)s
  property real yMax: %(max)s
  property real zoom: %(zoom)s
  property real pan: %(pan)s
  property real settledPlotW: %(pixels)s
  property real settledPlotH: %(pixels)s
  property bool logX: false
  property bool logY: false
  property bool timeAxis: false

  readonly property real yVisibleRange: (yMax - yMin) / zoom
  readonly property real yVisibleMin: yMin + (yMax - yMin) / 2 + pan - yVisibleRange / 2
  readonly property real yVisibleMax: yVisibleMin + yVisibleRange
  readonly property real yTickInterval: _format.safeTickInterval(
                                          _format.smartIntervalY(yVisibleMin, yVisibleMax),
                                          yVisibleMin, yVisibleMax)

  Parts.PlotFormatter {
    id: _format

    plot: root
  }

  GraphsView {
    anchors.fill: parent

    axisX: ValueAxis {
      min: 0
      max: 1
    }

    axisY: ValueAxis {
      min: root.yMin
      max: root.yMax
      zoom: root.zoom
      pan: root.pan
      tickInterval: root.yTickInterval
      tickAnchor: _format.safeTickAnchor(root.yMin, root.yMin, root.yMax, root.yVisibleMin,
                                         root.yTickInterval)
    }

    LineSeries {
      XYPoint { x: 0; y: 0 }
      XYPoint { x: 1; y: 1 }
    }
  }
}
"""

CHILD = """
import sys
from PySide6.QtCore import Property, QObject, QTimer, QUrl, Slot
from PySide6.QtGui import QFont, QGuiApplication
from PySide6.QtQuick import QQuickView


class Fonts(QObject):
    def _revision(self):
        return 0

    widgetFontRevision = Property(int, _revision, constant=True)

    @Slot(float, result=QFont)
    @Slot(float, bool, result=QFont)
    def widgetFont(self, scale, bold=False):
        return QFont()


app = QGuiApplication(sys.argv)
fonts = Fonts()
view = QQuickView()
view.rootContext().setContextProperty("Cpp_Misc_CommonFonts", fonts)
view.setSource(QUrl.fromLocalFile(sys.argv[1]))
assert view.status() == QQuickView.Ready, view.errors()
view.show()
QTimer.singleShot(700, app.quit)
app.exec()
interval = view.rootObject().property("yTickInterval")
print("INTERVAL=%r" % interval)
"""


def polish(tmp_path, low, high, zoom="1", pan="0", pixels="0"):
    """Lays the axis out once and returns the tick period it used."""
    source = tmp_path / "harness.qml"
    source.write_text(
        HARNESS
        % {
            "parts": (WIDGETS / "PlotWidget").as_uri(),
            "min": low,
            "max": high,
            "zoom": zoom,
            "pan": pan,
            "pixels": pixels,
        }
    )
    env = dict(os.environ, QT_QPA_PLATFORM="offscreen")
    try:
        done = subprocess.run(
            [sys.executable, "-c", CHILD, str(source)],
            capture_output=True,
            text=True,
            timeout=DEADLINE_S,
            env=env,
        )
    except subprocess.TimeoutExpired:
        pytest.fail(
            f"axis {low}..{high} zoom {zoom} pan {pan} froze for {DEADLINE_S} s"
        )

    assert done.returncode == 0, done.stderr
    line = [row for row in done.stdout.splitlines() if row.startswith("INTERVAL=")]
    assert line, done.stdout + done.stderr
    return float(line[-1][len("INTERVAL=") :])


@pytest.mark.parametrize(
    "low, high",
    [
        ("-1e17", "1e17"),
        ("1e16", "2e16"),
        ("1e17", "1e17 + 16"),
        ("-1e300", "1e300"),
        ("-1.7e308", "1.7e308"),
        ("0", "5e-324"),
    ],
)
@pytest.mark.parametrize("pixels", ["0", "240"])
def test_a_declared_plot_range_does_not_freeze_the_axis(tmp_path, low, high, pixels):
    polish(tmp_path, low, high, pixels=pixels)


@pytest.mark.parametrize(
    "zoom, pan",
    [
        ("1", "1e12"),
        ("1", "1e300"),
        ("1", "-1e300"),
        ("1e18", "0"),
        ("1e300", "0.25"),
        ("100", "1.7e308"),
    ],
)
def test_a_recorded_zoom_or_pan_does_not_freeze_the_axis(tmp_path, zoom, pan):
    polish(tmp_path, "0", "1", zoom=zoom, pan=pan, pixels="240")


def test_an_ordinary_axis_keeps_its_fitted_period(tmp_path):
    interval = polish(tmp_path, "0", "100", pixels="240")
    assert interval in (20.0, 25.0, 50.0)
    assert polish(tmp_path, "-1", "1", zoom="4", pan="0.5", pixels="240") <= 0.5


def test_the_plot_widget_binds_both_axes_through_the_guards():
    text = PLOT_WIDGET.read_text()
    for axis in ("x", "y"):
        assert re.search(
            rf"{axis}TickInterval:\s*_format\.safeTickInterval\(", text
        ), f"{axis} tick interval skips safeTickInterval"

    assert len(re.findall(r"tickInterval:\s*root\.[xy]TickInterval\b", text)) == 2
    anchors = re.findall(r"tickAnchor:\s*_format\.safeTickAnchor\(", text)
    assert len(anchors) == 2, "an axis sets its tick anchor without safeTickAnchor"
