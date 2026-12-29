---
spec: 0142-no-data-alarm
phase: tasks
updated: 2026-12-28
---

# Tasks 0142 — No-data alarm for a silent source

> **The ordered checklist.** `/ss-implement` decomposes the Design in [`spec.md`](./spec.md)
> into units that are small, ordered, and *individually verifiable*, works the list top to
> bottom and keeps the boxes current. No approval gate: the spec was the gate.

## Tasks

### T1 — The field, its key and its sanitizer

- **Files:** `core/Core/DataModel/Frame.h`, `FrameKeys.h`
- **Does:** Adds `Source::noDataTimeout`, `Keys::NoDataTimeout`, `kMaxNoDataTimeoutS` and
  `sanitizedNoDataTimeout()`. `serialize(const Source&)` writes the key only when positive;
  `read(Source&, ...)` sanitizes it. The source serializer lives here, so the project loader
  and saver need no change.
- **Verify:** `code-verify --check`; the round trip in `test_no_data_alarm.py`.
- **Deps:** none
- [x] done

### T2 — Per-source delivery counts, pulled

- **Files:** `core/Pipeline/IO/PipelineHost.h` / `.cpp`
- **Does:** Adds `SourceActivity` and `PipelineHost::sourceActivity()` beside `linkStats()`:
  frames extracted plus dense-lane blocks per source, with the drop counters spec 0144 reads.
  Invariant: pulled at 1 Hz from the GUI thread, exactly like `linkStats()`; no signal, no
  cache, nothing on the frame path, no lock added to a reader.
- **Verify:** `code-verify --check`; read-back against `linkStats()`.
- **Deps:** none
- [x] done

### T3 — The rule

- **Files:** `core/Ui/UI/Alarms/SourceSilenceWatch.h` / `.cpp` (new), `core/Ui/CMakeLists.txt`
- **Does:** The pure silence rule: `configure`, `restart`, `stop`, `sample(nowMs, counts)`.
- **Verify:** T7's unit test; a Python port replayed every expectation.
- **Deps:** none
- [x] done

### T4 — The alarm point

- **Files:** `core/Ui/UI/Alarms/AnnunciatorSequence.h`, `AlarmAnnunciator.h` / `.cpp`,
  `AnnunciatorSources.cpp` (new), `AnnunciatorChecker.cpp`, `core/Ui/CMakeLists.txt`,
  `app/qml/MainWindow/Panes/Dashboard/MasterAnnunciator.qml`
- **Does:** `PointKind::Source`; the annunciator samples the watch from `onHealthTick` BEFORE
  that slot's audio early returns, stops it first thing in `onLinkClosed`, and reports the
  three-way kind string. Invariants: no new signal wiring (everything rides the existing 1 Hz
  tick); a no-data point is never held across a dropped link; the notification carries the
  alarm-monitor origin so it does not become a second point. `definesAlarms` counts a limit.
- **Verify:** `code-verify --check`; `test_no_data_alarm.py`.
- **Deps:** T1, T2, T3
- [x] done

### T5 — The API

- **Files:** `core/Api/API/Handlers/SourceHandler.cpp`
- **Does:** `noDataTimeout` in `project.source.list` and as a range-checked field of
  `project.source.update`. `getConfig` returns it through the serializer. No command is added
  and no gate moves: `project.source.update` stays a Pro command.
- **Verify:** `code-verify --check`; `test_source_update_sets_and_refuses_the_limit`.
- **Deps:** T1
- [x] done

### T6 — The editor row

- **Files:** `core/Ui/ProjectEditor/ProjectEditorItemIds.h`, `EditorForms.cpp`,
  `EditorCommit.cpp`
- **Does:** One float row on the source form and its commit through `updateSource`, which
  opens the undo scope.
- **Verify:** `code-verify --check`; the maintainer edits the field and undoes it.
- **Deps:** T1
- [x] done

### T7 — Tests

- **Files:** `app/tests/tst_source_silence_watch.cpp` (new), `app/tests/CMakeLists.txt`,
  `tests/integration/test_no_data_alarm.py` (new)
- **Does:** AC1 and AC2 as a unit; AC3 to AC5, AC7, AC8 and R10 against a running app.
- **Verify:** `ctest -R tst_source_silence_watch`; `pytest tests/integration/test_no_data_alarm.py`.
- **Deps:** T3, T4, T5
- [x] done

### T8 — Docs

- **Files:** `doc/help/Aural-Alerts.md`, `Project-Editor.md`, `API-Reference.md`,
  `doc/claude/architecture/dashboard.md`, `app/rcc/ai/skills/alarms.md`
- **Does:** The option, the point kind, the API field, the architecture note.
- **Verify:** `python scripts/documentation-verify.py`, `python scripts/claim-verify.py`.
- **Deps:** T4, T5, T6
- [x] done

## Definition of Done

- [ ] Every acceptance criterion in `spec.md` is met and checked off there.
- [x] `python scripts/code-verify.py --check` is clean on all changed files (no new errors).
- [ ] `qt-cpp-review` run on the C++ diff; findings addressed or noted.
- [ ] `ss-hotpath` checks pass / `--benchmark-hotpath` not regressed (if hotpath touched).
- [x] Relevant `pytest` tests identified for the maintainer to run (listed in `spec.md`).
- [ ] `python scripts/sanitize-commit.py` run, only if a generator input changed.
- [x] Diff is *what was asked, and only that* — no scope creep, no foreign files touched.
- [ ] `spec.md` status set to `done`.
