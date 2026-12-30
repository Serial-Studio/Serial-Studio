# SPDX-License-Identifier: GPL-3.0-or-later
# Copyright (C) 2020-2026 Alex Spataru
"""
Tick math of the gauge and the meter (GHSA-m9wm-gpx8-3rfj): app/qml/Widgets/Dashboard.

A device declaration or a project file sets the tick count and the range, so both tick
functions must return a short list for any number. Each call runs the real InstrumentBase.qml
in a child process with a deadline: a loop that never ends fails the test instead of hanging it.

Run: pytest tests/qml -v
"""

import json
import os
import subprocess
import sys
from pathlib import Path

import pytest

pytest.importorskip("PySide6")

INSTRUMENT = (
    Path(__file__).resolve().parents[2]
    / "app"
    / "qml"
    / "Widgets"
    / "Dashboard"
    / "InstrumentBase.qml"
)

DEADLINE_S = 15
MAX_TICKS = 100

CHILD = """
import json, sys
from PySide6.QtCore import Property, QObject, QUrl
from PySide6.QtGui import QColor, QGuiApplication
from PySide6.QtQml import QQmlComponent, QQmlEngine, QQmlExpression


class Theme(QObject):
    def _styles(self):
        return {}

    def _colors(self):
        return {"widget_base": QColor("#202020")}

    styles = Property("QVariantMap", _styles, constant=True)
    colors = Property("QVariantMap", _colors, constant=True)


app = QGuiApplication(sys.argv)
engine = QQmlEngine()
theme = Theme()
engine.rootContext().setContextProperty("Cpp_ThemeManager", theme)
component = QQmlComponent(engine, QUrl.fromLocalFile(sys.argv[1]))
root = component.create()
assert root is not None, component.errors()
expression = QQmlExpression(engine.rootContext(), root, "JSON.stringify(%s)" % sys.argv[2])
result = expression.evaluate()
assert not expression.hasError(), expression.error().toString()
print("TICKS=" + (result[0] if isinstance(result, tuple) else result))
"""


def ticks(call):
    """The array one tick function returns, or a failure when it does not return in time."""
    env = dict(os.environ, QT_QPA_PLATFORM="offscreen")
    try:
        done = subprocess.run(
            [sys.executable, "-c", CHILD, str(INSTRUMENT), call],
            capture_output=True,
            text=True,
            timeout=DEADLINE_S,
            env=env,
        )
    except subprocess.TimeoutExpired:
        pytest.fail(f"{call} did not return within {DEADLINE_S} s")

    assert done.returncode == 0, done.stderr
    line = [row for row in done.stdout.splitlines() if row.startswith("TICKS=")]
    assert line, done.stdout + done.stderr
    return json.loads(line[-1][len("TICKS=") :])


def test_a_declared_tick_count_is_capped():
    values = ticks("evenTickValues(0, 100, 2000000000)")
    assert len(values) == MAX_TICKS
    assert values[0] == 0
    assert values[-1] == 100


@pytest.mark.parametrize("count", ["1e308", "Infinity", "NaN", "-5", "2.5"])
def test_an_odd_tick_count_stays_bounded(count):
    assert len(ticks(f"evenTickValues(0, 100, {count})")) <= MAX_TICKS


def test_a_range_below_the_precision_of_its_values_ends():
    values = ticks("niceTickValues(1e17, 1e17 + 16, 5)")
    assert 1 <= len(values) <= MAX_TICKS
    assert values == sorted(set(values))


@pytest.mark.parametrize(
    "call",
    [
        "niceTickValues(1e300, 1e300 * (1 + 1e-15), 9)",
        "niceTickValues(-1e308, 1e308, 5)",
        "niceTickValues(0, 5e-324, 5)",
        "niceTickValues(0, 100, 1e9)",
        "niceTickValues(0, 100, Infinity)",
        "niceTickValues(NaN, 100, 5)",
        "niceTickValues(0, Infinity, 5)",
        "niceTickValues(-Infinity, Infinity, 5)",
        "evenTickValues(-1e308, 1e308, 7)",
        "evenTickValues(-Infinity, Infinity, 7)",
    ],
)
def test_hostile_ranges_stay_bounded(call):
    assert len(ticks(call)) <= MAX_TICKS


def test_ordinary_ranges_keep_their_ticks():
    assert ticks("evenTickValues(0, 100, 5)") == [0, 25, 50, 75, 100]
    assert ticks("niceTickValues(0, 100, 5)") == [0, 20, 40, 60, 80, 100]
    assert ticks("niceTickValues(-1, 1, 5)") == [-1, -0.5, 0, 0.5, 1]
    assert ticks("niceTickValues(0, 0, 5)") == [0, 0]
