"""
Joystick Control on connect (spec 0149) -- Pro feature.

A project can ask for Joystick Control to turn on when the user connects. The decision itself
is pinned without an app by `tst_joystick_on_connect`; what needs a running app is the project
file:

 * The setting round-trips through a load and an export and is written only when on, so a
   project that never enabled it saves byte for byte as before.
 * A connect that comes from the API never turns Joystick Control on, whatever the project
   says. That is observed through `joysticks.rumble`, which is refused while control is off.

Requires the app up with the API Server enabled. No joystick is needed.

Copyright (C) 2020-2026 Alex Spataru
SPDX-License-Identifier: LicenseRef-SerialStudio-Commercial
"""

import time

import pytest

from utils.api_client import APIError

KEY = "joystickControlOnConnect"


def _project(title: str, *, on_connect: bool) -> dict:
    """A project with one slider bound to the left stick of a standard gamepad."""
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
                "frameStart": "$",
                "frameEnd": "\n",
                "frameDetection": 0,
                "checksumAlgorithm": "",
                "decoderMethod": 0,
                "frameParserCode": "function parse(frame) { return frame.split(','); }",
                "frameParserLanguage": 0,
                "connectionSettings": {},
            }
        ],
        "tables": [],
        "groups": [
            {
                "title": "G",
                "widget": "",
                "datasets": [{"title": "Value", "value": "%1", "index": 1}],
                "outputWidgets": [
                    {
                        "title": "Throttle",
                        "type": 1,
                        "minValue": 0,
                        "maxValue": 100,
                        "initialValue": 50,
                        "joystick": {
                            "slot": 0,
                            "input": "axis",
                            "layout": "standard",
                            "control": "lefty",
                        },
                    }
                ],
            }
        ],
        "actions": [],
    }
    if on_connect:
        project[KEY] = True

    return project


@pytest.fixture
def pro_only(api_client):
    """Skip on a GPL build, which has no joystick control."""
    if not api_client.command_exists("joysticks.rumble"):
        pytest.skip("joystick control unavailable -- GPL build")


@pytest.mark.project
def test_setting_is_saved_only_when_on(api_client, clean_state):
    """The key survives a load and an export; a project without it exports without it."""
    title = f"JoystickOnConnect_{time.time_ns()}"

    api_client.load_project_from_json(_project(title, on_connect=True))
    time.sleep(0.3)
    assert api_client.command("project.exportJson")["config"].get(KEY) is True

    api_client.load_project_from_json(_project(title, on_connect=False))
    time.sleep(0.3)
    assert KEY not in api_client.command("project.exportJson")["config"]


@pytest.mark.project
def test_an_api_connect_leaves_control_off(
    api_client, device_simulator, clean_state, pro_only
):
    """R3: only a connect the user asked for in the window may turn control on."""
    title = f"JoystickApiConnect_{time.time_ns()}"
    api_client.load_project_from_json(_project(title, on_connect=True))
    time.sleep(0.3)

    api_client.configure_network(host="127.0.0.1", port=9000, socket_type="tcp")
    api_client.connect_device()
    try:
        time.sleep(1.0)
        with pytest.raises(APIError) as refused:
            api_client.command(
                "joysticks.rumble", {"slot": 0, "strength": 0.5, "durationMs": 100}
            )

        assert refused.value.code == "OPERATION_FAILED"
    finally:
        api_client.disconnect_device()
