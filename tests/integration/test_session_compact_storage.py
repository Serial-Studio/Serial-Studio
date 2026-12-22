"""
Compact session storage (spec 0138) -- Pro feature.

A project can ask the Historian to store a value that repeats once per row instead of once per
sample, and to store dense samples as 32-bit numbers. These tests pin the recorder end to end
on a table-fed project:

 * The two options round-trip through the project file and are written only when on, so a
   project that never enabled them saves byte for byte as before.
 * A session recorded with the options off holds only plain rows and the original capture
   format, which is the promise that nothing changes for a project that does not opt in.
 * A session recorded with the option on holds fewer rows than samples, folds the datasets that
   repeat, and still decodes to every sample that was sent, in order, with times that never go
   backwards.
 * That session verifies as reproduced and loads for replay, so the app's own readers agree
   with the decoder written here.
 * `--session-storage` is listed by `--help` and a value it does not know ends the process.

The row layouts themselves are pinned without a database by `tst_block_compactor` and
`tst_stream_block_codec`. Requires the app up with the API Server enabled; the two command-line
cases need `SS_BINARY` and skip without it.

Copyright (C) 2020-2026 Alex Spataru
SPDX-License-Identifier: LicenseRef-SerialStudio-Commercial
"""

import os
import sqlite3
import struct
import subprocess
import time
from contextlib import closing
from pathlib import Path

import pytest

from utils import APIError, session_diagnostics

pytestmark = [pytest.mark.integration]

BINARY = os.environ.get("SS_BINARY", "")
CLI_TIMEOUT_S = 20

ENCODING_FOLDED = 1
ENCODING_FLOAT32 = 2

PLAIN_CAPTURE_FORMAT = 2
COMPACT_CAPTURE_FORMAT = 3

FRAME_COUNT = 80
FRAME_INTERVAL_S = 0.025
SETTLE_SECONDS = 2.5

# A merged row holds every block of one recorder drain, so at 40 frames a second a slow dataset
# averages far more than this many samples per row. Falling under it means merging stopped.
MIN_SAMPLES_PER_ROW = 4

# Blob bytes per sample of a dataset that repeats: one time offset (8) plus a share of the single
# stored value and text. A plain row costs 8 + 8 + the text for every sample, so it cannot pass.
MAX_BLOB_BYTES_PER_REPEATED_SAMPLE = 16

_PARSER = """
function parse(frame) {
  tableSet("T", "hold", 5);
  return frame.split(",");
}
"""

_TRANSFORM = """
function transform(value) {
  return (tableGet("T", "hold") || 0) * 2;
}
"""

_PLAIN_PARSER = "function parse(frame) { return frame.split(','); }"


# ---------------------------------------------------------------------------
# Gating fixtures
# ---------------------------------------------------------------------------


@pytest.fixture
def pro_only(api_client):
    """Skip when session recording isn't usable on this instance."""
    if not api_client.command_exists("sessions.getStatus"):
        pytest.skip("sessions.* API not available -- GPL build")

    try:
        api_client.command("sessions.setExportEnabled", {"enabled": True})
        time.sleep(0.1)
        enabled = api_client.command("sessions.getStatus").get("exportEnabled", False)
        api_client.command("sessions.setExportEnabled", {"enabled": False})
        time.sleep(0.1)
    except APIError:
        pytest.skip("session recording refused enable (license-gated)")

    if not enabled:
        pytest.skip("session recording is license-gated on this instance")


# ---------------------------------------------------------------------------
# Helpers
# ---------------------------------------------------------------------------


def _project(title: str, *, fold: bool, float32: bool, table_fed: bool) -> dict:
    """A two-channel project; `table_fed` adds a dataset whose value comes from a table."""
    datasets = [
        {"title": "Counter", "value": "%1", "index": 1},
        {"title": "Fixed", "value": "%2", "index": 2},
    ]
    if table_fed:
        datasets.append(
            {
                "title": "Held",
                "value": "%3",
                "index": 3,
                "virtual": True,
                "transformCode": _TRANSFORM,
                "transformLanguage": 0,
            }
        )

    project = {
        "title": title,
        "frameEnd": "\n",
        "frameDetection": 0,
        "decoder": 0,
        "sources": [
            {
                "sourceId": 0,
                "title": "Device A",
                "busType": 0,
                "frameStart": "$",
                "frameEnd": "\n",
                "frameDetection": 0,
                "checksumAlgorithm": "",
                "decoderMethod": 0,
                "frameParserCode": _PARSER if table_fed else _PLAIN_PARSER,
                "frameParserLanguage": 0,
                "connectionSettings": {},
            }
        ],
        "tables": [],
        "groups": [{"title": "G", "widget": "", "datasets": datasets}],
        "actions": [],
    }
    if table_fed:
        project["tables"] = [
            {
                "name": "T",
                "registers": [{"name": "hold", "type": "computed", "value": 0}],
            }
        ]

    if fold:
        project["sessionFoldRepeats"] = True

    if float32:
        project["sessionFloat32Samples"] = True

    return project


def _db_path_for(api_client, title: str) -> Path:
    result = api_client.command("sessions.getDbPath", {"projectTitle": title})
    return Path(result["path"])


def _safe_unlink(path: Path) -> None:
    for suffix in ("", "-wal", "-shm"):
        target = path.with_name(path.name + suffix)
        for attempt in range(10):
            try:
                target.unlink()
                break
            except FileNotFoundError:
                break
            except PermissionError:
                if attempt == 9:
                    break
                time.sleep(0.3)


def _record(api_client, device_simulator, project: dict) -> Path:
    """Record FRAME_COUNT frames of `<i>,7` under `project` and return the session file."""
    api_client.load_project_from_json(project)
    time.sleep(0.4)

    db_path = _db_path_for(api_client, project["title"])
    _safe_unlink(db_path)

    api_client.set_operation_mode("project")
    api_client.command("sessions.setExportEnabled", {"enabled": True})
    time.sleep(0.1)
    api_client.command("project.activate")
    time.sleep(0.2)

    api_client.configure_network(host="127.0.0.1", port=9000, socket_type="tcp")
    api_client.connect_device()
    assert device_simulator.wait_for_connection(timeout=5.0)

    frames = [f"{i},7\n".encode() for i in range(FRAME_COUNT)]
    device_simulator.send_frames(frames, interval_seconds=FRAME_INTERVAL_S)
    time.sleep(SETTLE_SECONDS)

    api_client.disconnect_device()
    time.sleep(0.2)
    api_client.command("sessions.close")
    time.sleep(0.3)
    api_client.command("sessions.setExportEnabled", {"enabled": False})
    time.sleep(0.1)

    assert db_path.exists(), (
        f"session file was never created at {db_path}; "
        f"state={session_diagnostics(api_client)}"
    )
    return db_path


def _decode_values(blob: bytes, frames: int, encoding) -> list:
    """Decode a `values_blob` by its row layout; NULL and 0 both mean the plain layout."""
    if encoding == ENCODING_FOLDED:
        assert len(blob) == 8, f"a folded row holds one value, got {len(blob)} bytes"
        return list(struct.unpack("<d", blob)) * frames

    if encoding == ENCODING_FLOAT32:
        return list(struct.unpack(f"<{frames}f", blob))

    assert encoding in (None, 0), f"unknown row layout {encoding!r}"
    return list(struct.unpack(f"<{frames}d", blob))


def _sample_times(t0_ns: int, dt_ns: int, frames: int, times: bytes) -> list:
    if dt_ns != 0:
        return [t0_ns + i * dt_ns for i in range(frames)]

    return [t0_ns + offset for offset in struct.unpack(f"<{frames}q", times)]


def _read_session(path: Path) -> dict:
    """Return the capture format and, per dataset title, its rows decoded in insertion order."""
    with closing(sqlite3.connect(str(path))) as conn:
        session_id, capture_format = conn.execute(
            "SELECT session_id, capture_format FROM sessions "
            "ORDER BY session_id DESC LIMIT 1"
        ).fetchone()
        titles = dict(
            conn.execute(
                "SELECT unique_id, title FROM columns WHERE session_id = ?",
                (session_id,),
            )
        )
        rows = conn.execute(
            "SELECT unique_id, t0_ns, dt_ns, frames, encoding, values_blob, "
            "raw_values, texts, raw_texts, times FROM blocks "
            "WHERE session_id = ? ORDER BY block_id",
            (session_id,),
        ).fetchall()

    datasets = {}
    for uid, t0, dt, frames, encoding, values, raws, texts, raw_texts, times in rows:
        entry = datasets.setdefault(
            titles.get(uid, str(uid)),
            {"rows": 0, "values": [], "times": [], "encodings": [], "blob_bytes": 0},
        )
        entry["rows"] += 1
        entry["encodings"].append(encoding)
        entry["values"].extend(_decode_values(values, frames, encoding))
        entry["times"].extend(_sample_times(t0, dt, frames, times))
        entry["blob_bytes"] += sum(
            len(blob) for blob in (values, raws, texts, raw_texts, times) if blob
        )

    return {
        "session_id": session_id,
        "capture_format": capture_format,
        "datasets": datasets,
    }


def _without_repeats(values: list) -> list:
    """Drop consecutive repeats: a republished frame repeats the last parsed value."""
    kept = []
    for value in values:
        if not kept or kept[-1] != value:
            kept.append(value)

    return kept


def _open_archive(api_client, path: Path) -> int:
    """Open an archive for browsing and return its latest session id."""
    api_client.command("sessions.openDatabase", {"filePath": str(path)})

    deadline = time.time() + 20.0
    sessions = []
    while time.time() < deadline:
        try:
            result = api_client.command("sessions.list")
        except APIError:
            time.sleep(0.3)
            continue

        sessions = result.get("sessions", [])
        if sessions and Path(result.get("filePath", "")) == path:
            break

        time.sleep(0.3)

    assert sessions, f"no sessions listed in {path}"
    return max(s["session_id"] for s in sessions)


def _run_verification(api_client, session_id: int, timeout: float = 90.0) -> dict:
    api_client.command("sessions.verify", {"sessionId": session_id})

    deadline = time.time() + timeout
    while time.time() < deadline:
        state = api_client.command(
            "sessions.getVerification", {"sessionId": session_id}
        )
        if not state.get("verifying", False) and state.get("verification"):
            return state["verification"]

        time.sleep(0.5)

    pytest.fail(f"verification of session {session_id} did not finish in {timeout}s")


def _dashboard_values(api_client) -> dict:
    frame = api_client.get_dashboard_data().get("frame", {})
    return {
        dataset.get("title"): dataset.get("value", "")
        for group in frame.get("groups", [])
        for dataset in group.get("datasets", [])
    }


def _run_cli(*args):
    if not BINARY or not Path(BINARY).exists():
        pytest.skip("set SS_BINARY to the built Serial Studio executable")

    env = dict(os.environ)
    env.setdefault("QT_QPA_PLATFORM", "offscreen")
    proc = subprocess.run(
        [BINARY, *args],
        capture_output=True,
        text=True,
        timeout=CLI_TIMEOUT_S,
        env=env,
    )
    return proc.returncode, proc.stdout, proc.stderr


# ---------------------------------------------------------------------------
# Project options
# ---------------------------------------------------------------------------


@pytest.mark.project
def test_options_are_saved_only_when_on(api_client, clean_state):
    """Both keys survive a load and an export; a project without them exports without them."""
    title = f"CompactKeys_{time.time_ns()}"

    api_client.load_project_from_json(
        _project(title, fold=True, float32=True, table_fed=False)
    )
    time.sleep(0.3)
    exported = api_client.command("project.exportJson")["config"]
    assert exported.get("sessionFoldRepeats") is True
    assert exported.get("sessionFloat32Samples") is True

    api_client.load_project_from_json(
        _project(title, fold=False, float32=False, table_fed=False)
    )
    time.sleep(0.3)
    exported = api_client.command("project.exportJson")["config"]
    assert "sessionFoldRepeats" not in exported
    assert "sessionFloat32Samples" not in exported


# ---------------------------------------------------------------------------
# Recording
# ---------------------------------------------------------------------------


@pytest.mark.project
@pytest.mark.slow
def test_a_session_without_the_options_keeps_the_original_layout(
    api_client, device_simulator, clean_state, pro_only
):
    """Options off: every row is plain and the session is stamped with the old format."""
    title = f"CompactOff_{time.time_ns()}"
    db_path = _record(
        api_client,
        device_simulator,
        _project(title, fold=False, float32=False, table_fed=True),
    )

    session = _read_session(db_path)
    assert session["capture_format"] == PLAIN_CAPTURE_FORMAT
    assert session["datasets"], "no rows were recorded -- test setup is wrong"
    for name, dataset in session["datasets"].items():
        assert all(
            encoding is None for encoding in dataset["encodings"]
        ), f"{name} holds a non-plain row with the options off"

    counter = session["datasets"]["Counter"]
    assert _without_repeats(counter["values"]) == [float(i) for i in range(FRAME_COUNT)]

    _safe_unlink(db_path)


@pytest.mark.project
@pytest.mark.slow
def test_a_compact_session_folds_repeats_and_keeps_every_sample(
    api_client, device_simulator, clean_state, pro_only
):
    """Fold on: fewer rows than samples, repeats stored once, every sample still there."""
    title = f"CompactOn_{time.time_ns()}"
    db_path = _record(
        api_client,
        device_simulator,
        _project(title, fold=True, float32=False, table_fed=True),
    )

    session = _read_session(db_path)
    datasets = session["datasets"]
    assert session["capture_format"] == COMPACT_CAPTURE_FORMAT
    assert {"Counter", "Fixed", "Held"} <= set(datasets), sorted(datasets)

    counter = datasets["Counter"]
    assert _without_repeats(counter["values"]) == [float(i) for i in range(FRAME_COUNT)]

    for name in ("Fixed", "Held"):
        dataset = datasets[name]
        samples = len(dataset["values"])
        expected = 7.0 if name == "Fixed" else 10.0

        assert samples == len(counter["values"]), f"{name} lost or gained samples"
        assert set(dataset["values"]) == {expected}, f"{name} decoded to other values"
        assert (
            ENCODING_FOLDED in dataset["encodings"]
        ), f"{name} repeats but no row of it was folded"
        assert (
            dataset["rows"] * MIN_SAMPLES_PER_ROW <= samples
        ), f"{name}: {dataset['rows']} rows for {samples} samples -- rows were not merged"
        assert (
            dataset["blob_bytes"] <= samples * MAX_BLOB_BYTES_PER_REPEATED_SAMPLE
        ), f"{name}: {dataset['blob_bytes']} blob bytes for {samples} samples"

    for name, dataset in datasets.items():
        times = dataset["times"]
        assert times == sorted(
            times
        ), f"{name} holds a sample earlier than the one before"

    _safe_unlink(db_path)


@pytest.mark.project
@pytest.mark.slow
@pytest.mark.timeout(180)
def test_a_compact_session_verifies_and_replays(
    api_client, device_simulator, clean_state, pro_only
):
    """The app's own readers decode a compact session: it reproduces, then loads for replay."""
    if not api_client.command_exists("sessions.verify"):
        pytest.skip("sessions.verify not available on this build")

    title = f"CompactVerify_{time.time_ns()}"
    db_path = _record(
        api_client,
        device_simulator,
        _project(title, fold=True, float32=True, table_fed=False),
    )
    assert _read_session(db_path)["capture_format"] == COMPACT_CAPTURE_FORMAT

    session_id = _open_archive(api_client, db_path)
    verification = _run_verification(api_client, session_id)
    assert verification["verdict"] == "reproduced", verification.get("detail", {})

    api_client.create_new_project(f"CompactBlank_{time.time_ns()}")
    time.sleep(0.3)
    api_client.command("sessions.replay", {"sessionId": session_id})

    values = {}
    deadline = time.time() + 15.0
    while time.time() < deadline:
        values = _dashboard_values(api_client)
        if values.get("Fixed") not in (None, ""):
            break

        time.sleep(0.3)

    assert values.get("Fixed") not in (None, ""), f"replay showed no frame: {values!r}"
    assert float(values["Fixed"]) == 7.0
    assert 0.0 <= float(values.get("Counter") or "nan") < FRAME_COUNT

    _safe_unlink(db_path)


# ---------------------------------------------------------------------------
# Command line
# ---------------------------------------------------------------------------


def test_help_names_the_storage_option():
    """The option is listed, so it exists in this build."""
    code, stdout, stderr = _run_cli("--help")

    assert code == 0
    assert "--session-storage" in stdout + stderr


@pytest.mark.parametrize("value", ["zip", "fold,", "plain,fold"])
def test_an_unknown_storage_value_ends_the_process(value):
    """A run must not start recording in a layout the launcher did not ask for."""
    code, _, stderr = _run_cli("--session-storage", value)

    assert code != 0
    lines = [line for line in stderr.splitlines() if "--session-storage" in line]
    assert (
        len(lines) == 1
    ), f"expected one error line naming --session-storage, got: {stderr!r}"
