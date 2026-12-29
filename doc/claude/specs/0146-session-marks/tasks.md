---
spec: 0146-session-marks
phase: tasks
updated: 2026-12-28
---

# Tasks 0146 — Session marks

> **The ordered checklist.** `/ss-implement` decomposes the Design in [`spec.md`](./spec.md)
> into units that are small, ordered, and *individually verifiable*, works the list top to
> bottom and keeps the boxes current. No approval gate: the spec was the gate.

## Tasks

### T1 — The pure pieces

- **Files:** `core/Storage/Sessions/SessionMarks.h` (new)
- **Does:** Limits, the DDL and the one INSERT, origin names, text validation, `markTimeNs`,
  `insertMarkRow`, `MarkEdgeFinder`. Header-only so both workers and the unit test run the
  same code.
- **Verify:** `code-verify --check`; `tst_session_marks` (T8).
- **Deps:** none
- [x] done

### T2 — The recorder's mark lane

- **Files:** `core/Storage/Sessions/Export.h` / `.cpp`, `ExportMarks.cpp` (new),
  `core/Storage/CMakeLists.txt`
- **Does:** `addMark()` / `placeMark()` on the controller, the SPSC mark queue, the worker's
  `writeMarks()` in its once-a-second pass and before `finalizeSession`, the stored-mark
  notification. Invariants: the queue has one producer (the controller's thread, asserted);
  the block path is untouched; the stamp is read once and never re-stamped.
- **Verify:** `code-verify --check`, `--tu-census` (`Export.cpp` stays under 1,500).
- **Deps:** T1
- [x] done

### T3 — Schema and reader

- **Files:** `DatabaseManager/DatabaseSchema.h` / `.cpp`, `DatabaseManager.h` (`kUserVersion`
  7), `BlockReader.h`
- **Does:** `createMarksTable()` in `createAll()`, `sessionMarks()` behind the table probe.
- **Verify:** `code-verify --check`; the legacy-archive case (T8).
- **Deps:** T1
- [x] done

### T4 — Historian worker and facade

- **Files:** `DatabaseWorker.h` / `.cpp`, `DatabaseWorkerMarks.cpp` (new),
  `DatabaseManager.h` / `.cpp`, `DatabaseManager/SessionMarks.cpp` (new)
- **Does:** Marks in the session-list rows; update, delete, delete-with-session, the
  marks-from-data scan; the facade's list for QML, replay-at-mark and the three mutations.
  Invariant: every mutation refuses the live session, on the facade and again on the worker.
- **Verify:** `code-verify --check`, `layer-verify.py`, `--singleton-census --check`.
- **Deps:** T3
- [x] done

### T5 — Replay

- **Files:** `core/Storage/Sessions/Player.h` / `.cpp`, `app/qml/Dialogs/PlayerDialog.qml`,
  `SqlitePlayer.qml`
- **Does:** `seekToSessionTime()` through the scrub path, kept while the session loads;
  previous and next mark; the two buttons on the session player.
- **Verify:** `code-verify --check`; AC7 is the maintainer's.
- **Deps:** T4
- [x] done

### T6 — API commands and their classification

- **Files:** `core/Api/API/Handlers/SessionsHandler.h` / `.cpp`, `SessionsMarksHandler.cpp`
  (new), `CommandCapabilities.cpp`, `SealedPolicy.cpp`, `app/rcc/ai/command_safety.json`,
  `CommandSafetyTable.cpp` (generated), `core/Api/CMakeLists.txt`
- **Does:** The five `sessions.*` mark commands. Protected surface: tiers as the spec's table
  (Confirm, Safe, Confirm, AlwaysConfirm, Confirm), no capability, and all five denied in a
  sealed process with the rest of the namespace (Amendment 1, item 1).
- **Verify:** `code-verify --check`, `registry-verify.py`; `tst_sealed_policy_registry` and
  the capability and safety sweeps are the maintainer's `ctest`.
- **Deps:** T4
- [x] done

### T7 — The Mark command and the Historian window

- **Files:** `app/rcc/commands/dashboard.json`, `layouts/start-menu.json`,
  `layouts/menubar.json`, `core/Ui/UI/CommandStrings.cpp` (generated),
  `app/qml/Commands/DashboardCommandBindings.qml`, `app/qml/DatabaseExplorer/SessionDetail.qml`,
  `MarksFromDataDialog.qml` (new), `app/CMakeLists.txt`, `core/Storage/Sessions/ReportData.h` /
  `.cpp`, `HtmlReport.cpp`
- **Does:** `session.mark` with its shortcut, the mark list with rename, delete and replay,
  the marks-from-data dialog, the marks in the report.
- **Verify:** `code-verify --check`, `registry-verify.py`, `qmllint` for syntax; AC8 and AC10
  are the maintainer's.
- **Deps:** T2, T4
- [x] done

### T8 — Tests

- **Files:** `app/tests/tst_session_marks.cpp` (new), `tst_sessions_legacy_archive.cpp`,
  `app/tests/CMakeLists.txt`, `tests/integration/test_session_marks.py` (new)
- **Does:** AC1, AC2 (the time-zero half), AC6, AC9 as units; AC2 (the refusal), AC3, AC4,
  AC5, AC9 against a running app.
- **Verify:** `ctest -R "tst_session_marks|tst_sessions_legacy_archive"`;
  `pytest tests/integration/test_session_marks.py -v`.
- **Deps:** T1 to T6
- [x] done

### T9 — Docs

- **Files:** `doc/help/Historian.md`, `API-Reference.md`, `Toolbar-Reference.md`,
  `Operator-Deployments.md`, `doc/claude/architecture/export.md`, `doc/claude/TODO.md`
- **Does:** The feature, the commands, the table and `user_version` 7, the sealed rule, the
  icon placeholder.
- **Verify:** `documentation-verify.py`, `claim-verify.py`.
- **Deps:** T1 to T7
- [x] done

## Definition of Done

- [x] `code-verify --check` clean on every changed file; `clang-format --dry-run -Werror` clean
- [x] `layer-verify.py`, `--singleton-census --check` (805 / 409), `registry-verify.py`,
      `documentation-verify.py`, `claim-verify.py`
- [ ] Compiled (no compile database on the authoring machine; `syntax-check.py` not run)
- [ ] `ctest -R "tst_session_marks|tst_sessions_legacy_archive|tst_sealed_policy_registry"`
- [ ] `pytest tests/integration/test_session_marks.py -v` against a running Pro build
- [ ] `--benchmark-hotpath --min-fps 256000` (AC11)
- [ ] `qt-cpp-review` on the C++ diff
- [ ] `app/rcc/api/api-schema.json` refreshed from a built binary (`--dump-api-schema`)
- [ ] Translations refreshed for the new strings
