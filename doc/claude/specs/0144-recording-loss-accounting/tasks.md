---
spec: 0144-recording-loss-accounting
phase: tasks
updated: 2026-12-28
---

# Tasks 0144 — Recording loss accounting

> **The ordered checklist.** `/ss-implement` decomposes the Design in [`spec.md`](./spec.md)
> into units that are small, ordered, and *individually verifiable*, works the list top to
> bottom and keeps the boxes current. No approval gate: the spec was the gate.

## Tasks

### T1 — Count a refused enqueue (hotpath)

- **Files:** `core/Core/DataModel/FrameConsumer.h`
- **Does:** `m_queueOverruns` and `queueOverruns()`. Invariant: one relaxed `fetch_add` inside
  the branch where `try_enqueue` already failed; the path that enqueues is unchanged, and no
  mutex, allocation or signal is added. The member sits after the existing ones so the two
  cache-line-aligned hot atomics keep their layout.
- **Verify:** `code-verify --check`; `tst_frame_consumer` (T7); `--benchmark-hotpath` by the
  maintainer.
- **Deps:** none
- [x] done

### T2 — The ledger, the table and the reader

- **Files:** `core/Storage/Sessions/LossLedger.h` (new), `BlockReader.h`,
  `DatabaseManager/DatabaseSchema.h` / `.cpp`, `DatabaseManager.h`, `core/Storage/CMakeLists.txt`
- **Does:** `LossSite`, `LossEntry`, the pure `LossLedger` (growth per counter, carry of what
  the writer refused), the DDL and the one INSERT; `createLossTable()` from `createAll()`;
  `kUserVersion` 6; `sessionLossTotals()` behind the table probe.
- **Verify:** `tst_session_losses` (T7).
- **Deps:** none
- [x] done

### T3 — The loss lane in the exporter

- **Files:** `core/Storage/Sessions/Export.h` / `.cpp`, `ExportLosses.cpp` (new)
- **Does:** Moves the health sample into `ExportLosses.cpp` and widens it: per-source link
  drops and lost stream blocks from `PipelineHost::sourceActivity()`, the recorder, raw and
  snapshot overruns. Entries go to the worker through an SPSC queue; a refused entry stays in
  the ledger. `closeFile()` samples once more, and `closeResources()` writes the queue before
  `finalizeSession`. Invariants: the session boundary order is unchanged, loss rows are in
  neither fingerprint, no sample is re-stamped, `Export.cpp` stays under the 1,500-line cap.
- **Verify:** `code-verify --check`; `test_session_loss_records.py`.
- **Deps:** T1, T2
- [x] done

### T4 — Readers: list, delete, API, report, detail panel

- **Files:** `core/Storage/Sessions/DatabaseWorker.cpp`, `DatabaseManager.cpp`, `ReportData.h` /
  `.cpp`, `HtmlReport.cpp`, `core/Api/API/Handlers/SessionsHandler.cpp`,
  `app/qml/DatabaseExplorer/SessionDetail.qml`
- **Does:** Loss totals on every session row (one grouped query), the delete cascade,
  `sessions.get` `losses` and `lossRecords`, `sessions.getStatus` `queueOverruns`, the report
  row and the **Data lost** line.
- **Verify:** `code-verify --check`; `test_session_loss_records.py`; the maintainer's eyes on
  the panel and a report.
- **Deps:** T2
- [x] done

### T5 — The Problem Center finding

- **Files:** `core/Ui/Misc/Problems/LinkCheckers.cpp`
- **Does:** `recorder-blocks-lost`, one finding per recorder that has discarded blocks since
  its file opened, banded text.
- **Verify:** `code-verify --check`; AC6 by the maintainer.
- **Deps:** T1
- [x] done

### T6 — Docs

- **Files:** `doc/help/Historian.md`, `Problem-Center.md`, `API-Reference.md`,
  `doc/claude/architecture/export.md`, `dataflow.md`
- **Does:** Replaces the wrong sentence about `frames_dropped`, documents the loss records,
  the finding and the API fields.
- **Verify:** `documentation-verify.py`, `claim-verify.py`.
- **Deps:** T3, T4, T5
- [x] done

### T7 — Tests

- **Files:** `app/tests/tst_session_losses.cpp` (new), `tst_frame_consumer.cpp`,
  `tst_sessions_legacy_archive.cpp`, `app/tests/CMakeLists.txt`,
  `tests/integration/test_session_loss_records.py` (new)
- **Does:** AC1 (overrun count), AC2 and AC3 (ledger, rows, carry), AC4 (legacy archives),
  AC5 and AC8 (a recorded session with a forced loss, then its deletion).
- **Verify:** `ctest -R "tst_session_losses|tst_frame_consumer|tst_sessions_legacy_archive"`;
  `pytest tests/integration/test_session_loss_records.py`.
- **Deps:** T1 to T4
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
