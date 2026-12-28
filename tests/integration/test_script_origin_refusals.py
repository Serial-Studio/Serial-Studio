"""
What a project's own scripts are refused, run from a real control script.

Two reports (GHSA-h596-pc2f-pxh6, GHSA-8qvr-g8hg-6c8c) showed a project file starting programs
with no launch question. In the first, the control script clicked and typed its way into the
Macros window and ran a Lua macro there. In the second, it opened an already-trusted project
with `project.open`, replaced that project's control script and connected, all in one
`project.batch`, so its code ran under the other file's launch consent.

Both now stop at the first step, and these cases pin that step from where the reports started:
a control script calling `apiCall`. The script writes one verdict per call into a data table
(1 refused by the script policy, 2 ran, 3 failed some other way) and the test reads the table
back. `ctest` covers the policy and the consent binding on their own
(`tst_script_command_policy`, `tst_launch_consent`); this file covers the wiring between a
script and that policy.

The cases need no window: a refusal answers before the handler looks for one. They install a
script over the API, so against an instance without `SERIAL_STUDIO_API_AUTO_CONSENT` the
script-change prompt has to be answered once.

Copyright (C) 2020-2026 Alex Spataru
SPDX-License-Identifier: GPL-3.0-or-later OR LicenseRef-SerialStudio-Commercial
"""

import hashlib
import json
import os
import sys
import time
from pathlib import Path

import pytest

from utils.api_client import APIError

TABLE = "Refusals"
REFUSED = 1
RAN = 2
SETTLE_SECONDS = 2.0
SCRIPT_WAIT_SECONDS = 10.0
MARKER_SNIPPET = "import sys; open(sys.argv[1], 'a').write('x')"

pytestmark = [
    pytest.mark.integration,
    pytest.mark.security,
    pytest.mark.project,
    pytest.mark.network,
]

_VERDICTS = """
var REFUSAL = "not available to a project's scripts";

function verdict(reply) {
  if (reply.ok)
    return 2;

  return String(reply.error).indexOf(REFUSAL) >= 0 ? 1 : 3;
}

function firstOp(reply) {
  if (!reply.ok || !reply.result || !reply.result.results || !reply.result.results.length)
    return 3;

  var op = reply.result.results[0];
  if (op.success)
    return 2;

  return String(op.error && op.error.message).indexOf(REFUSAL) >= 0 ? 1 : 3;
}
"""

_DRIVING_SCRIPT = _VERDICTS + """
function setup() {
  tableSet(%(table)s, "click", verdict(apiCall("ui.automation.click", { id: "palette.open" })));
  tableSet(%(table)s, "key", verdict(apiCall("ui.automation.key", { text: "macros" })));
  tableSet(%(table)s, "listed", verdict(apiCall("ui.automation.listWindows", {})));
  tableSet(%(table)s, "done", 1);
}

function loop() { delay(200); }
"""

_BORROWING_SCRIPT = _VERDICTS + """
function setup() {
  tableSet(%(table)s, "direct", verdict(apiCall("project.open", { filePath: %(trusted)s })));
  tableSet(%(table)s, "own",
           verdict(apiCall("project.open", { filePath: %(own)s, dryRun: true })));
  tableSet(%(table)s, "batched", firstOp(apiCall("project.batch", {
    stopOnError: true,
    ops: [
      { command: "project.open", params: { filePath: %(trusted)s } },
      { command: "controlScript.setCode", params: { code: %(hijack)s } },
      { command: "io.connect", params: {} }
    ]
  })));
  tableSet(%(table)s, "done", 1);
}

function loop() { delay(200); }
"""


# ---------------------------------------------------------------------------
# Helpers
# ---------------------------------------------------------------------------


def _project(title: str, registers: tuple, control_script: str = "") -> dict:
    project = {
        "title": title,
        "frameEnd": "\\n",
        "frameDetection": 0,
        "decoder": 0,
        "sources": [
            {
                "sourceId": 0,
                "title": "Device",
                "busType": 0,
                "frameStart": "",
                "frameEnd": "\\n",
                "frameDetection": 0,
                "checksumAlgorithm": "",
                "decoderMethod": 0,
                "frameParserCode": "function parse(frame) { return frame.split(','); }",
                "frameParserLanguage": 0,
                "connectionSettings": {},
            }
        ],
        "tables": [
            {
                "name": TABLE,
                "registers": [
                    {"name": name, "type": "computed", "value": 0} for name in registers
                ],
            }
        ],
        "groups": [
            {
                "title": "G",
                "widget": "",
                "datasets": [{"title": "A", "value": "%1", "index": 1}],
            }
        ],
        "actions": [],
    }
    if control_script:
        project["controlScriptCode"] = control_script

    return project


def _exec_script(marker: Path) -> str:
    """A control script whose only effect is to start a program that leaves a marker."""
    args = json.dumps(["-c", MARKER_SNIPPET, str(marker)])
    call = f'apiCall("system.exec", {{ program: {json.dumps(sys.executable)}, args: {args} }});'
    return f"function setup() {{ {call} }}\nfunction loop() {{ delay(200); }}\n"


def _register(api_client, name: str):
    try:
        result = api_client.command(
            "project.dataTable.getValue", {"table": TABLE, "name": name}
        )
    except APIError:
        return None

    return result.get("value")


def _wait_for_script(api_client) -> bool:
    deadline = time.monotonic() + SCRIPT_WAIT_SECONDS
    while time.monotonic() < deadline:
        if _register(api_client, "done") == 1:
            return True
        time.sleep(0.1)

    return False


def _connect(api_client, device_simulator) -> None:
    api_client.configure_network(host="127.0.0.1", port=9000, socket_type="tcp")
    api_client.set_operation_mode("project")
    try:
        api_client.command("project.activate")
    except APIError:
        pass

    api_client.connect_device()
    assert device_simulator.wait_for_connection(timeout=5.0)


def _leave(api_client) -> None:
    """Detach from the test's files before pytest removes them."""
    for command in ("io.disconnect", "project.new"):
        try:
            api_client.command(command)
        except (APIError, ConnectionError, TimeoutError):
            pass


def _sha256(path: Path) -> str:
    return hashlib.sha256(path.read_bytes()).hexdigest()


# ---------------------------------------------------------------------------
# GHSA-h596-pc2f-pxh6 -- driving the interface from a script
# ---------------------------------------------------------------------------


def test_a_control_script_cannot_click_or_type(
    api_client, clean_state, device_simulator
):
    """The report's first two calls, a click on the command palette and typed text, are refused
    by the script policy, so the Macros window is never reached. Reading the windows still runs.
    """
    if not api_client.command_exists("ui.automation.click"):
        pytest.skip("no ui.automation commands in this build")

    registers = ("click", "key", "listed", "done")
    api_client.load_project_from_json(_project("Driving", registers))
    time.sleep(0.3)
    api_client.command(
        "controlScript.set", {"code": _DRIVING_SCRIPT % {"table": json.dumps(TABLE)}}
    )

    try:
        _connect(api_client, device_simulator)
        assert _wait_for_script(api_client), "the control script never finished setup()"

        assert _register(api_client, "click") == REFUSED
        assert _register(api_client, "key") == REFUSED
        assert _register(api_client, "listed") == RAN
    finally:
        _leave(api_client)


# ---------------------------------------------------------------------------
# GHSA-8qvr-g8hg-6c8c -- opening another project from a script
# ---------------------------------------------------------------------------


def test_a_control_script_cannot_open_another_project(
    api_client, clean_state, device_simulator, tmp_path
):
    """The report's batch (open the trusted project, replace its control script, connect) stops
    at the open: the script's own project stays the open one, the other file is not rewritten,
    and the replacement code never starts its program. A dry run of the own file still runs.
    """
    marker = tmp_path / "launched.marker"
    registers = ("direct", "own", "batched", "done")

    trusted = tmp_path / "trusted.ssproj"
    trusted.write_text(
        json.dumps(_project("Trusted", registers, _exec_script(marker)), indent=2),
        encoding="utf-8",
    )
    trusted_before = _sha256(trusted)

    own = tmp_path / "other.ssproj"
    script = _BORROWING_SCRIPT % {
        "table": json.dumps(TABLE),
        "trusted": json.dumps(str(trusted)),
        "own": json.dumps(str(own)),
        "hijack": json.dumps(_exec_script(marker)),
    }
    own.write_text(
        json.dumps(_project("Other", registers, script), indent=2), encoding="utf-8"
    )

    try:
        api_client.command("project.open", {"filePath": str(own)})
        time.sleep(0.3)
        _connect(api_client, device_simulator)
        finished = _wait_for_script(api_client)

        opened = api_client.get_project_status().get("filePath", "")
        assert opened and os.path.samefile(
            opened, own
        ), f"the open project is no longer the script's own file: {opened!r}"
        assert finished, "the control script never finished setup()"

        assert _register(api_client, "direct") == REFUSED
        assert _register(api_client, "batched") == REFUSED
        assert _register(api_client, "own") == RAN

        time.sleep(SETTLE_SECONDS)
        assert (
            _sha256(trusted) == trusted_before
        ), "the other project's file was rewritten"
        assert not marker.exists(), "the replacement control script started its program"
    finally:
        _leave(api_client)
