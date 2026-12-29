"""
Alarm delay integration tests (spec 0143)

A dataset's Alarm Delay holds back a step up into a Warning or Critical band
until the value has stayed there: a spike shorter than the delay raises no
point and no notification, a value that stays raises the point after the delay
even when the device then stops sending, and a reveal under "Alarms only while
visible" starts the delay at the reveal. The property round-trips through the
project file only when it is above zero and refuses a negative value.

Copyright (C) 2020-2026 Alex Spataru
SPDX-License-Identifier: GPL-3.0-or-later OR LicenseRef-SerialStudio-Commercial
"""

import time

import pytest

from utils import ChecksumType, DataGenerator
from utils.api_client import APIError

GROUP_DATA_GRID = 0
DELAY_S = 2.0

BANDS = [
    {"min": 0, "max": 800, "severity": 1, "label": "Normal"},
    {"min": 800, "max": 1000, "severity": 3, "label": "Redline"},
]


# ---------------------------------------------------------------------------
# Helpers
# ---------------------------------------------------------------------------


def _state(api_client) -> dict:
    return api_client.command("alarms.state")


def _point(state: dict, title: str) -> dict:
    for point in state.get("points", []):
        if point.get("title") == title:
            return point

    return {}


def _fresh(api_client) -> None:
    api_client.command("alarms.clear")
    api_client.command("alarms.setProjectSounds", {"sounds": {"sequence": "A-4"}})
    api_client.command("notifications.clearAll")
    time.sleep(0.15)


def _band_events(api_client) -> list:
    if not api_client.command_exists("notifications.list"):
        return []

    events = api_client.command("notifications.list").get("events", [])
    return [e for e in events if e.get("title") == "EGT"]


def _datasets_of(config: dict) -> list:
    return [d for g in config.get("groups", []) for d in g.get("datasets", [])]


def _egt_of(config: dict) -> dict:
    egt = [d for d in _datasets_of(config) if d.get("title") == "EGT"]
    assert len(egt) == 1
    return egt[0]


def _load_band_project(api_client, delay=None, while_visible=False) -> None:
    api_client.create_new_project(title="Alarm delay")
    time.sleep(0.3)
    api_client.command(
        "project.group.add", {"title": "Engine", "widgetType": GROUP_DATA_GRID}
    )
    time.sleep(0.2)
    api_client.command("project.dataset.add", {"groupId": 0, "options": 0})
    time.sleep(0.1)
    fields = dict(
        title="EGT",
        widget="gauge",
        widgetMin=0,
        widgetMax=1000,
        alarmBands=BANDS,
    )
    if delay is not None:
        fields["alarmDelay"] = delay
    if while_visible:
        fields["alarmsWhileVisible"] = True

    api_client.update_dataset(0, 0, **fields)
    time.sleep(0.2)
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
    api_client.set_operation_mode("project")
    assert api_client.command("project.activate")["loaded"]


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


def _group_unique_id(api_client, title: str) -> int:
    for group in api_client.command("project.group.list")["groups"]:
        if group.get("title") == title:
            return group["uniqueId"]

    raise AssertionError(f"no group titled {title}")


def _show(api_client, workspace_id: int, settle: float) -> None:
    api_client.command("ui.window.setActiveGroup", {"groupId": workspace_id})
    time.sleep(settle)


# ---------------------------------------------------------------------------
# AC3 — a spike shorter than the delay raises nothing
# ---------------------------------------------------------------------------


@pytest.mark.integration
@pytest.mark.project
@pytest.mark.network
def test_spike_shorter_than_the_delay_raises_nothing(
    api_client, device_simulator, clean_state
):
    _fresh(api_client)
    _load_band_project(api_client, delay=DELAY_S)
    _connect(api_client, device_simulator)

    _send(device_simulator, [500.0, 520.0])
    _send(device_simulator, [950.0] * 5)
    assert _point(_state(api_client), "EGT") == {}

    for _ in range(6):
        _send(device_simulator, [500.0] * 5)
        assert _point(_state(api_client), "EGT") == {}

    assert _band_events(api_client) == []


# ---------------------------------------------------------------------------
# AC4 — a value that stays alarms after the delay, with no further data
# ---------------------------------------------------------------------------


@pytest.mark.integration
@pytest.mark.project
@pytest.mark.network
def test_value_that_stays_alarms_after_the_delay_without_new_data(
    api_client, device_simulator, clean_state
):
    _fresh(api_client)
    _load_band_project(api_client, delay=DELAY_S)
    _connect(api_client, device_simulator)

    _send(device_simulator, [500.0, 520.0, 950.0])
    entered = time.monotonic()
    time.sleep(1.0)
    assert _point(_state(api_client), "EGT") == {}

    time.sleep(max(0.0, entered + DELAY_S + 1.5 - time.monotonic()))
    point = _point(_state(api_client), "EGT")
    assert point.get("kind") == "band"
    assert point.get("priority") == 2
    assert point.get("state") == "alert"


@pytest.mark.integration
@pytest.mark.project
@pytest.mark.network
def test_no_delay_alarms_at_once(api_client, device_simulator, clean_state):
    _fresh(api_client)
    _load_band_project(api_client)
    _connect(api_client, device_simulator)

    _send(device_simulator, [500.0, 520.0, 950.0])
    time.sleep(1.0)
    assert _point(_state(api_client), "EGT").get("kind") == "band"


# ---------------------------------------------------------------------------
# AC5 — a reveal starts the delay
# ---------------------------------------------------------------------------


@pytest.mark.integration
@pytest.mark.project
@pytest.mark.network
def test_reveal_starts_the_delay(api_client, device_simulator, clean_state):
    if not api_client.command("ui.window.getStatus").get("sessionActive", True):
        pytest.skip("No dashboard session active (headless mode)")

    _fresh(api_client)
    _load_band_project(api_client, delay=DELAY_S, while_visible=True)
    api_client.command(
        "project.group.add", {"title": "Other", "widgetType": GROUP_DATA_GRID}
    )
    time.sleep(0.2)
    api_client.command("project.dataset.add", {"groupId": 1, "options": 0})
    time.sleep(0.1)
    api_client.update_dataset(1, 0, title="Spare")
    time.sleep(0.2)

    api_client.command("project.workspace.setCustomizeMode", {"enabled": True})
    time.sleep(0.2)
    engine = _group_unique_id(api_client, "Engine")
    other = _group_unique_id(api_client, "Other")
    a = api_client.command("project.workspace.add", {"title": "A"})["id"]
    b = api_client.command("project.workspace.add", {"title": "B"})["id"]
    api_client.command(
        "project.workspace.addWidget",
        {"workspaceId": a, "groupId": other, "widgetType": "datagrid"},
    )
    api_client.command(
        "project.workspace.addWidget",
        {"workspaceId": b, "groupId": engine, "widgetType": "gauge", "datasetId": 0},
    )
    time.sleep(0.5)
    _show(api_client, a, settle=1.0)

    _connect(api_client, device_simulator)
    _send(device_simulator, [500.0, 520.0, 950.0, 950.0])
    time.sleep(DELAY_S + 1.0)
    assert _point(_state(api_client), "EGT") == {}

    _show(api_client, b, settle=0.7)
    assert _point(_state(api_client), "EGT") == {}

    time.sleep(DELAY_S + 0.8)
    point = _point(_state(api_client), "EGT")
    assert point.get("kind") == "band"
    assert point.get("state") == "alert"


# ---------------------------------------------------------------------------
# AC6 — the property in the project file and the API
# ---------------------------------------------------------------------------


@pytest.mark.integration
@pytest.mark.project
def test_alarm_delay_round_trips_through_export(api_client, clean_state):
    _fresh(api_client)
    _load_band_project(api_client, delay=2.5)

    exported = api_client.command("project.exportJson")["config"]
    assert _egt_of(exported).get("alarmDelay") == 2.5

    api_client.create_new_project(title="Round trip")
    time.sleep(0.3)
    api_client.load_project_from_json(exported)
    time.sleep(0.5)

    reloaded = api_client.command("project.exportJson")["config"]
    assert _egt_of(reloaded).get("alarmDelay") == 2.5

    _load_band_project(api_client)
    plain = api_client.command("project.exportJson")["config"]
    assert all("alarmDelay" not in d for d in _datasets_of(plain))


@pytest.mark.integration
@pytest.mark.project
@pytest.mark.parametrize("bad", [-0.5, 3600.5])
def test_alarm_delay_out_of_range_is_refused(api_client, clean_state, bad):
    _fresh(api_client)
    _load_band_project(api_client, delay=1.0)

    with pytest.raises(APIError) as refused:
        api_client.update_dataset(0, 0, alarmDelay=bad)

    assert "alarmDelay" in refused.value.message
    exported = api_client.command("project.exportJson")["config"]
    assert _egt_of(exported).get("alarmDelay") == 1.0
