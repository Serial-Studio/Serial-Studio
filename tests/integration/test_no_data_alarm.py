"""
No-data alarm integration tests (spec 0142)

A source with a No-Data Alarm limit raises one Caution point when it delivers
nothing for longer than that limit while the link is open, and the next frame
clears it. The limit is set by patching the exported project, which works in
every build; project.source.update takes it too but is a Pro command.

Copyright (C) 2020-2026 Alex Spataru
SPDX-License-Identifier: GPL-3.0-or-later OR LicenseRef-SerialStudio-Commercial
"""

import time

import pytest

from utils import ChecksumType, DataGenerator
from utils.api_client import APIError

GROUP_DATA_GRID = 0
LIMIT_S = 2.0
SETTLE_S = LIMIT_S + 2.5


# ---------------------------------------------------------------------------
# Helpers
# ---------------------------------------------------------------------------


def _state(api_client) -> dict:
    return api_client.command("alarms.state")


def _source_points(api_client) -> list:
    return [
        p for p in _state(api_client).get("points", []) if p.get("kind") == "source"
    ]


def _finding_codes(api_client) -> list:
    problems = api_client.command("problems.run")
    return [f.get("code") for f in problems.get("findings", [])]


def _fresh(api_client) -> None:
    api_client.command("alarms.clear")
    api_client.command("alarms.setProjectSounds", {"sounds": {"sequence": "A-4"}})
    api_client.command("notifications.clearAll")
    time.sleep(0.15)


def _load_project(api_client, limit=None) -> dict:
    api_client.create_new_project(title="No data")
    time.sleep(0.3)
    api_client.command(
        "project.group.add", {"title": "Engine", "widgetType": GROUP_DATA_GRID}
    )
    time.sleep(0.2)
    api_client.command("project.dataset.add", {"groupId": 0, "options": 0})
    time.sleep(0.1)
    api_client.update_dataset(0, 0, title="EGT")
    api_client.command(
        "project.frameParser.setCode",
        {"code": "function parse(frame) { return frame.split(','); }"},
    )
    api_client.configure_frame_parser(
        start_sequence="/*",
        end_sequence="*/",
        checksum_algorithm="None",
        operation_mode=0,
        frame_detection=1,
    )
    time.sleep(0.2)

    exported = api_client.command("project.exportJson")["config"]
    if limit is not None:
        assert exported.get("sources"), "the exported project carries no source"
        exported["sources"][0]["noDataTimeout"] = limit
        api_client.load_project_from_json(exported)
        time.sleep(0.3)

    api_client.set_operation_mode("project")
    assert api_client.command("project.activate")["loaded"]
    return api_client.command("project.exportJson")["config"]


def _connect(api_client, device_simulator) -> None:
    api_client.configure_network(host="127.0.0.1", port=9000, socket_type="tcp")
    api_client.connect_device()
    assert device_simulator.wait_for_connection(timeout=5.0)


def _send(device_simulator, values, interval=0.1) -> None:
    frames = [
        DataGenerator.wrap_frame(
            str(v), mode="project", checksum_type=ChecksumType.NONE
        )
        for v in values
    ]
    device_simulator.send_frames(frames, interval_seconds=interval)


def _wait_for(predicate, timeout: float) -> bool:
    deadline = time.time() + timeout
    while time.time() < deadline:
        if predicate():
            return True

        time.sleep(0.2)

    return predicate()


# ---------------------------------------------------------------------------
# AC3 — a source that goes quiet raises one Caution point; a frame clears it
# ---------------------------------------------------------------------------


@pytest.mark.integration
@pytest.mark.project
@pytest.mark.network
def test_quiet_source_raises_one_caution_point(
    api_client, device_simulator, clean_state
):
    _fresh(api_client)
    _load_project(api_client, limit=LIMIT_S)
    _connect(api_client, device_simulator)
    _send(device_simulator, [100] * 5)
    time.sleep(0.5)
    assert _source_points(api_client) == []

    assert _wait_for(lambda: len(_source_points(api_client)) == 1, SETTLE_S + 2.0)
    point = _source_points(api_client)[0]
    assert point["priority"] == 1
    assert point["state"] == "alert"
    assert point["label"]
    assert point["id"] == 0

    time.sleep(2.0)
    assert len(_source_points(api_client)) == 1

    _send(device_simulator, [100] * 3)
    assert _wait_for(lambda: _source_points(api_client) == [], 3.0)


@pytest.mark.integration
@pytest.mark.project
@pytest.mark.network
def test_link_that_never_delivers_alarms_from_link_open(
    api_client, device_simulator, clean_state
):
    _fresh(api_client)
    _load_project(api_client, limit=LIMIT_S)
    _connect(api_client, device_simulator)

    time.sleep(1.0)
    assert _source_points(api_client) == []
    assert _wait_for(lambda: len(_source_points(api_client)) == 1, SETTLE_S + 2.0)


# ---------------------------------------------------------------------------
# AC4 — no limit, no alarm
# ---------------------------------------------------------------------------


@pytest.mark.integration
@pytest.mark.project
@pytest.mark.network
def test_source_without_a_limit_never_alarms(api_client, device_simulator, clean_state):
    _fresh(api_client)
    _load_project(api_client)
    _connect(api_client, device_simulator)
    _send(device_simulator, [100] * 3)

    time.sleep(SETTLE_S + 1.0)
    assert _source_points(api_client) == []


# ---------------------------------------------------------------------------
# AC5 — closing or pausing the link ends the alarm and never starts one
# ---------------------------------------------------------------------------


@pytest.mark.integration
@pytest.mark.project
@pytest.mark.network
def test_disconnect_clears_the_point_and_raises_none(
    api_client, device_simulator, clean_state
):
    _fresh(api_client)
    _load_project(api_client, limit=LIMIT_S)
    _connect(api_client, device_simulator)
    assert _wait_for(lambda: len(_source_points(api_client)) == 1, SETTLE_S + 2.0)

    api_client.disconnect_device()
    assert _wait_for(lambda: _source_points(api_client) == [], 3.0)

    time.sleep(SETTLE_S)
    assert _source_points(api_client) == []


@pytest.mark.integration
@pytest.mark.project
@pytest.mark.network
def test_paused_link_is_not_silent(api_client, device_simulator, clean_state):
    _fresh(api_client)
    _load_project(api_client, limit=LIMIT_S)
    _connect(api_client, device_simulator)
    _send(device_simulator, [100] * 3)
    time.sleep(0.5)

    api_client.command("io.setPaused", {"paused": True})
    time.sleep(SETTLE_S + 1.0)
    assert _source_points(api_client) == []

    api_client.command("io.setPaused", {"paused": False})
    time.sleep(1.0)
    assert _source_points(api_client) == []
    assert _wait_for(lambda: len(_source_points(api_client)) == 1, SETTLE_S + 2.0)


# ---------------------------------------------------------------------------
# AC7 — the limit survives a save and a reload, and stays out of a file when off
# ---------------------------------------------------------------------------


@pytest.mark.integration
@pytest.mark.project
def test_limit_round_trips_and_is_omitted_when_off(api_client, clean_state):
    _fresh(api_client)
    reloaded = _load_project(api_client, limit=LIMIT_S)
    assert reloaded["sources"][0]["noDataTimeout"] == LIMIT_S

    listed = api_client.command("project.source.list")["sources"]
    assert listed[0]["noDataTimeout"] == LIMIT_S

    plain = _load_project(api_client)
    assert "noDataTimeout" not in plain["sources"][0]
    assert api_client.command("project.source.list")["sources"][0]["noDataTimeout"] == 0


@pytest.mark.integration
@pytest.mark.project
@pytest.mark.parametrize("bad", [-1, 86401, "soon"])
def test_out_of_range_limit_in_a_file_turns_the_alarm_off(api_client, clean_state, bad):
    _fresh(api_client)
    reloaded = _load_project(api_client, limit=bad)
    assert "noDataTimeout" not in reloaded["sources"][0]


# ---------------------------------------------------------------------------
# AC8 — a source limit alone makes the project one that defines alarms
# ---------------------------------------------------------------------------


@pytest.mark.integration
@pytest.mark.project
def test_limit_alone_counts_as_defining_alarms(api_client, clean_state):
    _fresh(api_client)
    _load_project(api_client)
    time.sleep(0.5)
    assert "alarms.disabled" not in _finding_codes(api_client)

    _load_project(api_client, limit=LIMIT_S)
    time.sleep(0.5)
    codes = _finding_codes(api_client)
    if _state(api_client)["enabled"]:
        assert "alarms.disabled" not in codes
    else:
        assert "alarms.disabled" in codes


# ---------------------------------------------------------------------------
# R10 — the API sets the limit and refuses one out of range (Pro command)
# ---------------------------------------------------------------------------


@pytest.mark.integration
@pytest.mark.project
@pytest.mark.pro
def test_source_update_sets_and_refuses_the_limit(api_client, clean_state):
    _fresh(api_client)
    _load_project(api_client)

    api_client.command("project.source.update", {"sourceId": 0, "noDataTimeout": 5})
    time.sleep(0.2)
    assert api_client.command("project.source.list")["sources"][0]["noDataTimeout"] == 5

    for bad in (-1, 86401):
        with pytest.raises(APIError):
            api_client.command(
                "project.source.update", {"sourceId": 0, "noDataTimeout": bad}
            )

    assert api_client.command("project.source.list")["sources"][0]["noDataTimeout"] == 5

    api_client.command("project.source.update", {"sourceId": 0, "noDataTimeout": 0})
    time.sleep(0.2)
    exported = api_client.command("project.exportJson")["config"]
    assert "noDataTimeout" not in exported["sources"][0]
