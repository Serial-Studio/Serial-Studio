---
spec: 0150-replay-image-view
phase: tasks
updated: 2026-12-29
---

# Tasks 0150 — Replay shows the pictures a session recorded

> **The ordered checklist.** `/ss-implement` decomposes the Design in [`spec.md`](./spec.md)
> into units that are small, ordered, and *individually verifiable*, works the list top to
> bottom and keeps the boxes current. No approval gate: the spec was the gate.

## Tasks

### T1 — The raw window read

- **Files:** `core/Storage/Sessions/Player/ReplayRawWindow.h`,
  `core/Storage/Sessions/Player/SessionDbReader.h/.cpp`
- **Does:** A header-only read of the `raw_bytes` rows in `(fromNs, toNs]`, in recorded order,
  newest kept under a byte cap, empty for an archive without the table. The reader forwards to
  it on its own GUI-thread, read-only connection.
- **Verify:** `code-verify.py --check`, `syntax-check.py`
- **Deps:** none
- [x] done

### T2 — The player's raw replay tap

- **Files:** `core/Storage/Sessions/Player.h/.cpp`
- **Does:** `rawBytesReplayed` and `rawReplayReset`, a cursor, `replayRawUpTo()` from the
  playback tick and `reseedRaw()` from settle and step. Nothing is read with no listener. All
  on the GUI thread; no new cross-thread connection.
- **Verify:** `code-verify.py --check`, `syntax-check.py`
- **Deps:** T1
- [x] done

### T3 — The Image View listens to replay

- **Files:** `core/Ui/UI/Widgets/ImageView.h/.cpp`
- **Does:** The scanner exists without a driver and can be reset; replay bytes of the widget's
  source feed it; during replay only the newest picture per event-loop pass is decoded and
  nothing is exported. Live behaviour is unchanged.
- **Verify:** `code-verify.py --check`, `syntax-check.py`
- **Deps:** T2
- [x] done

### T4 — Unit test for the window read

- **Files:** `app/tests/tst_session_raw_replay.cpp`, `app/tests/CMakeLists.txt`
- **Does:** Bounds, order, byte cap and the missing table.
- **Verify:** `ctest -R tst_session_raw_replay` (maintainer's build)
- **Deps:** T1
- [x] done

### T5 — Documentation

- **Files:** `doc/help/Historian.md`, `doc/claude/architecture/dashboard.md`
- **Does:** Replay shows recorded pictures; the Image View's second byte source.
- **Verify:** `documentation-verify.py`
- **Deps:** T3
- [x] done

## Definition of Done

- [x] Every acceptance criterion in `spec.md` is met and checked off there.
- [x] `python scripts/code-verify.py --check` is clean on all changed files (no new errors).
- [ ] `qt-cpp-review` run on the C++ diff; findings addressed or noted.
- [ ] `ss-hotpath` checks pass / `--benchmark-hotpath` not regressed (if hotpath touched).
- [x] Relevant `pytest` tests identified for the maintainer to run (listed in `spec.md`).
- [x] `python scripts/sanitize-commit.py` run, only if a generator input changed.
- [x] Diff is *what was asked, and only that* — no scope creep, no foreign files touched.
- [x] `spec.md` status set to `done`.
