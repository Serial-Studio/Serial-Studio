---
spec: 0138-session-compact-storage
phase: tasks
updated: 2026-12-22
---

# Tasks 0138 — Compact session storage

> **The ordered checklist.** `/ss-implement` decomposes the Design in [`spec.md`](./spec.md)
> into units that are small, ordered, and *individually verifiable*, works the list top to
> bottom and keeps the boxes current. No approval gate: the spec was the gate.

## Conventions

- One task = one focused, reviewable change. If a task touches >3 files or needs a paragraph
  to describe, split it.
- **Verify** is how *this* unit is confirmed before moving on — usually
  `python scripts/code-verify.py --check <files>`, plus a test or a read-back where one fits.
- **Deps** lists task IDs that must land first.
- Order so the tree compiles (conceptually) after each task where practical.

## Tasks

### T1 — Codec: encodings, float32 samples, single-entry text

- **Files:** `core/Storage/Sessions/StreamBlockCodec.h`
- **Does:** Adds the three encoding constants, the float32 pack and unpack, and an
  encoding-aware value and text unpack that expands a folded row to `frames` entries. A blob
  whose length does not match its declared encoding is rejected, never decoded as another
  layout (R10).
- **Verify:** `syntax-check.py`, `code-verify.py --check`.
- **Deps:** none
- [x] done

### T2 — Schema: the `encoding` column and version 5

- **Files:** `core/Storage/Sessions/DatabaseManager/DatabaseSchema.h`, `.cpp`,
  `core/Storage/Sessions/DatabaseManager.h`
- **Does:** `encoding INTEGER` in `createBlockTable`, an additive `migrateBlocksTable` for
  writable archives, `kUserVersion` 5 and the compact capture-format constant 3. A read-only
  archive is never migrated, so nothing here may run on a reader's path.
- **Verify:** `syntax-check.py`, `code-verify.py --check`.
- **Deps:** none
- [x] done

### T3 — BlockCompactor: merge, fold, narrow, parse

- **Files:** `core/Storage/Sessions/BlockCompactor.h` (new), `.cpp` (new),
  `core/Storage/CMakeLists.txt`
- **Does:** `StorageOptions`, `parseStorageOptions()`, `EncodedRow`, and the per-drain merge:
  same source, structure generation, column identities, text/raw flags and per-column numeric
  flag, at most 64 samples, times rebased by integer arithmetic on the stamped values, nothing
  held across a drain. Row encoding moves here from `insertBlockRow` and a plain row's blobs
  are byte-for-byte today's.
- **Verify:** `syntax-check.py`, `code-verify.py --check`.
- **Deps:** T1
- [x] done

### T4 — Fingerprint covers the encoding

- **Files:** `core/Storage/Sessions/BlockFingerprint.h`, `.cpp`,
  `core/Storage/Sessions/Verifier.cpp`
- **Does:** `hashBlockRow` takes the encoding and feeds it only for a non-plain row, so every
  existing session hashes as it does today; the verifier's re-hash selects and passes it.
- **Verify:** `syntax-check.py`, `code-verify.py --check`.
- **Deps:** T2
- [x] done

### T5 — Readers decode by encoding

- **Files:** `core/Storage/Sessions/BlockReader.h`, `core/Storage/Sessions/DatabaseWorker.cpp`,
  `core/Storage/Sessions/ReportData.cpp`
- **Does:** `blockColumns(db)` with the legacy probe (a literal 0 where the column is absent),
  `decodeBlockRow` by encoding, `decodeBlockRowAt()` for one instant, and the three callers
  that named `kBlockColumns` switch over. No reader may name a column the archive lacks.
- **Verify:** `syntax-check.py`, `code-verify.py --check`.
- **Deps:** T1, T2
- [x] done

### T6 — Player reads compact rows at flat cost

- **Files:** `core/Storage/Sessions/Player/SessionDbReader.h`, `.cpp`
- **Does:** Dense fetch decodes by encoding; the cursor-row read goes through
  `decodeBlockRowAt()` so a 64-sample row costs one sample decode per displayed frame (R9).
- **Verify:** `syntax-check.py`, `code-verify.py --check`.
- **Deps:** T5
- [x] done

### T7 — Project options

- **Files:** `core/Core/DataModel/FrameKeys.h`, `core/Pipeline/DataModel/ProjectModel.h`,
  `.cpp`, `core/Pipeline/DataModel/Project/ProjectLoader.cpp`,
  `core/Pipeline/DataModel/Project/ProjectPersistence.cpp`
- **Does:** Two booleans sharing one notify signal, setters under `ProjectUndoScope` with
  `setModified(true)`, reset on a new project, read on load, written only when true. Undo
  history: every mutator opens a scope. `ProjectLoader.cpp` may grow by 2 lines at most.
- **Verify:** `syntax-check.py`, `code-verify.py --check` (the 1500-line cap is the check).
- **Deps:** none
- [x] done

### T8 — Recorder routes through the compactor

- **Files:** `core/Storage/Sessions/Export.h`, `.cpp`
- **Does:** `processItems` feeds the compactor and writes every merged block before the
  drain's commit; `insertBlockRow` binds an `EncodedRow`; the options are latched once in
  `createDatabase`, the command-line override first; a compact session is stamped format 3;
  the options' notify signal refreshes the project snapshot. Session boundary: nothing is
  pending after a drain. `Export.cpp` must end below 1500 lines.
- **Verify:** `syntax-check.py`, `code-verify.py --check`.
- **Deps:** T2, T3, T4, T7
- [x] done

### T9 — `--session-storage`

- **Files:** `app/src/Misc/CLI.h`, `.cpp`
- **Does:** Registers the option, validates it where `--session-db` is validated (error line
  and non-zero exit on a bad value), hands the result to
  `Sessions::setStorageOverride()`, and adds it to the deployment warning list.
- **Verify:** `syntax-check.py`, `code-verify.py --check`.
- **Deps:** T8
- [x] done

### T10 — Project Editor toggles

- **Files:** `app/qml/ProjectEditor/Views/ProjectView.qml`
- **Does:** Two toggles beside "Change-Driven Transforms" with tooltips; the float32 tooltip
  states the precision.
- **Verify:** `code-verify.py --check`.
- **Deps:** T7
- [x] done

### T11 — Unit and fuzz tests

- **Files:** `app/tests/tst_block_compactor.cpp` (new), `app/tests/tst_stream_block_codec.cpp`,
  `app/tests/tst_sessions_export_worker.cpp`, `app/tests/fuzz/fuzz_block_codec.cpp`,
  `app/tests/CMakeLists.txt`
- **Does:** AC1 to AC4, AC8 and the unit half of AC12.
- **Verify:** `syntax-check.py`, `code-verify.py --check`; the maintainer runs `ctest`.
- **Deps:** T1, T3, T8
- [x] done

### T12 — Integration test

- **Files:** `tests/integration/test_session_compact_storage.py` (new)
- **Does:** AC5, AC6 and AC9: record a table-fed project with the option on, replay, verify,
  assert bytes per slow sample.
- **Verify:** `python -m py_compile`; the maintainer runs it against a live app.
- **Deps:** T8
- [x] done

### T13 — Docs

- **Files:** `doc/claude/architecture/export.md`, `doc/help/Session-Database.md`,
  `doc/help/Project-Editor.md`, `doc/help/Command-Line-Interface.md`, `doc/help/Historian.md`
- **Does:** The `blocks` layout, the two options, what float32 loses, the compatibility note
  and the command-line argument (R11).
- **Verify:** `python scripts/documentation-verify.py` on the manual pages.
- **Deps:** T8, T9
- [x] done

## Definition of Done

- [ ] Every acceptance criterion in `spec.md` is met and checked off there.
- [x] `python scripts/code-verify.py --check` is clean on all changed files (no new errors).
- [x] `qt-cpp-review` run on the C++ diff; findings addressed or noted.
- [x] `ss-hotpath` checks pass / `--benchmark-hotpath` not regressed (if hotpath touched). Not touched.
- [x] Relevant `pytest` tests identified for the maintainer to run (listed in `spec.md`).
- [x] `python scripts/sanitize-commit.py` run, only if a generator input changed.
- [ ] Diff is *what was asked, and only that* — no scope creep, no foreign files touched.
- [ ] `spec.md` status set to `done`. Left `in-progress`: the maintainer accepted the diff at
      1.95 times the approved size, and nothing has been compiled or run yet.
