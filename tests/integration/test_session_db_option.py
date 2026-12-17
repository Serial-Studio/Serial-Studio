"""`--session-db <file>` names the file of one run's recording, and a bad file stops the launch.

Runs the Serial Studio binary directly (set `SS_BINARY`; skipped when it is absent): `--help`
names the option, and a file that cannot hold the recording ends the process with one line on
standard error, a non-zero exit code and the file unchanged. Which files are accepted is pinned
by `app/tests/tst_session_db_file.cpp`.
"""

import os
import subprocess
from pathlib import Path

import pytest

pytestmark = [pytest.mark.integration]

BINARY = os.environ.get("SS_BINARY", "")
TIMEOUT_S = 20


def run_cli(*args):
    """Run the binary with CLI flags and return (returncode, stdout, stderr)."""
    if not BINARY or not Path(BINARY).exists():
        pytest.skip("set SS_BINARY to the built Serial Studio executable")

    env = dict(os.environ)
    env.setdefault("QT_QPA_PLATFORM", "offscreen")
    proc = subprocess.run(
        [BINARY, *args],
        capture_output=True,
        text=True,
        timeout=TIMEOUT_S,
        env=env,
    )
    return proc.returncode, proc.stdout, proc.stderr


def test_help_names_the_option():
    """The option is listed, so it exists in this build."""
    code, stdout, stderr = run_cli("--help")

    assert code == 0
    assert "--session-db" in stdout + stderr


def test_a_file_that_is_no_session_database_ends_the_process(tmp_path):
    """A run must not start unrecorded, nor write into someone else's file."""
    other = tmp_path / "notes.db"
    other.write_bytes(b"not a database")

    code, _, stderr = run_cli("--session-db", str(other))

    assert code != 0
    lines = [line for line in stderr.splitlines() if "--session-db" in line]
    assert (
        len(lines) == 1
    ), f"expected one error line naming --session-db, got: {stderr!r}"
    assert other.read_bytes() == b"not a database"


def test_a_folder_that_cannot_be_created_ends_the_process(tmp_path):
    """A path under a plain file stands for a drive that is not there."""
    blocker = tmp_path / "blocker"
    blocker.write_bytes(b"x")

    code, _, stderr = run_cli("--session-db", str(blocker / "sub" / "job.db"))

    assert code != 0
    assert "--session-db" in stderr
