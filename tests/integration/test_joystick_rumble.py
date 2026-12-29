"""
Joystick rumble command (spec 0149 R14 to R19) -- Pro feature.

`joysticks.rumble` shakes a joystick while Joystick Control is on. With no joystick attached,
what a running app can show is everything that happens before a motor is reached:

 * The command is listed.
 * A missing or malformed argument is refused as a bad argument, before anything else is
   looked at.
 * A well-formed request with Joystick Control off is refused. An app with no license or
   trial refuses it for that reason instead; either way nothing is sent.

The limits (strength, duration, one request per 50 ms per joystick) are pinned without an app
by `tst_joystick_rumble`. That a request reaches a real pad is a hand check.

Requires the app up with the API Server enabled.

Copyright (C) 2020-2026 Alex Spataru
SPDX-License-Identifier: LicenseRef-SerialStudio-Commercial
"""

import pytest

from utils.api_client import APIError

COMMAND = "joysticks.rumble"


@pytest.fixture
def pro_only(api_client):
    """Skip on a GPL build, where the command does not exist."""
    if not api_client.command_exists(COMMAND):
        pytest.skip("joysticks.rumble unavailable -- GPL build")


def _refusal(api_client, params: dict) -> APIError:
    with pytest.raises(APIError) as refused:
        api_client.command(COMMAND, params)

    return refused.value


def test_command_is_listed(api_client, pro_only):
    """The command is registered under its documented name."""
    assert api_client.command_exists(COMMAND)


@pytest.mark.parametrize(
    "params",
    [
        {"durationMs": 100},
        {"strength": 0.5},
        {},
    ],
)
def test_a_missing_argument_is_refused(api_client, pro_only, params):
    """Strength and duration are both required."""
    assert _refusal(api_client, params).code == "MISSING_PARAM"


@pytest.mark.parametrize(
    "params",
    [
        {"strength": "hard", "durationMs": 100},
        {"strength": 0.5, "durationMs": "long"},
        {"strength": 0.5, "durationMs": 0},
        {"strength": 0.5, "durationMs": -20},
        {"slot": -1, "strength": 0.5, "durationMs": 100},
        {"slot": 16, "strength": 0.5, "durationMs": 100},
        {"slot": 1.5, "strength": 0.5, "durationMs": 100},
    ],
)
def test_a_malformed_argument_is_refused(api_client, pro_only, params):
    """A value of the wrong kind or outside its range never reaches a joystick."""
    assert _refusal(api_client, params).code == "INVALID_PARAM"


def test_a_request_with_control_off_is_refused(api_client, clean_state, pro_only):
    """R15: nothing shakes a joystick the user has not switched on."""
    error = _refusal(api_client, {"slot": 0, "strength": 0.5, "durationMs": 100})
    assert error.code == "OPERATION_FAILED"
    assert "Joystick Control is off" in error.message or "license" in error.message
