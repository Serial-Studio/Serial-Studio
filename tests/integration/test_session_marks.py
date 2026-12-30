"""
Marks in a Historian session (spec 0146).

A mark is a named moment in a session: placed while it records (the Mark command, or
`sessions.addMark`), listed, renamed, annotated and deleted afterwards, and generated from the
recorded data where a dataset enters a value. The cases here drive all of that through the API
and read the file back with sqlite3.

Requires the app up with Preferences -> API & Plugins -> Enable API Server, the interface in
English (default mark names are translated), and a commercial build (the historian is Pro).

Copyright (C) 2020-2026 Alex Spataru
SPDX-License-Identifier: GPL-3.0-or-later OR LicenseRef-SerialStudio-Commercial
"""

import sqlite3
import time
from pathlib import Path

import pytest

from utils.api_client import APIError

FRAME_INTERVAL = 0.05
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
                    {"title": "Step", "value": "%1", "index": 1, "graph": True}
                ],
            }
        ],
        "actions": [],
    }


def _start_recording(api_client, device_simulator, project: dict) -> int:
    """Connects, turns the historian on, feeds one frame and returns the live session id."""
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
    deadline = time.monotonic() + 8.0
    while time.monotonic() < deadline:
        device_simulator.send_frame(b"0\n")
        time.sleep(0.2)
        status = api_client.command("sessions.getStatus")
        session_id = status.get("currentSessionId", -1)
        if status.get("isOpen", False) and session_id is not None and session_id >= 0:
            return session_id

    pytest.skip("no live session was opened; nothing to mark")


def _stop_recording(api_client) -> None:
    api_client.command("sessions.setExportEnabled", {"enabled": False})
    time.sleep(0.5)
    api_client.disconnect_device()
    time.sleep(0.5)


def _lists_session(api_client, path: str, session_id: int) -> bool:
    try:
        listing = api_client.command("sessions.list")
    except APIError:
        return False

    opened = listing.get("filePath")
    ids = [s.get("session_id") for s in listing.get("sessions", [])]
    return (
        bool(opened)
        and Path(opened).resolve() == Path(path).resolve()
        and session_id in ids
    )


def _open_database(api_client, title: str, session_id: int) -> str:
    """Opens the project's archive in the explorer and waits until it lists @p session_id.

    A file the explorer already lists the session from is left open: opening it again closes it
    first, and a command sent in that gap is refused with "No database open".
    """
    path = api_client.command("sessions.getDbPath", {"projectTitle": title}).get("path")
    assert path, "the archive path is not available"

    if _lists_session(api_client, path, session_id):
        return path

    api_client.command("sessions.openDatabase", {"filePath": path})
    deadline = time.monotonic() + 10.0
    while time.monotonic() < deadline:
        if _lists_session(api_client, path, session_id):
            return path

        time.sleep(0.2)

    pytest.fail("the explorer did not list the recorded session")


def _marks(api_client, session_id: int) -> list:
    return api_client.command("sessions.listMarks", {"sessionId": session_id})["marks"]


def _wait_for_marks(api_client, session_id: int, accept, what: str) -> list:
    """Polls the mark list until @p accept takes it; mutations finish on the worker thread."""
    deadline = time.monotonic() + 8.0
    marks = []
    while time.monotonic() < deadline:
        marks = _marks(api_client, session_id)
        if accept(marks):
            return marks

        time.sleep(0.2)

    pytest.fail(f"{what}; the list is {marks}")


def _on_disk(path: str, query: str, args: tuple) -> list:
    uri = f"{Path(path).resolve().as_uri()}?mode=ro"
    with sqlite3.connect(uri, uri=True) as db:
        return db.execute(query, args).fetchall()


@pytest.mark.integration
@pytest.mark.project
@pytest.mark.network
@pytest.mark.pro
class TestSessionMarks:
    def test_mark_needs_a_recording_session(self, api_client, clean_state):
        try:
            api_client.disconnect_device()
        except APIError:
            pass

        try:
            status = api_client.command("sessions.getStatus")
        except APIError as error:
            if any(
                w in error.message.lower() for w in ("commercial", "license", "pro")
            ):
                pytest.skip("the historian needs a commercial build")
            raise

        if status.get("isOpen", False):
            pytest.skip("a session is still open from an earlier case")

        with pytest.raises(APIError) as refused:
            api_client.command("sessions.addMark", {"label": "nowhere"})

        assert "no session is being recorded" in refused.value.message.lower()

    def test_marks_are_placed_listed_edited_and_deleted(
        self, api_client, clean_state, device_simulator
    ):
        title = "SS0146 Marks"
        session_id = _start_recording(api_client, device_simulator, _project(title))

        first = api_client.command("sessions.addMark")
        assert first["placed"] is True
        assert first["label"] == "Mark 1"
        assert first["sessionId"] == session_id
        time.sleep(1.0)
        second = api_client.command("sessions.addMark")
        assert second["label"] == "Mark 2"
        third = api_client.command(
            "sessions.addMark", {"label": "Valve", "note": "opened"}
        )
        assert third["label"] == "Valve"

        with pytest.raises(APIError) as blank:
            api_client.command("sessions.addMark", {"label": "x" * 129})
        assert blank.value.code == "INVALID_PARAM"

        for _ in range(int(DRAIN_SECONDS / FRAME_INTERVAL)):
            device_simulator.send_frame(b"0\n")
            time.sleep(FRAME_INTERVAL)

        path = _open_database(api_client, title, session_id)
        live = _wait_for_marks(
            api_client,
            session_id,
            lambda m: len(m) == 3,
            "the recording's marks are not listed",
        )
        assert [m["label"] for m in live] == ["Mark 1", "Mark 2", "Valve"]
        assert all(m["origin"] == "api" for m in live)
        assert live[2]["note"] == "opened"
        gap = live[1]["seconds"] - live[0]["seconds"]
        assert 0.8 <= gap <= 1.8, f"marks placed one second apart are {gap:.3f} s apart"
        assert (
            live[0]["timestampNs"] <= live[1]["timestampNs"] <= live[2]["timestampNs"]
        )

        with pytest.raises(APIError) as live_update:
            api_client.command(
                "sessions.updateMark", {"markId": live[0]["markId"], "label": "renamed"}
            )
        assert live_update.value.code == "SESSION_LIVE"

        with pytest.raises(APIError) as live_delete:
            api_client.command("sessions.deleteMark", {"markId": live[1]["markId"]})
        assert live_delete.value.code == "SESSION_LIVE"

        _stop_recording(api_client)
        _open_database(api_client, title, session_id)
        stored = _wait_for_marks(
            api_client,
            session_id,
            lambda m: len(m) == 3,
            "the closed session lost its marks",
        )

        api_client.command(
            "sessions.updateMark",
            {"markId": stored[0]["markId"], "label": "Ignition", "note": "T-0"},
        )
        api_client.command("sessions.deleteMark", {"markId": stored[1]["markId"]})
        edited = _wait_for_marks(
            api_client,
            session_id,
            lambda m: len(m) == 2 and m[0]["label"] == "Ignition",
            "the update and the deletion are not reflected",
        )
        assert edited[0]["note"] == "T-0"
        assert edited[0]["timestampNs"] == stored[0]["timestampNs"]
        assert edited[1]["label"] == "Valve"

        with pytest.raises(APIError):
            api_client.command("sessions.updateMark", {"markId": stored[1]["markId"]})

        rows = _on_disk(
            path,
            "SELECT label, note, origin FROM session_marks WHERE session_id = ? "
            "ORDER BY timestamp_ns, mark_id",
            (session_id,),
        )
        assert rows == [("Ignition", "T-0", "api"), ("Valve", "opened", "api")]

        api_client.command("sessions.delete", {"sessionId": session_id})
        deadline = time.monotonic() + 5.0
        while time.monotonic() < deadline:
            listing = api_client.command("sessions.list")
            if session_id not in [s.get("session_id") for s in listing["sessions"]]:
                break

            time.sleep(0.2)

        left = _on_disk(
            path,
            "SELECT COUNT(*) FROM session_marks WHERE session_id = ?",
            (session_id,),
        )
        assert left[0][0] == 0

    def test_marks_from_data_fall_on_the_edges(
        self, api_client, clean_state, device_simulator
    ):
        title = "SS0146 Marks From Data"
        session_id = _start_recording(api_client, device_simulator, _project(title))

        for value in (0, 0, 0, 1, 1, 1, 0, 0, 0, 1, 1, 1):
            device_simulator.send_frame(f"{value}\n".encode())
            time.sleep(0.15)

        time.sleep(DRAIN_SECONDS)
        _stop_recording(api_client)
        path = _open_database(api_client, title, session_id)

        columns = _on_disk(
            path,
            "SELECT unique_id FROM columns WHERE session_id = ? AND title = 'Step'",
            (session_id,),
        )
        assert len(columns) == 1, "the session does not hold the Step dataset"
        unique_id = int(columns[0][0])

        started = api_client.command(
            "sessions.markValueChanges",
            {"sessionId": session_id, "uniqueId": unique_id, "value": "1"},
        )
        assert started["scanning"] is True
        rising = _wait_for_marks(
            api_client,
            session_id,
            lambda m: len(m) == 2,
            "'enters 1' did not yield two marks",
        )
        assert all(m["origin"] == "data" for m in rising)
        assert all(m["label"].startswith("Step = 1") for m in rising)
        assert rising[0]["timestampNs"] < rising[1]["timestampNs"]

        api_client.command(
            "sessions.markValueChanges",
            {"sessionId": session_id, "uniqueId": unique_id},
        )
        every = _wait_for_marks(
            api_client,
            session_id,
            lambda m: len(m) == 5,
            "'any change' did not add three marks",
        )
        times = sorted(m["timestampNs"] for m in every)
        assert len(set(times)) == 3, "the three changes are not three distinct moments"
        assert set(m["timestampNs"] for m in rising) <= set(times)

        with pytest.raises(APIError):
            api_client.command(
                "sessions.markValueChanges",
                {"sessionId": session_id + 100000, "uniqueId": 1},
            )

        api_client.command("sessions.delete", {"sessionId": session_id})
