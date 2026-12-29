"""
Session overview through the API (spec 0147).

`sessions.getOverview` reduces one dataset of a stored session to columns of minimum, maximum,
mean and sample count, which is what the session explorer draws. The case here records a ramp,
reads it back in columns and checks them against the file with sqlite3: a ramp must come back
monotonic, and no sample may be lost or counted twice.

Requires the app up with Preferences -> API & Plugins -> Enable API Server and a commercial
build (the historian is Pro).

Copyright (C) 2020-2026 Alex Spataru
SPDX-License-Identifier: GPL-3.0-or-later OR LicenseRef-SerialStudio-Commercial
"""

import sqlite3
import struct
import time
from pathlib import Path

import pytest

from utils.api_client import APIError

FRAME_INTERVAL = 0.01
RAMP_FRAMES = 600
DRAIN_SECONDS = 2.5

_PARSER = """
function parse(frame) {
  return frame.split(',');
}
"""


def _project(title: str) -> dict:
    return {
        "title": title,
        "frameEnd": "\n",
        "frameDetection": 0,
        "decoder": 0,
        "sources": [
            {
                "sourceId": 0,
                "title": "Device A",
                "busType": 1,
                "frameStart": "",
                "frameEnd": "\n",
                "frameDetection": 1,
                "checksumAlgorithm": "",
                "decoderMethod": 0,
                "frameParserCode": _PARSER,
                "frameParserLanguage": 0,
                "connectionSettings": {},
            }
        ],
        "groups": [
            {
                "title": "A",
                "widget": "",
                "sourceId": 0,
                "datasets": [
                    {"title": "Ramp", "value": "%1", "index": 1, "graph": True}
                ],
            }
        ],
        "actions": [],
    }


def _record_ramp(api_client, device_simulator, project: dict) -> int:
    """Records RAMP_FRAMES rising values and returns the id of the session they went to."""
    api_client.load_project_from_json(project)
    time.sleep(0.4)

    try:
        api_client.disconnect_device()
        time.sleep(0.4)
    except APIError:
        pass

    api_client.configure_network(host="127.0.0.1", port=9000, socket_type="tcp")
    api_client.set_operation_mode("project")
    time.sleep(0.2)
    api_client.connect_device()
    assert device_simulator.wait_for_connection(timeout=5.0)

    try:
        api_client.command("sessions.setExportEnabled", {"enabled": True})
    except APIError as error:
        if any(w in error.message.lower() for w in ("commercial", "license", "pro")):
            pytest.skip("the historian needs a commercial build")
        raise

    time.sleep(0.3)
    session_id = -1
    for value in range(RAMP_FRAMES):
        device_simulator.send_frame(f"{value}\n".encode())
        time.sleep(FRAME_INTERVAL)
        if session_id < 0 and value % 20 == 19:
            status = api_client.command("sessions.getStatus")
            if status.get("isOpen", False):
                session_id = status.get("currentSessionId", -1)

    if session_id is None or session_id < 0:
        pytest.skip("no live session was opened; nothing to reduce")

    return session_id


def _stop_recording(api_client) -> None:
    time.sleep(DRAIN_SECONDS)
    api_client.command("sessions.setExportEnabled", {"enabled": False})
    time.sleep(0.5)
    api_client.disconnect_device()
    time.sleep(0.5)


def _open_database(api_client, title: str, session_id: int) -> str:
    """Opens the project's archive in the explorer and waits until it lists @p session_id."""
    path = api_client.command("sessions.getDbPath", {"projectTitle": title}).get("path")
    assert path, "the archive path is not available"

    api_client.command("sessions.openDatabase", {"filePath": path})
    wanted = Path(path).resolve()
    deadline = time.monotonic() + 10.0
    while time.monotonic() < deadline:
        try:
            listing = api_client.command("sessions.list")
        except APIError:
            listing = {}

        opened = listing.get("filePath")
        ids = [s.get("session_id") for s in listing.get("sessions", [])]
        if opened and Path(opened).resolve() == wanted and session_id in ids:
            return path

        time.sleep(0.2)

    pytest.fail("the explorer did not list the recorded session")


def _stored(path: str, session_id: int) -> tuple:
    """The dataset's unique id and its stored sample count, minimum and maximum."""
    with sqlite3.connect(f"file:{Path(path).as_posix()}?mode=ro", uri=True) as db:
        unique_id = db.execute(
            "SELECT unique_id FROM columns WHERE session_id = ? AND title = 'Ramp'",
            (session_id,),
        ).fetchone()
        assert unique_id is not None, "the Ramp dataset is not in the session's columns"
        row = db.execute(
            "SELECT SUM(finite_count), MIN(min_value), MAX(max_value) FROM blocks "
            "WHERE session_id = ? AND unique_id = ? AND is_numeric = 1",
            (session_id, unique_id[0]),
        ).fetchone()

    return unique_id[0], row[0], row[1], row[2]


@pytest.mark.integration
def test_overview_of_a_ramp_is_monotonic_and_loses_no_sample(
    api_client, device_simulator, clean_state
):
    """AC6: the columns of a recorded ramp rise, and their counts add up to the samples stored."""
    title = f"Overview Ramp {int(time.time())}"
    session_id = _record_ramp(api_client, device_simulator, _project(title))
    path = _open_database(api_client, title, session_id)

    with pytest.raises(APIError) as live:
        api_client.command(
            "sessions.getOverview",
            {"sessionId": session_id, "uniqueId": 0, "columns": 8},
        )

    assert live.value.code == "SESSION_LIVE"

    _stop_recording(api_client)
    unique_id, stored_count, stored_min, stored_max = _stored(path, session_id)
    assert (
        stored_count and stored_count > RAMP_FRAMES // 2
    ), "too few samples were recorded"

    for columns in (4, 32, 2000):
        reply = api_client.command(
            "sessions.getOverview",
            {"sessionId": session_id, "uniqueId": unique_id, "columns": columns},
        )
        drawn = [c for c in reply["columns"] if c["count"] > 0]
        assert len(reply["columns"]) == columns
        assert reply["samples"] == stored_count
        assert sum(c["count"] for c in reply["columns"]) == stored_count
        assert min(c["min"] for c in drawn) == stored_min
        assert max(c["max"] for c in drawn) == stored_max
        assert all(
            a["min"] <= b["min"] for a, b in zip(drawn, drawn[1:])
        ), "minima fall"
        assert all(
            a["max"] <= b["max"] for a, b in zip(drawn, drawn[1:])
        ), "maxima fall"
        assert all(c["min"] <= c["mean"] <= c["max"] for c in drawn)

    half = (reply["fromNs"] + reply["toNs"]) // 2
    first = api_client.command(
        "sessions.getOverview",
        {"sessionId": session_id, "uniqueId": unique_id, "columns": 16, "toNs": half},
    )
    second = api_client.command(
        "sessions.getOverview",
        {"sessionId": session_id, "uniqueId": unique_id, "columns": 16, "fromNs": half},
    )
    halves = sum(c["count"] for c in first["columns"]) + sum(
        c["count"] for c in second["columns"]
    )
    boundary = _samples_at(path, session_id, unique_id, half)
    assert (
        halves - boundary == stored_count
    ), "a range that splits a block miscounts its samples"


def _samples_at(path: str, session_id: int, unique_id: int, when_ns: int) -> int:
    """How many samples are stamped exactly @p when_ns: both halves of a split include them."""
    count = 0
    with sqlite3.connect(f"file:{Path(path).as_posix()}?mode=ro", uri=True) as db:
        rows = db.execute(
            "SELECT t0_ns, dt_ns, frames, times FROM blocks WHERE session_id = ? AND "
            "unique_id = ? AND t0_ns <= ? AND t_end_ns >= ?",
            (session_id, unique_id, when_ns, when_ns),
        ).fetchall()

    for t0_ns, dt_ns, frames, times in rows:
        if dt_ns:
            stamps = [t0_ns + i * dt_ns for i in range(frames)]
        else:
            stamps = [t0_ns + o for o in struct.unpack(f"<{frames}q", times)]

        count += stamps.count(when_ns)

    return count


@pytest.mark.integration
def test_overview_refuses_what_it_cannot_reduce(api_client, clean_state):
    """Bad requests are refused by name, never answered with empty columns."""
    with pytest.raises(APIError):
        api_client.command("sessions.getOverview", {"sessionId": 1})

    with pytest.raises(APIError):
        api_client.command("sessions.getOverview", {"uniqueId": 1})

    with pytest.raises(APIError):
        api_client.command(
            "sessions.getOverview", {"sessionId": 987654, "uniqueId": 1, "columns": 8}
        )
