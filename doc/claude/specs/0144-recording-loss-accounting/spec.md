---
spec: 0144-recording-loss-accounting
title: A recording says what it lost, and when
status: draft     # draft -> approved -> in-progress -> done | shelved
created: 2026-12-28
author: Alex Spataru
---

# Spec 0144 — A recording says what it lost, and when

> **Step 1 of 2 — what, why, and the design.** Everything above **Design** is readable without
> the codebase: no file paths, no class names, no signal wiring. Gate: do not start
> `/ss-implement` until a human marks this `approved`. It is the only gate.

## Problem / Motivation

A session file can be missing data without saying so. When the disk falls behind and the
recorder's queue fills, every block that arrives is discarded and nothing counts it. The
manual says the opposite: that those blocks are counted in the session's dropped-frame figure.
That figure is in fact something else, the number of frames the link's own queue dropped before
they were parsed, summed over every device.

The other loss sites are counted but the session does not keep them. Whole blocks lost by a
stream source (spec 0139) are a per-source count that lives until the link closes. Raw-byte
chunks that did not fit their queue are a count that only a status command returns. Variable
snapshots that did not fit theirs are not counted. None of them records when.

So a gap in a recorded channel has two possible readings that the file cannot tell apart: the
device was quiet, or the application lost the samples. Spec 0139 left "should a session file
record how many stream blocks were lost" open until the schema change of spec 0138 had landed.
It has.

## Goals

- Every place where recorded data can be lost between the driver and the file is counted.
- A session file records each loss: what kind, which source, how much, and when it was
  noticed, to the second.
- A gap in a recording with no loss record beside it means the device sent nothing.
- The Historian, the session report and the API show whether a session lost data.
- The manual states what each figure counts.

## Non-Goals

- No recovery of lost data and no change to any queue size or drop rule.
- No exact loss timestamp. A loss is noticed on a one-second sample; the record says "in the
  second before this time".
- No record of quiet periods as such. With complete loss accounting, quiet is what a gap
  without a loss record means.
- A failed database write cannot record itself. It stays visible as it is today: the recording
  indicator turns off, the status command reports it, and the session carries no fingerprint.
- No change to the meaning of the existing dropped-frame and overflow figures of a session.
- CSV and MDF4 files gain no loss record; their loss is counted and reported (R6), not written
  into the file.
- The audio driver's own input-overrun count is not included.

## Requirements

1. **R1 — The uncounted site is counted.** A block that a recording sink discards because its
   queue is full is counted per sink. This applies to the session, CSV and MDF4 recorders.
2. **R2 — The snapshot site is counted.** A variable snapshot that does not fit its queue is
   counted.
3. **R3 — Loss records.** While a session is recorded, each of these is written to the session
   file as a record with its kind, the source it belongs to where one is known, the amount,
   the unit, and the time it was noticed in the session's own time base:
   frames dropped by a link before parsing (per device), stream blocks lost before publication
   (per source), blocks the session recorder discarded, raw-byte chunks it discarded, and
   variable snapshots it discarded.
4. **R4 — Granularity.** Losses are sampled once a second. Consecutive seconds with loss of
   the same kind and source produce one record each; a second with no loss produces none.
5. **R5 — Nothing about loss is itself lost.** If a loss record cannot be handed to the writer
   at once, its amount is carried into the next sample. The amounts in the file add up to the
   counters' totals at session end, unless the database itself failed.
6. **R6 — Problem Center.** A recording sink that has discarded blocks since its file opened
   is reported: which recorder, roughly how many, and what to do. The finding stays until the
   file closes.
7. **R7 — Historian.** The session detail shows, for a session with loss records, a line with
   the total per kind, and nothing for a session without.
8. **R8 — Report.** A session report states the same totals in its metadata section when the
   session has loss records.
9. **R9 — API.** Reading a session returns its loss totals per kind and source and the number
   of loss records; the live status keeps its existing fields and adds the recorder's
   discarded-block count.
10. **R10 — Old files.** A session recorded before this change reads, replays, exports and
    verifies as before and shows no loss information. Opening such a database for writing
    adds the new table without touching existing rows.
11. **R11 — Deletion.** Deleting a session deletes its loss records in the same transaction.
12. **R12 — Stated contract.** The manual says what the dropped-frame figure counts, lists the
    loss kinds, and no longer claims that recorder-queue drops are in that figure.

## Acceptance Criteria

- [ ] **AC1 (R1)** — Unit: a recording sink whose queue is full discards the next items and its
  discard count equals the number offered beyond capacity; with room, the count stays zero.
- [ ] **AC2 (R3, R4, R5)** — Unit: the session worker, given three one-second samples with
  loss of two kinds and one clean second, writes five records with the right kinds, sources,
  amounts and ascending times, and the per-kind sums equal the injected totals.
- [ ] **AC3 (R5)** — Unit: with the hand-off to the writer refused for two samples, the third
  writes one record whose amount is the sum of all three.
- [ ] **AC4 (R10)** — Unit: the two frozen legacy archives open, list and replay unchanged, and
  a session read on them reports no loss information.
- [ ] **AC5 (R3, R9)** — Integration: a stream source whose transform sleeps past the hold
  (the spec 0139 forcing case) records a session; reading that session returns a stream-block
  loss with the source's id and a non-zero amount.
- [ ] **AC6 (R6)** — Maintainer observation: recording to a throttled disk (or with the writer
  paused under a debugger) until the queue fills lists the recorder in the Problem Center.
- [ ] **AC7 (R7, R8)** — Maintainer observation: the session from AC5 shows the loss line in
  the Historian detail and in its report; a clean session shows neither.
- [ ] **AC8 (R11)** — Integration: deleting the AC5 session leaves no row of it in the loss
  table.
- [ ] **AC9 (R12)** — The documentation and claim checks pass with the corrected text.
- [ ] **AC10 (constraint)** — `--benchmark-hotpath --min-fps 256000` passes and the
  export-phase rows stay inside their run-to-run spread.
- [ ] **AC11** — The existing session export and recording fidelity suites pass unchanged.

## Constraints & Invariants

- **Deciding constraint:** the publish path gains exactly one relaxed counter increment, on
  the branch that already failed to enqueue. The path that succeeds is unchanged: no lock, no
  allocation, no signal.
- Diagnostics are pulled, never pushed: loss is sampled from counters once a second, and no
  drop site emits anything.
- Loss records are not part of a session's reproducibility fingerprint. They describe the
  capture, not the data.
- The schema evolves additively. Readers probe for the new table; a read-only archive is never
  migrated.
- A counter that decreases means its owner was recreated; the sample restarts and records
  nothing for that step.
- The session boundary contract is unchanged: pending loss amounts are flushed before the
  session is finalized.
- Existing API fields keep their names and meanings.

## Premise Check

- **Question:** is there loss between the pipeline and the session file that the file does not
  record? If every site were already counted into the session, this spec would only be a
  presentation change.
- **Measured:** by reading the code; nothing was run. The shared enqueue of every recording
  sink returns silently when its queue refuses an item, and no counter is touched. The
  session's dropped-frame figure is bound from a once-a-second delta of the link's own
  dropped-frame counter, summed across devices, so the device is not known either. The
  variable-snapshot enqueue ignores its result. Stream-block loss and raw-chunk loss are
  counted but never written to the file. The manual's Historian page states that blocks
  dropped by a full block queue are counted in the dropped-frame figure, which the code does
  not do. Nothing in the report or the Historian window reads any loss figure; only the
  verifier reads the dropped-frame one.
- **Verdict:** the premise holds: the loss is silent and the documentation is wrong about it.
  Not measured: how often the recorder's queue (8,192 blocks) actually fills. That needs a
  running application on a slow disk and is AC6.

## Design

### Approach

`FrameConsumer::enqueueData` counts a refused enqueue in a relaxed atomic, with a
`queueOverruns()` reader. `Sessions::Export::sampleSessionHealth()`, which already runs at
1 Hz on the main thread and diffs the link counters, is widened: it diffs per-device link
drops, per-source stream-block loss, the recorder's own overruns, raw overruns and snapshot
overruns, and hands each non-zero delta to the worker through a small queue as a `LossEntry`
stamped with the steady clock, the way variable snapshots are stamped today. A delta that the
queue refuses stays in the sampler's pending totals. The worker writes the entries into a new
`session_losses` table inside its normal transaction. Readers go through one helper that
probes for the table.

Candidates considered:

- **Pulled loss records** (chosen): above.
- **Push at the drop site**: each site enqueues a record with the exact time. Exact to the
  nanosecond, and it puts a second enqueue on the path that is already overloaded, against the
  pulled-diagnostics rule.
- **Totals only**: five new columns on the session row, written at finalize. About a third of
  the size; drops "when" and "which source", so a gap still cannot be matched to a loss.

### Affected files

| File | Change | ± lines |
|------|--------|---------|
| `core/Core/DataModel/FrameConsumer.h` | count a refused enqueue; `queueOverruns()` | +14 |
| `core/Storage/Sessions/Export.h` / `.cpp` | `LossEntry` and its queue; the snapshot overrun counter; the calls into the loss lane from the 1 Hz sample, the batch write and `finalizeSession` | +55 |
| `core/Storage/Sessions/ExportLosses.cpp` (new) | the loss lane in its own translation unit: the widened health sample with pending totals, and the worker's `writeLosses()` | +130 |
| `core/Storage/Sessions/DatabaseManager/DatabaseSchema.h` / `.cpp` | `createLossTable()`; called from `createAll()` | +25 |
| `core/Storage/Sessions/DatabaseManager.h` | `kUserVersion` 6 | +1 |
| `core/Storage/Sessions/BlockReader.h` | `sessionLossTotals(db, sessionId)` behind the table probe | +45 |
| `core/Storage/Sessions/DatabaseWorker.cpp` | delete the session's loss rows; load totals for the detail | +30 |
| `core/Storage/Sessions/DatabaseManager.cpp` | expose the totals to the detail view | +20 |
| `core/Storage/Sessions/ReportData.cpp`, `HtmlReport.cpp` | totals into the report metadata | +30 |
| `core/Pipeline/IO/PipelineHost.h` / `.cpp` | per-device dropped-frame counts beside `linkStats()` | +25 |
| `core/Api/API/Handlers/SessionsHandler.cpp` | `sessions.get` totals; `sessions.getStatus` `queueOverruns` | +35 |
| `core/Ui/Misc/Problems/LinkCheckers.cpp` | `recorder-blocks-lost` finding for the three sinks | +50 |
| `app/qml/DatabaseExplorer/SessionDetail.qml` | the loss line | +20 |
| `app/tests/tst_frame_consumer.cpp`, `tst_sessions_export_worker.cpp`, `tst_sessions_legacy_archive.cpp` | AC1 to AC4 | +230 |
| `tests/integration/test_session_loss_records.py` (new) | AC5, AC8 | +110 |
| `doc/help/Historian.md`, `Problem-Center.md`, `API-Reference.md` | the corrected sentence, the table, the kinds, the finding | +30 |
| `doc/claude/architecture/export.md`, `dataflow.md` | the loss lane and the counter | +14 |
| **Total** | code 480 / tests 340 / docs 44 | **+864** |

`Export.cpp` is 1,499 lines today, one under the translation-unit cap, which is why the loss
lane gets its own file. Spec 0142 adds a per-source delivery count to the same pipeline host file. Whichever lands
second reuses the first one's accessor shape.

### Hotpath & threading impact

- **Touches the hotpath?** Yes, at one point: `FrameConsumer::enqueueData` is called on the
  pipeline thread for every published block by every recording sink. The change is one
  `fetch_add(1, relaxed)` inside the existing `if (!try_enqueue) return;` branch. The
  successful path gains nothing. No mutex, no allocation, no signal. Benchmark plan: AC10; the
  export-phase rows are informational, so the readout is the before and after figure.
- **New cross-thread signal/slot?** No. The main thread hands entries to the worker through a
  lock-free queue, as it does for variable snapshots.
- **New input to a cached hotpath flag?** No.
- **Timestamp ownership** — unchanged for samples. A loss record is stamped on the main thread
  with the steady clock at the moment it is noticed, and the worker converts it against the
  session baseline. It is not a sample and no sample is re-stamped.

### Data model, API and UI

- New table, created with `IF NOT EXISTS`:
  `session_losses(loss_id INTEGER PRIMARY KEY AUTOINCREMENT, session_id INTEGER NOT NULL,
  noticed_ns INTEGER NOT NULL, site TEXT NOT NULL, source_id INTEGER, amount INTEGER NOT NULL,
  unit TEXT NOT NULL)`, indexed on `(session_id, noticed_ns)`.
- `site` values: `link-queue` (frames), `stream-block` (blocks), `recorder-queue` (blocks),
  `raw-queue` (chunks), `snapshot-queue` (rows). A reader keeps a value it does not know.
- `sessions.get` adds `losses` (an array of `{site, sourceId, amount, unit, records}`) and
  `lossRecords`. `sessions.getStatus` adds `queueOverruns`. No new command, so no new entry in
  the command classification tables.
- `sessions.frames_dropped` and `overflow_bytes` keep their meaning.
- Problem Center finding `recorder-blocks-lost`, Warning, text banded like the stream finding
  so it stays stable between samples.

### Tradeoffs

| Decision | Options | Chosen + why |
|----------|---------|--------------|
| Where loss is observed | at the drop site / sampled at 1 Hz | Sampled: keeps every drop site to a counter and follows the pulled-diagnostics rule. One second is enough to match a gap. |
| Storage | new table / columns on the session row / a JSON blob | Table: queryable by time, additive, and old readers never see it. |
| Records per loss | one per sampled second / merged into intervals | One per second: no state to carry between samples and the sums are exact. A minute of loss is 60 small rows. |
| Fingerprint | include / exclude | Exclude: two captures of the same data can lose differently. |
| CSV and MDF4 | write loss into the file / count and report only | Report only: neither format has a place for it, and the Problem Center reaches the operator while it matters. |
| Counter type | plain integer / relaxed atomic | Atomic: it is written on the pipeline thread and read by both the main thread and the worker. |

### Risks

- **Self-referential loss.** The loss queue can refuse an entry. The pending totals in the
  sampler absorb it (R5, AC3); the queue is small and drained with every flush.
- **A stalled main thread** delays the sample, so a record's time can be later than the loss by
  more than a second. The record says "noticed at", and the manual says so.
- **Schema version bump.** A database written by this version reports version 6. An older
  version opening it must keep working; it ignores a table it does not know. Not checked: that
  the previous release does not refuse a higher `user_version`.
- **Reader recreation.** Reconfiguring a source mid-session recreates its reader and zeroes its
  counters. The sample treats a decrease as a reset, as the session-health sample does today.
- **Three sinks, one finding.** The finding must name the sink; a shared text with a
  placeholder keeps it one code with a per-sink entity.
- **Silent-breakage class:** a new `SELECT` over the loss table that assumes it exists fails on
  a read-only legacy archive. Every reader uses the probing helper.

### Tests

- AC1: `app/tests/tst_frame_consumer.cpp`.
- AC2, AC3: `app/tests/tst_sessions_export_worker.cpp`.
- AC4: `app/tests/tst_sessions_legacy_archive.cpp`.
- AC5, AC8: `tests/integration/test_session_loss_records.py` against a running app.
- AC6, AC7: the maintainer, in the running app.
- AC9: `scripts/documentation-verify.py` and `claim-verify.py`.
- AC10: `--headless --benchmark-hotpath --min-fps 256000`.
- AC11: `tests/integration/test_session_export.py`, `test_recording_fidelity.py`.

## Open Questions

Decided by the maintainer on 2026-12-28:

- A verification verdict does not mention loss records. A verdict is about whether the stored
  data reproduces; loss shows in the Historian detail, the report and the API.
- The block table gains no sum-of-squares column in this spec's schema change. A standard
  deviation for stored sessions is a separate spec.

Still open, with the default this spec takes:

- Should the replay progress bar draw loss records on the time axis? Default: no. The session
  explorer (spec 0147, R10) draws them; this spec only stores and totals them.

## Amendment 1 — found while implementing (2026-12-28), awaits re-confirmation

The code for this spec is in the tree. It was not compiled and not run: this machine has no
compile database and no compiler, and no application was running. What differs from the
approved text, which is why the status is back at `draft`:

- **Size.** About +1,370 net lines against the approved +864 (1.59 times). The estimate had no
  line for the ledger header (215 lines), and the tests are 630 lines against 340.
- **The session worker cannot be linked into a unit test.** AC2 and AC3 name
  `tst_sessions_export_worker.cpp`; that suite links QtCore only, and the exporter is an
  application link. The loss lane is therefore split so its logic is testable without the
  exporter: `LossLedger.h` (new, header-only) holds the counter-to-entry rule, the carry of a
  refused hand-off, the table DDL and the one INSERT, and `tst_session_losses.cpp` (new) runs
  that same SQL against an in-memory database and reads it back through the real reader. The
  worker's own drain loop (`ExportWorker::writeLosses`) is covered only by the integration test.
- **AC5 forces a different site.** The repository has no integration case for the stream-block
  forcing scenario of spec 0139, so `test_session_loss_records.py` forces the snapshot queue
  instead (a table with 4,000 registers overflows it on the first capture, with no timing
  dependence). The per-source attribution of `link-queue` and `stream-block` records is
  covered by the unit test, not by a recorded session.
- **A counter that falls.** Constraints said such a step "records nothing"; Risks said it is
  treated "as the session-health sample does today". Those disagree. The implementation
  follows the existing sample: the new total is what the recreated owner lost, and it is
  recorded. Nothing lost is hidden that way.
- **Files.** `core/Pipeline/IO/PipelineHost.*` needed no further change: spec 0142's
  `sourceActivity()` already returns the two per-source loss counters. `DatabaseManager.cpp`
  changed by one line. Outside the table: `core/Storage/CMakeLists.txt` (two lines) and
  `app/tests/CMakeLists.txt` (the new suite).
- **The clock ratchet does not see the new clock read.** A loss record is stamped on the main
  thread with the steady clock, as the Design says. The clock census counts the spelling
  `steady_clock::now`; this read, like the existing snapshot stamp beside it, is spelled
  through the `SteadyClock` alias, so the census still reports 16 reads. The read is real and
  is named here so it is not mistaken for a gate that was checked.
- **`queueOverruns` runs for the life of the recorder**, not per session; the session's loss
  records and the Problem Center finding both take a baseline when the file opens.

Not checked: whether the previous release refuses a database whose `user_version` is 6
(nothing in the current code reads the version to refuse a file); how often the recorder's
queue fills in practice (AC6).

**Open after the static review (2026-12-28).** Fixed there: the "recording is missing data"
finding kept the previous file's count after a disconnect; the recorders are now sampled
while the link is down, so a closed file drops its baseline. A reconnect inside one sample
period (1 s) still carries the old count. The report's loss sentences now compare against
`lossSiteName`. The clock census does not see the two new clock reads: they are spelled
through the `SteadyClock` alias its pattern does not match.
