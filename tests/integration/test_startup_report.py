"""A start past the threshold leaves a report and one Problem Center entry (spec 0137).

These tests need a launch of their own. `SS_STARTUP_STALL_MS=1` in the app's environment lowers
the ten second threshold to a millisecond, so every start counts as a slow one: the watchdog
writes the report while the launch is still running, the end of the start rewrites it with the
final durations, and the Problem Center lists the start. Set `SS_EXPECT_SLOW_START=1` for the
tests once the app runs that way; against any other instance they skip.

The report path is read out of the finding, which is how a user learns it too. The stack sample
is macOS only, because that is the one system with a sampler a process can point at itself.
"""

import os
import re
import sys
import time
from pathlib import Path

import pytest

pytestmark = [pytest.mark.integration]

EXPECT_SLOW_START = os.environ.get("SS_EXPECT_SLOW_START", "") == "1"
CHECKER_ID = "startup.slow"
FINDING_WAIT_S = 15
SAMPLE_WAIT_S = 40


def slow_start_findings(api_client):
    """Poll the list the user sees, without asking for a run: the app requests it by itself."""
    if not EXPECT_SLOW_START:
        pytest.skip(
            "start the app with SS_STARTUP_STALL_MS=1 and set SS_EXPECT_SLOW_START=1"
        )

    findings = []
    deadline = time.monotonic() + FINDING_WAIT_S
    while time.monotonic() < deadline:
        result = api_client.command("problems.list", {"checkerId": CHECKER_ID})
        findings = result.get("findings", [])
        if findings:
            break

        time.sleep(0.5)

    return findings


def report_path(api_client):
    """The report named by the finding; the path is the last quoted text of the explanation."""
    findings = slow_start_findings(api_client)
    assert findings, "no slow-start finding, so there is no report path to read"

    quoted = re.findall(r'"([^"]+)"', findings[0].get("explanation", ""))
    assert quoted, f"the finding names no report: {findings[0].get('explanation')!r}"
    return Path(quoted[-1])


def test_a_slow_start_is_listed_once(api_client):
    """The entry appears with no request from the user, as information and not as a fault."""
    findings = slow_start_findings(api_client)

    assert len(findings) == 1, f"expected one slow-start finding, got {findings!r}"
    assert findings[0]["code"] == "slow-start"
    assert findings[0]["severity"] == "info"
    assert findings[0]["checkerId"] == CHECKER_ID


def test_the_report_holds_the_finished_start(api_client):
    """The final report replaced the one the watchdog wrote while the launch was running."""
    path = report_path(api_client)

    assert path.name.startswith("startup-") and path.suffix == ".txt"
    assert path.parent.name == "Diagnostics"
    assert path.is_file(), f"the finding names {path}, which does not exist"

    text = path.read_text(encoding="utf-8")
    assert text.startswith("Serial Studio startup report")
    assert "Threshold: 1 ms" in text
    assert "finished in" in text, "the report still describes a start in progress"
    for stage in ("qapplication", "core-services", "modules"):
        assert stage in text, f"stage {stage!r} is missing from the report"


def test_macos_saves_a_stack_sample_beside_the_report(api_client):
    """The sampler runs for five seconds and writes on exit, so the file arrives late."""
    if sys.platform != "darwin":
        pytest.skip("only macOS ships a sampler a process can point at itself")

    path = report_path(api_client)
    sample = path.with_name(path.name[: -len(".txt")] + ".sample.txt")

    deadline = time.monotonic() + SAMPLE_WAIT_S
    while time.monotonic() < deadline:
        if sample.is_file() and sample.stat().st_size > 0:
            break

        time.sleep(1.0)

    assert sample.is_file(), f"no stack sample at {sample}"
    assert sample.stat().st_size > 0, f"the stack sample at {sample} is empty"
