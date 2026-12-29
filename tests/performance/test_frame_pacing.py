"""
Dashboard Frame Pacing (spec 0145, AC3 / AC4)

Streams CSV frames at 1 kHz from a local TCP feeder into the running Serial
Studio, drives a project of ten time plots, and reads the pacing figures that
dashboard.getStatus returns: display ticks, late ticks, and how long a changed
tick waited for the main window to present a frame.

With a window the tick count must grow by about the refresh rate each second
and frames must be measured. A headless app has no window, so it must report
that nothing is measured and return zeros. Each case skips in the other mode.

WARNING: the test REPLACES the project open in the running app and
connects/disconnects it. Run it deliberately, never with unsaved work.
Needs the API server on 127.0.0.1:7777. If the app shows a consent prompt for
project.loadJson, approve it, or start the app with
SERIAL_STUDIO_API_AUTO_CONSENT=1 (headless).

Run with `pytest -s` to print the late shares; spec 0145 AC8 records them.

Copyright (C) 2020-2026 Alex Spataru
SPDX-License-Identifier: GPL-3.0-or-later OR LicenseRef-SerialStudio-Commercial
"""

import math
import socket
import sys
import threading
import time
from pathlib import Path

import pytest

sys.path.insert(0, str(Path(__file__).parent.parent))

from utils import SerialStudioClient
from utils.api_client import APIError

RATE_HZ = 1000
PLOTS = 10
WARMUP_S = 3.0
WINDOW_S = 5.0
FIGURES = ("ticks", "lateTicks", "worstTickMs", "frames", "lateFrames", "worstFrameMs")


def _api_up():
    try:
        socket.create_connection(("127.0.0.1", 7777), timeout=1.0).close()
        return True
    except OSError:
        return False


pytestmark = [
    pytest.mark.performance,
    pytest.mark.skipif(
        not _api_up(), reason="Serial Studio API (127.0.0.1:7777) is down"
    ),
]


class Feeder:
    """TCP server that streams `v1,...,vN` lines at RATE_HZ to one client."""

    def __init__(self, ncols):
        self.ncols = ncols
        self.stop = False
        self.srv = socket.socket(socket.AF_INET, socket.SOCK_STREAM)
        self.srv.setsockopt(socket.SOL_SOCKET, socket.SO_REUSEADDR, 1)
        self.srv.bind(("127.0.0.1", 0))
        self.srv.listen(1)
        self.port = self.srv.getsockname()[1]
        self.thread = threading.Thread(target=self._accept, daemon=True)
        self.thread.start()

    def _accept(self):
        self.srv.settimeout(0.5)
        while not self.stop:
            try:
                conn, _ = self.srv.accept()
            except OSError:
                continue
            self._stream(conn)

    def _stream(self, conn):
        i, per_tick, nxt = 0, max(1, RATE_HZ // 100), time.perf_counter()
        while not self.stop:
            buf = []
            for _ in range(per_tick):
                vals = ",".join(
                    f"{math.sin(i * 0.01 + k):.4f}" for k in range(self.ncols)
                )
                buf.append(f"{vals}\n")
                i += 1
            try:
                conn.sendall("".join(buf).encode())
            except OSError:
                return
            nxt += 0.01
            time.sleep(max(0.0, nxt - time.perf_counter()))

    def close(self):
        self.stop = True
        self.thread.join(timeout=2.0)
        self.srv.close()


def _project():
    datasets = [
        {"title": f"D{k}", "value": "", "index": k + 1, "graph": True, "units": ""}
        for k in range(PLOTS)
    ]
    return {
        "title": "SS0145 Frame Pacing",
        "frameStart": "",
        "frameEnd": "\n",
        "frameDetection": 1,
        "decoder": 0,
        "sources": [
            {
                "sourceId": 0,
                "title": "Sim",
                "busType": 1,
                "frameStart": "",
                "frameEnd": "\n",
                "frameDetection": 1,
                "checksumAlgorithm": "",
                "decoderMethod": 0,
                "connectionSettings": {},
            }
        ],
        "groups": [
            {"title": "Data", "widget": "", "sourceId": 0, "datasets": datasets}
        ],
        "actions": [],
    }


def _status():
    with SerialStudioClient() as api:
        return api.command("dashboard.getStatus")


def _stream_and_read():
    """Loads the plots, streams, and returns (first status, second status, seconds between)."""
    feeder = Feeder(PLOTS)
    try:
        with SerialStudioClient() as api:
            try:
                api.command("io.disconnect")
            except APIError:
                pass

        time.sleep(1.0)
        with SerialStudioClient() as api:
            try:
                api.load_project_from_json(_project())
            except APIError as error:
                if error.code == "CONSENT_REQUIRED":
                    pytest.skip(
                        "project.loadJson needs consent: approve the prompt in the "
                        "app, or run it with SERIAL_STUDIO_API_AUTO_CONSENT=1"
                    )
                raise

            time.sleep(0.5)
            api.configure_network(host="127.0.0.1", port=feeder.port, socket_type="tcp")
            api.set_operation_mode("project")
            api.connect_device()

        time.sleep(WARMUP_S)
        started = time.perf_counter()
        first = _status()
        time.sleep(WINDOW_S)
        second = _status()
        return first, second, time.perf_counter() - started
    finally:
        try:
            with SerialStudioClient() as api:
                api.command("io.disconnect")
        except (APIError, OSError):
            pass

        feeder.close()


def _check_shape(pacing):
    assert isinstance(pacing.get("measured"), bool)
    assert isinstance(pacing.get("periodMs"), int)
    for window in ("total", "recent"):
        for figure in FIGURES:
            assert pacing[window][figure] >= 0, f"{window}.{figure} is missing"


def test_pacing_figures_follow_the_display_tick():
    first, second, elapsed = _stream_and_read()
    pacing = second["framePacing"]
    _check_shape(pacing)
    if not pacing["measured"]:
        pytest.skip("the app has no dashboard window (headless); nothing is measured")

    fps = second["fps"]
    total, recent = pacing["total"], pacing["recent"]
    assert pacing["periodMs"] == max(1, 1000 // fps)

    ticks = total["ticks"] - first["framePacing"]["total"]["ticks"]
    assert (
        0.5 * fps * elapsed <= ticks <= 1.2 * fps * elapsed + fps
    ), f"{ticks} ticks in {elapsed:.1f} s at {fps} Hz"

    assert total["frames"] > 0, "no presented frame was measured while plots updated"
    assert total["lateTicks"] <= total["ticks"]
    assert total["lateFrames"] <= total["frames"]
    assert recent["ticks"] <= total["ticks"]
    assert recent["ticks"] <= 11 * fps * 1.2

    print(
        f"\nframe pacing at {fps} Hz, {PLOTS} plots, {RATE_HZ} Hz source: "
        f"late ticks {total['lateTicks']}/{total['ticks']} "
        f"(worst {total['worstTickMs']:.1f} ms), "
        f"late frames {total['lateFrames']}/{total['frames']} "
        f"(worst {total['worstFrameMs']:.1f} ms)"
    )


def test_headless_app_reports_nothing_measured():
    _, second, _ = _stream_and_read()
    pacing = second["framePacing"]
    _check_shape(pacing)
    if pacing["measured"]:
        pytest.skip("the app has a dashboard window; this case is for a headless run")

    for window in ("total", "recent"):
        for figure in FIGURES:
            assert pacing[window][figure] == 0, f"{window}.{figure} counted headless"
