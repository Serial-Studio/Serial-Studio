"""
Spec 0134 -- moving project items to another parent over the API.

AC3: a dataset moved to another group keeps its identity and settings, takes the new group's
device, and an X-axis reference to it still resolves.
AC4: a panel moved to another device takes its controls along; an action can be retargeted.
AC5: an output control moved to another panel appears once, in the new panel.
AC6: a refused move returns INVALID_PARAM and leaves the project unchanged.
AC7: one undo restores the project and one redo reapplies the move.
AC12: the four commands exist and behave as above.

The check and apply steps are pinned without the app by the C++ unit tst_project_reparent.
Sealed sessions deny the four commands through the sealed policy table, which the registry
sweep checks; that half is not exercised here.

Requires the app running with the API server on (localhost:7777). Two devices and output
controls need a license or an active trial.

Copyright (C) 2020-2026 Alex Spataru
SPDX-License-Identifier: GPL-3.0-or-later OR LicenseRef-SerialStudio-Commercial
"""

import pytest

from utils import APIError

_PARSER = """
function parse(frame) {
  return frame.split(",");
}
"""

_COMMANDS = (
    "project.dataset.moveToGroup",
    "project.group.moveToSource",
    "project.outputWidget.moveToPanel",
    "project.action.moveToSource",
)


def _source(source_id: int, title: str) -> dict:
    return {
        "sourceId": source_id,
        "title": title,
        "busType": 0,
        "frameStart": "",
        "frameEnd": "\\n",
        "frameDetection": 0,
        "checksumAlgorithm": "",
        "decoderMethod": 0,
        "frameParserCode": _PARSER,
        "frameParserLanguage": 0,
        "connectionSettings": {},
    }


def _control(title: str) -> dict:
    return {"title": title, "outputType": 0, "transmitFunction": ""}


def _project() -> dict:
    return {
        "title": "Reparent",
        "nextUniqueId": 300,
        "frameEnd": "\\n",
        "frameDetection": 0,
        "decoder": 0,
        "sources": [_source(0, "Device A"), _source(1, "Device B")],
        "groups": [
            {
                "title": "First",
                "widget": "",
                "sourceId": 0,
                "datasets": [
                    {"title": "a", "index": 1, "uniqueId": 101, "units": "V"},
                    {"title": "b", "index": 2, "uniqueId": 102, "units": "A"},
                ],
            },
            {
                "title": "Second",
                "widget": "",
                "sourceId": 1,
                "datasets": [
                    {"title": "c", "index": 1, "uniqueId": 201, "xAxis": 102},
                ],
            },
            {
                "title": "Panel A",
                "widget": "",
                "sourceId": 0,
                "groupType": 1,
                "datasets": [],
                "outputWidgets": [_control("One"), _control("Two")],
            },
            {
                "title": "Panel B",
                "widget": "",
                "sourceId": 1,
                "groupType": 1,
                "datasets": [],
                "outputWidgets": [_control("Three")],
            },
        ],
        "actions": [{"title": "Ping", "txData": "p", "sourceId": 0}],
    }


def _config(api_client) -> dict:
    return api_client.command("project.exportJson")["config"]


def _structure(api_client) -> tuple:
    config = _config(api_client)
    return config.get("groups", []), config.get("actions", [])


def _load(api_client) -> dict:
    """Loads the fixture and skips when the build or the edition cannot hold it."""
    for command in _COMMANDS:
        if not api_client.command_exists(command):
            pytest.skip(f"this build has no {command}")

    api_client.load_project_from_json(_project())
    config = _config(api_client)
    if len(config.get("sources", [])) < 2:
        pytest.skip("two devices need a license or an active trial")

    panels = [g for g in config["groups"] if g.get("groupType", 0) == 1]
    if len(panels) < 2 or not panels[0].get("outputWidgets"):
        pytest.skip("output controls need a license or an active trial")

    return config


def _refused(api_client, command: str, params: dict) -> None:
    before = _structure(api_client)
    with pytest.raises(APIError) as refused:
        api_client.command(command, params)

    assert refused.value.code == "INVALID_PARAM"
    assert _structure(api_client) == before


def _undo_redo(api_client, before: tuple, after: tuple) -> None:
    api_client.command("project.undo")
    assert _structure(api_client) == before
    api_client.command("project.redo")
    assert _structure(api_client) == after


@pytest.mark.project
def test_dataset_moves_to_another_group_and_keeps_its_identity(api_client, clean_state):
    """AC3 + AC7: same dataset, new group and device, references intact, one undo step."""
    _load(api_client)
    before = _structure(api_client)

    result = api_client.command(
        "project.dataset.moveToGroup", {"uniqueId": 102, "groupId": 1, "position": 0}
    )
    assert result["moved"] is True
    assert result["uniqueId"] == 102

    groups, _ = after = _structure(api_client)
    assert [d["title"] for d in groups[0]["datasets"]] == ["a"]
    assert [d["title"] for d in groups[1]["datasets"]] == ["b", "c"]

    moved = groups[1]["datasets"][0]
    assert moved["uniqueId"] == 102
    assert moved["index"] == 2
    assert moved["units"] == "A"
    assert groups[1]["datasets"][1]["xAxis"] == 102
    assert groups[1].get("sourceId", 0) == 1

    _undo_redo(api_client, before, after)


@pytest.mark.project
def test_dataset_moves_are_refused_without_changing_anything(api_client, clean_state):
    """AC6: same group, unknown group, an output panel and an unknown dataset."""
    _load(api_client)
    command = "project.dataset.moveToGroup"

    _refused(api_client, command, {"uniqueId": 102, "groupId": 0})
    _refused(api_client, command, {"uniqueId": 102, "groupId": 99})
    _refused(api_client, command, {"uniqueId": 102, "groupId": 2})
    _refused(api_client, command, {"uniqueId": 9999, "groupId": 1})
    _refused(api_client, command, {"uniqueId": None, "groupId": 1})
    _refused(api_client, command, {"uniqueId": 102, "groupId": 1, "position": "0"})

    with pytest.raises(APIError) as missing:
        api_client.command(command, {"uniqueId": 102})

    assert missing.value.code == "MISSING_PARAM"


@pytest.mark.project
def test_panel_moves_to_another_device_with_its_controls(api_client, clean_state):
    """AC4 + AC7: the panel's device changes; the model carries it to every control."""
    _load(api_client)
    before = _structure(api_client)

    result = api_client.command(
        "project.group.moveToSource", {"groupId": 2, "sourceId": 1}
    )
    assert result["moved"] is True

    groups, _ = after = _structure(api_client)
    assert groups[2].get("sourceId", 0) == 1
    for control in groups[2]["outputWidgets"]:
        assert control.get("sourceId", 1) == 1

    _undo_redo(api_client, before, after)

    _refused(api_client, "project.group.moveToSource", {"groupId": 2, "sourceId": 1})
    _refused(api_client, "project.group.moveToSource", {"groupId": 2, "sourceId": 7})
    _refused(api_client, "project.group.moveToSource", {"groupId": 42, "sourceId": 0})


@pytest.mark.project
def test_control_moves_to_another_panel(api_client, clean_state):
    """AC5 + AC6 + AC7: the control leaves one panel, joins the other; the last one stays."""
    _load(api_client)
    before = _structure(api_client)
    command = "project.outputWidget.moveToPanel"

    result = api_client.command(
        command, {"groupId": 2, "widgetId": 0, "toGroupId": 3, "position": 0}
    )
    assert result["moved"] is True

    groups, _ = after = _structure(api_client)
    assert [w["title"] for w in groups[2]["outputWidgets"]] == ["Two"]
    assert [w["title"] for w in groups[3]["outputWidgets"]] == ["One", "Three"]

    _undo_redo(api_client, before, after)

    _refused(api_client, command, {"groupId": 2, "widgetId": 0, "toGroupId": 3})
    _refused(api_client, command, {"groupId": 3, "widgetId": 0, "toGroupId": 3})
    _refused(api_client, command, {"groupId": 3, "widgetId": 0, "toGroupId": 0})
    _refused(api_client, command, {"groupId": 3, "widgetId": 9, "toGroupId": 2})


@pytest.mark.project
def test_action_is_retargeted_to_another_device(api_client, clean_state):
    """AC4 + AC7: the action's device changes and nothing else does."""
    _load(api_client)
    before = _structure(api_client)

    result = api_client.command(
        "project.action.moveToSource", {"actionId": 0, "sourceId": 1}
    )
    assert result["moved"] is True

    _, actions = after = _structure(api_client)
    assert actions[0].get("sourceId", 0) == 1
    assert actions[0]["title"] == "Ping"

    _undo_redo(api_client, before, after)

    _refused(api_client, "project.action.moveToSource", {"actionId": 0, "sourceId": 1})
    _refused(api_client, "project.action.moveToSource", {"actionId": 5, "sourceId": 0})
