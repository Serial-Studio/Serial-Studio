---
spec: 0147-session-explorer
phase: tasks
updated: 2026-12-28
---

# Tasks 0147 — Session explorer

> **The ordered checklist.** `/ss-implement` decomposes the Design in [`spec.md`](./spec.md)
> into units that are small, ordered, and *individually verifiable*, works the list top to
> bottom and keeps the boxes current. No approval gate: the spec was the gate.

## Tasks

### T1 — The pure reader

- **Files:** `core/Storage/Sessions/SessionOverview.h` (new), `BlockReader.h`
- **Does:** Block summaries, the outline, the both-sides-bounded window decode, reduction to
  columns from summaries and from samples, exact range statistics, the value at a time, the
  polyline builders, pairing, mark alignment and the difference. Header-only so the unit test
  links no application code. Invariants: a block is counted once; a merge never spans a
  pause; nothing here writes.
- **Verify:** `code-verify --check`; the arithmetic replayed against brute force in a
  scratchpad script; `tst_session_overview` (T6).
- **Deps:** none
- [x] done

### T2 — The reader's thread object and the one-shot read

- **Files:** `core/Storage/Sessions/SessionOverviewWorker.h` / `.cpp` (new),
  `core/Storage/CMakeLists.txt`
- **Does:** `OverviewWorker` (one read-only connection, opened and closed on its own thread)
  and `readOverview()` for the API. Invariant: every copy of a connection handle is gone
  before `removeDatabase`.
- **Verify:** `code-verify --check`, `layer-verify.py`, `--singleton-census --check`.
- **Deps:** T1
- [x] done

### T3 — The API command and its classification

- **Files:** `core/Api/API/Handlers/SessionsHandler.h`, `SessionsMarksHandler.cpp`,
  `CommandCapabilities.cpp`, `SealedPolicy.cpp`, `app/rcc/ai/command_safety.json`,
  `CommandSafetyTable.cpp` (generated)
- **Does:** `sessions.getOverview`. Protected surface: Safe tier, no capability, denied in a
  sealed process with the rest of `sessions.*` (the rule `sessions.get` follows).
- **Verify:** `code-verify --check`, `registry-verify.py`; `tst_sealed_policy_registry` is the
  maintainer's `ctest`.
- **Deps:** T2
- [x] done

### T4 — The view model

- **Files:** `core/Ui/UI/Widgets/SessionExplorer.h` / `.cpp` (new), `core/Ui/CMakeLists.txt`,
  `app/src/main.cpp`
- **Does:** Traces, shared and own value ranges, the view window, decoded windows past block
  resolution, cursor readouts; M2: the second session, pairing, offset, mark alignment,
  difference. Invariants: replies are dropped by generation, by session id and by cursor
  serial; the destructor joins the reader thread before members die; a zoom above block
  resolution posts nothing to the worker.
- **Verify:** `code-verify --check`, `layer-verify.py`, `--singleton-census --check`,
  `--tu-census --check`.
- **Deps:** T2
- [x] done

### T5 — The window and the commands

- **Files:** `app/qml/DatabaseExplorer/SessionExplorer.qml`, `SessionExplorerTraces.qml`,
  `CompareSessionDialog.qml` (new), `DatabaseCommandBindings.qml`, `DatabaseExplorer.qml`,
  `SessionDetail.qml`, `app/CMakeLists.txt`, `app/rcc/commands/database.json`,
  `layouts/database-detail-toolbar.json`, `core/Ui/UI/CommandStrings.cpp` (generated)
- **Does:** The explorer window, the dataset list, the compare dialog, `db.explore` and
  `db.compareSession`, both disabled for the recording session.
- **Verify:** `code-verify --check`, `registry-verify.py`, `qmllint` for syntax; AC8 to AC10
  are the maintainer's.
- **Deps:** T4
- [x] done

### T6 — Tests

- **Files:** `app/tests/tst_session_overview.cpp` (new), `tst_sessions_legacy_archive.cpp`,
  `app/tests/CMakeLists.txt`, `tests/integration/test_session_overview.py` (new)
- **Does:** AC1 to AC5, AC7 and AC11 as units; AC6 against a running app.
- **Verify:** `ctest -R "tst_session_overview|tst_sessions_legacy_archive"`;
  `pytest tests/integration/test_session_overview.py -v`.
- **Deps:** T1 to T3
- [x] done

### T7 — Docs

- **Files:** `doc/help/Historian.md`, `API-Reference.md`,
  `doc/claude/architecture/export.md`, `doc/claude/TODO.md`
- **Does:** The view, the comparison, the command, the reader's rules, the two icons.
- **Verify:** `documentation-verify.py`, `claim-verify.py`.
- **Deps:** T1 to T5
- [x] done

## Definition of Done

- [x] `code-verify --check` clean on every changed file; `clang-format --dry-run -Werror` clean
- [x] `layer-verify.py`, `--singleton-census --check`, `--tu-census --check`,
      `registry-verify.py`, `documentation-verify.py`, `claim-verify.py`
- [ ] Compiled (no compile database on the authoring machine; `syntax-check.py` not run)
- [ ] `ctest -R "tst_session_overview|tst_sessions_legacy_archive|tst_sealed_policy_registry"`
- [ ] `pytest tests/integration/test_session_overview.py -v` against a running Pro build
- [ ] AC8, AC9 and AC10 by eye
- [ ] `--benchmark-hotpath --min-fps 256000` (AC12)
- [ ] `app/rcc/api/api-schema.json` refreshed from a built binary (`--dump-api-schema`)
- [ ] Translations refreshed for the new strings
