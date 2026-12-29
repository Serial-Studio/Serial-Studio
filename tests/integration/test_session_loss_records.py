"""
Loss records in a session file (spec 0144).

A session records what it lost while it was being captured: the site, the source where one is
known, the amount and the second it was noticed. The case here forces the one site that needs no
timing: the variable-snapshot queue holds about two thousand rows, and the first capture of a
table with four thousand registers offers all of them at once, so the rows that do not fit are
discarded, counted, and written as a `snapshot-queue` record.

Requires the app up with Preferences -> API & Plugins -> Enable API Server, and a commercial
build (the historian is Pro).

Copyright (C) 2020-2026 Alex Spataru
SPDX-License-Identifier: GPL-3.0-or-later OR LicenseRef-SerialStudio-Commercial
"""

import sqlite3
import time
from pathlib import Path

import pytest

from utils.api_client import APIError

REGISTER_COUNT = 4000
FRAME_COUNT = 30
FRAME_INTERVAL = 0.05
SAMPLE_SECONDS = 3.5

_PARSER = """
function parse(frame) {
  return frame.split(',');
}
"""


def _project(title: str, registers: int) -> dict:
    project = {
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
                "datasets": [{"title": "A0", "value": "%1", "index": 1, "graph": True}],
            }
        ],
        "actions": [],
    }
    if registers > 0:
        project["tables"] = [
            {
                "name": "Wide",
                "registers": [
                    {"name": f"r{i}", "type": "computed", "value": i}
                    for i in range(registers)
                ],
            }
        ]

    return project


def _record_session(api_client, device_simulator, project: dict) -> int:
    """Records a short session of @p project and returns its id, closing the file after."""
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
    for index in range(FRAME_COUNT):
        device_simulator.send_frame(f"{index + 1}\n".encode())
        time.sleep(FRAME_INTERVAL)

    time.sleep(SAMPLE_SECONDS)

    status = api_client.command("sessions.getStatus")
    assert "queueOverruns" in status
    assert status["queueOverruns"] >= 0
    if not status.get("isOpen", False):
        pytest.skip("no live session was opened; nothing to read back")

    session_id = status.get("currentSessionId", -1)
    assert session_id is not None and session_id >= 0

    api_client.command("sessions.setExportEnabled", {"enabled": False})
    time.sleep(0.5)
    api_client.disconnect_device()
    return session_id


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


def _loss_rows_on_disk(path: str, session_id: int) -> int:
    uri = f"{Path(path).resolve().as_uri()}?mode=ro"
    with sqlite3.connect(uri, uri=True) as db:
        row = db.execute(
            "SELECT COUNT(*) FROM session_losses WHERE session_id = ?", (session_id,)
        ).fetchone()

    return int(row[0])


@pytest.mark.integration
@pytest.mark.project
@pytest.mark.network
@pytest.mark.pro
class TestSessionLossRecords:
    def test_discarded_snapshots_are_recorded_and_deleted_with_the_session(
        self, api_client, clean_state, device_simulator
    ):
        title = "SS0144 Loss Records"
        session_id = _record_session(
            api_client, device_simulator, _project(title, REGISTER_COUNT)
        )
        path = _open_database(api_client, title, session_id)

        session = api_client.command("sessions.get", {"sessionId": session_id})
        losses = session["losses"]
        snapshot = [entry for entry in losses if entry["site"] == "snapshot-queue"]
        assert len(snapshot) == 1, f"no snapshot-queue loss in {losses}"
        assert snapshot[0]["unit"] == "rows"
        assert snapshot[0]["sourceId"] == -1
        assert snapshot[0]["amount"] >= 1
        assert snapshot[0]["records"] >= 1
        assert session["lossRecords"] == sum(entry["records"] for entry in losses)
        assert session["metadata"]["losses"] == losses

        assert _loss_rows_on_disk(path, session_id) == session["lossRecords"]

        api_client.command("sessions.delete", {"sessionId": session_id})
        deadline = time.monotonic() + 5.0
        while time.monotonic() < deadline:
            listing = api_client.command("sessions.list")
            if session_id not in [s.get("session_id") for s in listing["sessions"]]:
                break

            time.sleep(0.2)

        assert _loss_rows_on_disk(path, session_id) == 0

    def test_clean_session_carries_no_loss_information(
        self, api_client, clean_state, device_simulator
    ):
        title = "SS0144 Clean Session"
        session_id = _record_session(api_client, device_simulator, _project(title, 0))
        _open_database(api_client, title, session_id)

        session = api_client.command("sessions.get", {"sessionId": session_id})
        assert session["losses"] == []
        assert session["lossRecords"] == 0
