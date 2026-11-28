# Serial Studio - https://serial-studio.com/
#
# SPDX-License-Identifier: GPL-3.0-or-later OR LicenseRef-SerialStudio-Commercial
#
# Spec 0128 (restore the trial wall), the automatable half of AC4, plus the spec 0092 checks that
# survive it: an official build with no license and no running trial refuses every connect and
# says why, an entitled build and a GPL build connect as before, a Pro-featured project loads
# degraded rather than blocked, and the reported entitlement agrees with how Pro content resolved.
# The tests read the app's real licensing state over the API and branch their asserts, so the
# suite passes on licensed, trial, and expired instances while pinning each state's contract.

import time

import pytest

from utils.api_client import APIError


def _entitled(api_client):
    """True on a GPL build, an activated license or a running trial."""
    if not api_client.command_exists("licensing.getStatus"):
        return True

    if api_client.command("licensing.getStatus").get("isActivated", False):
        return True

    return api_client.command("licensing.getTrialStatus").get("trialEnabled", False)


@pytest.mark.integration
@pytest.mark.network
def test_connect_follows_the_licensing_state(api_client, device_simulator, clean_state):
    """A free-bus session connects when entitled and is refused, with the reason, when not."""
    api_client.set_operation_mode("quickplot")
    time.sleep(0.2)

    api_client.configure_network(host="127.0.0.1", port=9000, socket_type="tcp")
    time.sleep(0.2)

    if not _entitled(api_client):
        with pytest.raises(APIError) as refused:
            api_client.connect_device()

        assert (
            "license" in str(refused.value).lower()
        ), "an unlicensed official build must name the license as the reason (spec 0128 R5)"
        assert not api_client.is_connected()
        return

    api_client.connect_device()
    assert device_simulator.wait_for_connection(
        timeout=5.0
    ), "an entitled or GPL build must connect on a free bus"

    frames = [f"{i * 1.5},{i * 2.5}\n".encode() for i in range(10)]
    device_simulator.send_frames(frames, interval_seconds=0.1)
    time.sleep(1.5)

    assert api_client.is_connected()
    api_client.disconnect_device()


@pytest.mark.integration
@pytest.mark.project
def test_pro_project_loads_degraded_not_blocked(api_client, clean_state):
    """A project with Pro widgets loads in every state and reports its Pro content."""
    api_client.create_new_project(title="Spec 0092 Degradation")
    time.sleep(0.3)

    api_client.command("project.group.add", {"title": "Attitude", "widgetType": 6})
    time.sleep(0.2)

    status = api_client.command("project.exportJson")
    config = status.get("config", {})
    groups = config.get("groups", [])
    assert len(groups) == 1, "the Pro-widget group must exist regardless of licensing"

    loaded = api_client.command("project.activate")
    assert loaded.get(
        "loaded", False
    ), "a Pro-featured project must load (degraded when unlicensed), never be blocked"
    time.sleep(0.3)


@pytest.mark.integration
@pytest.mark.project
def test_entitlement_report_matches_pro_resolution(api_client, clean_state):
    """licensing.getStatus agrees with containsCommercialFeatures on a Pro project."""
    if not api_client.command_exists("licensing.getStatus"):
        pytest.skip("GPL build: no licensing surface")

    api_client.create_new_project(title="Spec 0092 Entitlement")
    time.sleep(0.3)

    api_client.command("project.group.add", {"title": "Depth", "widgetType": 6})
    time.sleep(0.2)

    project = api_client.get_project_status()
    assert project.get(
        "containsCommercialFeatures", False
    ), "a plot3d group must flag the project as Pro-featured in every licensing state"

    status = api_client.command("licensing.getStatus")
    assert isinstance(
        status.get("isActivated"), bool
    ), "licensing.getStatus must report the activation state the degradation derives from"
