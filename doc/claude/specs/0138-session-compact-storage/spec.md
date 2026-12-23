---
spec: 0138-session-compact-storage
title: Compact session storage (folded repeats and 32-bit dense samples)
status: in-progress  # draft -> approved -> in-progress -> done | shelved
created: 2026-12-22
author: Alex Spataru
---

# Spec 0138 — Compact session storage

> **Step 1 of 2 — what, why, and the design.** Everything above **Design** is readable without
> the codebase: no file paths, no class names, no signal wiring. Gate: do not start
> `/ss-implement` until a human marks this `approved`. It is the only gate.

## Problem / Motivation

A session recording of the APU test cell project costs 13 to 23 GB per 40-minute engine test, so
a 1 TB drive holds 40 to 70 tests. A recording made on 2026-12-22 (three sessions, 75 s, 420 MB)
was measured table by table. 71% of the file is the project's 925 slow datasets, which are fed
from data tables and published about 30 times a second: every publish writes one row per dataset
holding one sample, and each row carries the value, its pre-transform twin, both texts, a
timestamp and two index entries, about 146 bytes for 8 bytes of information. Only 4.5 to 4.9% of
those rows differ from the previous row of the same dataset, and 752 of the 925 datasets never
changed at all. The other 29% of the file is four 48 kHz audio channels stored as 64-bit floats,
although the capture device delivers 32-bit floats.

Nothing in the recording is wrong; it is the storage layout that repeats itself. The people who
feel it are the ones recording wide, slow projects next to a dense source, which is the shape of
every test-cell and data-acquisition project.

## Goals

- A project can ask the recorder to store repeated values compactly, and a 40-minute recording of
  the measured project's slow datasets drops from about 9.5 GB to about 1.3 GB.
- A project can ask the recorder to store dense samples as 32-bit floats, halving their size.
- A session recorded with either option replays, scrubs, reports, exports and verifies to the same
  values as the same data recorded without it (32-bit rounding of dense samples excepted).
- A project that does not turn either option on records exactly as it does today.

## Non-Goals

- **Dropping samples.** Every sample a session records today is still counted and still carries
  its exact timestamp. Recording a dataset "only when it changes" was considered and rejected
  (see Tradeoffs).
- **Storing each block's timestamps once** instead of in every row. It would save a further
  0.5 GB per test but changes seven reader queries; a follow-up if the size still matters.
- **Omitting pre-transform copies that equal the final value** (78% of the measured rows).
- **Compressing or folding dense (audio) samples**, merging dense blocks, or a sidecar audio file.
- **Converting existing sessions.** Old sessions stay as recorded and stay readable.
- **An API or assistant verb** for the two options. They are project properties edited in the
  Project Editor and saved in the project file, with one command-line override (R12).
- **Changing any other sink** (CSV, MDF4, MQTT, InfluxDB, the API stream).
- **Explaining the audio gaps** found in the same recording; that is being looked at separately.

## Requirements

1. **R1** — A project has two recording options, both off by default: "compact repeated values"
   and "store dense samples as 32-bit floats". They are saved with the project, undoable, and
   shown in the project's settings.
2. **R2** — With both options off, a recording is byte-for-byte what the previous version writes
   for the same input: the same rows, the same fingerprints, the same format stamp.
3. **R3** — With "compact repeated values" on, a slow (irregularly timed) dataset's consecutive
   samples are stored together, and a run in which the value, its pre-transform twin and both
   texts are all identical is stored once. Every sample keeps its count and its exact timestamp.
4. **R4** — With "store dense samples as 32-bit floats" on, a dense (uniformly timed, numeric)
   dataset's samples are stored as 32-bit floats. A block holding a finite value outside the
   32-bit range is stored at full width instead; nothing is ever turned into infinity.
5. **R5** — Replay, timeline scrubbing, session reports, session export and the session explorer
   read a compact session to the same per-sample values, timestamps, sample counts and
   statistics as the same data recorded with the options off. For R4 "the same" means the value
   rounded to 32-bit precision.
6. **R6** — Reproducibility verification and project regression work on a compact session and
   reach the verdict they would reach on the same data recorded with the options off.
7. **R7** — A session recorded by an earlier version opens, replays and verifies unchanged,
   including from read-only media.
8. **R8** — The options are read when a session starts. Changing one during a recording takes
   effect at the next session, and the session records which options it was made with.
9. **R9** — Playing a compact session costs no more per displayed frame than playing the same
   data recorded with the options off.
10. **R10** — A stored row whose declared layout does not match its contents is rejected as
    damaged, never decoded as a different layout.
11. **R11** — The manual states what each option does, what the 32-bit option loses, and that a
    compact session cannot be read by an earlier version or by a script that assumes 64-bit
    values.
12. **R12** — A command-line argument sets both options for the whole run and wins over whatever
    the project says, in either direction: it can force them on for a project that has them off
    and force them off for a project that has them on. Without the argument the project decides.
    A value the argument does not understand stops the start with one line on standard error.
13. **R13** — An option changed in the Project Editor applies to the next session whether or not
    the project was saved first.

## Acceptance Criteria

- [ ] **AC1** (R2) — A unit test records a fixed block sequence with both options off and
  compares every stored row and both fingerprints with values pinned from the current build.
- [ ] **AC2** (R3) — A unit test feeds blocks for a source with constant, changing and
  text-changing datasets and checks: one stored row per dataset per merged block, a constant
  dataset holds one value, sample counts and every timestamp are preserved exactly. A dataset
  that alternates between text and a number is never merged across the change, and every stored
  row's numeric flag equals the flag of each sample in it.
- [ ] **AC3** (R3, R5) — A unit test records the same input twice, options off and on, and walks
  both recordings sample by sample: values, pre-transform values, texts, timestamps and counts
  are bit-identical, the per-dataset minimum, maximum and finite count match, and the sum
  matches to within rounding (a merged row adds its samples in one pass).
- [ ] **AC4** (R4) — A unit test checks 32-bit round trips, the full-width fallback for an
  out-of-range value, and that NaN and infinity survive as themselves.
- [ ] **AC5** (R5, R9) — An integration test records a table-fed project with the option on,
  replays the session and compares the replayed values with the recorded ones; the maintainer
  confirms playback of a wide compact session is as smooth as before.
- [ ] **AC6** (R6) — The existing verification and regression integration tests pass on a session
  recorded with both options on.
- [ ] **AC7** (R7) — The frozen legacy-archive unit test still passes, with its fixtures opened
  read-only.
- [ ] **AC8** (R10) — Unit and fuzz tests feed truncated, over-long and wrongly tagged blobs for
  each layout and every one is rejected.
- [ ] **AC9** (Goals) — The integration test asserts the recorded bytes per slow sample fall
  below a threshold, and the maintainer records one engine test with both options on and reports
  the file size against a comparable test without them.
- [ ] **AC10** (R1, R8) — The maintainer toggles each option in the Project Editor, undoes it,
  saves, reloads, and sees the option honoured by the next session only.
- [ ] **AC11** (R11) — The manual pages describe the options and the command-line argument and
  pass the documentation checker.
- [ ] **AC12** (R12) — A unit test parses every accepted value of the argument and rejects the
  rest; a unit test records with the project options off and the override on, and with the
  project options on and the override set to plain, and checks the stored layout follows the
  override both times. The maintainer starts the app with the argument and a bad value and sees
  the error line and a non-zero exit code.
- [ ] **AC13** (R13) — The maintainer turns an option on in the Project Editor, connects without
  saving, and the new session is stamped compact; then turns it off, connects without saving,
  and the next session is stamped plain.

## Constraints & Invariants

- **The deciding constraint: a compact session must decode to the same samples.** Every reader
  goes through one row decoder; the new layouts are added there and nowhere else decodes a value.
- The acquisition pipeline is not touched. All new work runs on the recorder's own thread, and
  the 256 kHz gate must not move.
- Options off means no behaviour change at all (R2), so the feature can ship dark.
- Historian recording is a Pro feature; the new source files carry the commercial licence header.
  No licensing code changes.
- A legacy archive opened read-only is never migrated, so no reader may assume a column or table
  the archive was not written with.
- Source owns time: merged rows keep the timestamps the pipeline stamped. Nothing re-stamps.
- The session boundary contract holds: no sample is held back across a recorder drain, so closing
  a session never finds samples the recorder has not written.
- No new dependency.
- Files at their size limit must not grow past it (three touched files are within 80 lines of
  the 1500-line cap; see Risks).

## Premise Check

- **Question:** Do the slow datasets repeat often enough that folding repeats pays, and does
  halving the sample width halve the dense rows on disk? If most rows changed, or if row overhead
  rather than payload dominated the dense rows, the spec would not be worth its format change.
- **Measured:** On the 2026-12-22 recording, 4.5 to 4.9% of slow-dataset rows differ from the
  previous row of the same dataset (three sessions), and 752 of 925 datasets never change. A
  throwaway SQLite simulation with the real schema and indexes, fed the measured proportions,
  gives 9.29 GB per 40 minutes for today's layout (the real file extrapolates to about 9.7 GB),
  3.14 GB with rows merged per second, 1.27 GB with constant rows also folded, and 0.80 GB with
  timestamps additionally stored once per block. For dense rows the simulation gives 4.8 GB at
  64-bit and 2.4 GB at 32-bit. On 1.29 million recorded audio samples (one row in seven of
  session 1, values up to 43 g after the project's transform), 49% survive a 32-bit round trip
  exactly, the largest relative error is 5.96e-8 and the largest absolute error is 1.9e-6 g.
- **Verdict:** Proceed. The 75 s recording looks like a bench run; with an engine running more
  datasets will move, so the 1.27 GB figure is a floor to confirm with AC9, not a promise.

## Design

### Approach

The recorder's worker already drains its queue about once a second. Inside one drain, with the
first option on, consecutive irregular (frame-lane) blocks of the same source are merged into one
block of at most 64 samples, and each dataset's row is then encoded: a column whose samples are
all bit-identical is **folded** (one value, one text, the full timestamp array), anything else is
stored as today. With the second option on, a uniform (dense) numeric column is stored as
float32. A new nullable `blocks.encoding` column names the layout of each row, the fingerprint
covers it, and the one shared row decoder expands it back into the per-sample rows every reader
already consumes. Merging is stateless across drains, so nothing is pending at a session boundary
and the close path is untouched. Merge and encode live in a new pair of files because the worker's
translation unit is 7 lines from the size cap; moving the row encoding out of it makes it shrink.

Why this shape: rows of up to 64 samples already exist in the format (a fast frame source writes
them today), every block still has one row per dataset with the same sample count and timestamps,
and counts and report aggregates stay exact, so the readers that use SQL aggregates, the
block-identity timeline query and the exact-instant replay lookup all keep working unmodified.

### Affected files

| File | Change | ± lines |
|------|--------|---------|
| `core/Storage/Sessions/BlockCompactor.h` (new) | Merge and row-encode API: `StorageOptions`, `EncodedRow`, `BlockCompactor` | +110 |
| `core/Storage/Sessions/BlockCompactor.cpp` (new) | Per-source merge with timestamp rebasing, fold test, float32 narrowing, aggregates | +260 |
| `core/Storage/Sessions/StreamBlockCodec.h` | Encoding constants, float32 pack, encoding-aware value and text unpack, single-entry text read | +110 |
| `core/Storage/Sessions/BlockReader.h` | `blockColumns(db)` with the legacy probe, decode by encoding, `decodeBlockRowAt()` for one instant | +90 |
| `core/Storage/Sessions/BlockFingerprint.h` / `.cpp` | Encoding fed into the digest for non-plain rows only | +14 |
| `core/Storage/Sessions/Export.h` | Compactor member, latched options, `setStorageOverride()` | +16 |
| `core/Storage/Sessions/Export.cpp` | `processItems` routes through the compactor; `insertBlockRow` binds an `EncodedRow`; options latched in `createDatabase` (override first); per-session format stamp; the options' notify signal refreshes the snapshot | −18 |
| `core/Storage/Sessions/DatabaseManager/DatabaseSchema.h` / `.cpp` | `encoding` column in `createBlockTable`, additive `migrateBlocksTable` | +28 |
| `core/Storage/Sessions/DatabaseManager.h` | `kUserVersion` 5, compact capture-format constant 3 | +3 |
| `core/Storage/Sessions/Player/SessionDbReader.h` / `.cpp` | Dense fetch by encoding, cursor-row read through `decodeBlockRowAt()`, cached probe | +30 |
| `core/Storage/Sessions/DatabaseWorker.cpp` | Session export query uses `blockColumns(db)` | +3 |
| `core/Storage/Sessions/ReportData.cpp` | Two decode queries use `blockColumns(db)` | +4 |
| `core/Storage/Sessions/Verifier.cpp` | Integrity re-hash selects and feeds the encoding | +10 |
| `core/Storage/CMakeLists.txt` | Two new files | +2 |
| `app/src/Misc/CLI.h` / `.cpp` | `--session-storage` option, validation beside `--session-db`, the deployment warning list (`CLI.cpp` is at 1468 lines) | +24 |
| `doc/help/Command-Line-Interface.md`, `doc/help/Historian.md` | The argument's row and one sentence | +3 |
| `core/Core/DataModel/FrameKeys.h` | `Keys::SessionFoldRepeats`, `Keys::SessionFloat32Samples` | +2 |
| `core/Pipeline/DataModel/ProjectModel.h` / `.cpp` | Two properties sharing one notify signal, setters under `ProjectUndoScope`, reset on new project | +60 |
| `core/Pipeline/DataModel/Project/ProjectLoader.cpp` | Read both keys through one model helper, emit the signal | +2 |
| `core/Pipeline/DataModel/Project/ProjectPersistence.cpp` | Write each key only when true | +6 |
| `app/qml/ProjectEditor/Views/ProjectView.qml` | Two toggles with tooltips | +40 |
| `app/tests/tst_block_compactor.cpp` (new) | Merge, fold, float32 and aggregate rules without SQLite; the argument's parser | +275 |
| `app/tests/tst_stream_block_codec.cpp` | New layouts, rejection cases | +80 |
| `app/tests/tst_sessions_export_worker.cpp` | Options-off pin, off-versus-on sample walk, override wins both ways | +135 |
| `app/tests/fuzz/fuzz_block_codec.cpp` | New unpackers | +12 |
| `app/tests/CMakeLists.txt` | New unit test | +8 |
| `tests/integration/test_session_compact_storage.py` (new) | Record, replay, verify, bytes-per-sample | +140 |
| `doc/claude/architecture/export.md` | The `blocks` layout section | +25 |
| `doc/help/Session-Database.md`, `doc/help/Project-Editor.md` | The options, the schema column, the compatibility note | +40 |
| **Total** | code about 800 / tests about 650 / docs about 68 | about +1520 |

### Hotpath & threading impact

- **Touches the hotpath?** No. The pipeline thread's only contact with the recorder is the
  existing enqueue in `Sessions::Export::ingestBlock`, which does not change. Merging, folding
  and narrowing run on the recorder's worker thread, inside the transaction it already opens per
  drain. The worker writes 30 to 60 times fewer rows per second for a slow source, so its
  backlog shrinks. No `--benchmark-hotpath` delta is expected; the maintainer runs the gate once
  to confirm.
- **New cross-thread signal/slot?** No. The options are read from the project snapshot the worker
  already receives under its existing mutex, once, when it creates the session.
- **New input to a cached hotpath flag?** No.
- **Timestamp ownership** — A merged block's `t0` is its first constituent's `t0`; every later
  sample's offset is its own block's `t0` minus that, plus its own offset. Integer arithmetic on
  values the pipeline stamped; nothing reads a clock.

### Data model, API and UI

- **Project file:** two boolean keys, `sessionFoldRepeats` and `sessionFloat32Samples`, absent
  when false so no existing project file, example or test baseline changes. No project schema
  bump: an older build ignores unknown keys and records uncompacted.
- **Session schema:** `blocks.encoding INTEGER`, nullable. NULL or 0 is today's layout. 1 is
  folded: `values_blob` holds one float64, `raw_values` one float64 when the column carries a raw
  twin, `texts` and `raw_texts` one length-prefixed entry each, `times` the full array, `frames`
  the real sample count, and the aggregate columns are computed over all samples as today. 2 is
  float32: `values_blob` holds `frames` little-endian float32 values and the aggregates are
  computed from the narrowed values, so the archive agrees with itself. `PRAGMA user_version`
  becomes 5 through one additive `ALTER TABLE`.
- **Fold rule:** irregular block, at least 2 samples, every value bit-identical (compared as
  bits, so NaN equals NaN and −0 differs from +0), and the same for the raw twin, the text, the
  raw text and the numeric flag.
- **Float32 rule:** uniform block, no text, no raw twin, every finite value within the float32
  range; otherwise the row stays plain.
- **Merge rule:** an irregular block joins its source's open merged block when the structure
  generation, the column identities and the text/raw flags match, the total stays within 64
  samples, and every column's numeric flag in the incoming block equals that column's flag in
  the open block; otherwise the open block is written and a new one starts. The stored
  `is_numeric` is one flag per row and the reports, the session export and replay apply it to
  every sample of the row, so a merged row must never mix numeric and text samples (pre-mortem,
  lens 3). A block that mixes them by itself is never merged and is written as it is today. A
  block whose first sample is earlier than the open block's last sample is not merged either:
  every reader assumes a row's offsets are non-negative and its last sample is its latest
  (pre-mortem, refuter). Dense blocks pass through
  in place. Every open block is written before the drain's transaction commits.
- **Format stamp:** a session recorded with either option on is stamped capture format 3; with
  both off it stays 2.
- **Legacy probe:** a reader asks once per connection whether `blocks` has the column and selects
  a literal 0 in its place when it does not.
- **UI:** two toggles in the Project Editor's project view, beside "Change-Driven Transforms",
  each with a tooltip; the float32 tooltip states the precision.
- **Snapshot refresh:** the recorder reads the options from its project snapshot, which is
  refreshed only on a fixed list of project signals. The options' notify signal joins that list
  in `Sessions::Export`'s wiring; without it a toggle flipped and not saved is ignored by the
  next session, and float32 turned off would still be recorded narrow (pre-mortem, lens 1).
- **Command line:** `--session-storage <list>` (Pro), where the list is `plain` or any of
  `fold` and `float32` separated by commas. `parseStorageOptions()` lives beside
  `StorageOptions` so it is unit-tested without the CLI; `CLI` validates the value where it
  validates `--session-db`, prints the error and exits non-zero on a bad one, and hands the
  result to `Sessions::setStorageOverride()` (a free function beside the compactor; see the
  Implementation Record). The worker latches the override, when one is set,
  instead of the project's values. Under `--deployment` the argument is ignored with the same
  warning as the other export flags: a sealed package decides its own recording.
- **No API change.**

### Tradeoffs

| Decision | Options | Chosen + why |
|----------|---------|--------------|
| How repeats are stored | Drop unchanged rows with a heartbeat; merge and fold; merge only; fold plus a per-block times table | **Merge and fold** (maintainer's pick, 2026-12-22). Dropping rows breaks the one-row-per-dataset-per-block assumption the timeline query and the exact-instant replay lookup rest on, and turns report averages into change-weighted ones. Merge only leaves 3.1 GB. The times table saves a further 0.5 GB at the cost of seven reader queries and is left as a follow-up. |
| Where the layout is recorded | Inferred from blob length; a tag byte inside the blob; an explicit column | **Explicit column.** Length inference would decode a truncated float64 blob as float32, which breaks R10. |
| Merge scope | Across drains with pending state; within one drain | **Within one drain.** No pending samples at a session boundary or after a crash, at no cost in size, since a drain is already about one second. |
| Merge cap | 64 samples; larger | **64**, the frame lane's existing cap, so no reader meets a frame-lane row larger than it can meet today. |
| Float32 aggregates | From the original doubles; from the narrowed values | **Narrowed**, so a report and a decode of the same row agree. |
| Float32 when lossy | Only when every value round-trips exactly; always when the option is on | **Always.** Transformed audio is not float32-exact, so the lossless-only rule would never fire on the project that motivated this. The loss is stated in the UI and the manual. |
| Defaults | Off; on | **Off.** Older versions and user scripts cannot read the new rows. |
| Option granularity | Per project; per source | **Per project**, as requested. |
| Command-line override | Force on only; one argument naming the full set; one argument per option | **One argument naming the full set** (maintainer's request, 2026-12-22), so a launcher states the layout it wants in one place and `plain` can also force a project's options off. |
| Override inside a deployment package | Honoured; ignored with a warning | **Ignored with a warning**, like `--session-db` and the export flags: the package is the sealed decision. |

### Risks

- **Replay cost per frame.** The cursor-row read selects every row covering an instant and today
  decodes each one whole. With 30 to 60 samples per row and 925 datasets that would be over a
  million sample decodes per second of playback. `decodeBlockRowAt()` decodes only the sample at
  the requested instant; a folded row is constant-time. R9 and AC5 exist for this.
- **Read-only legacy archives.** A query naming `encoding` fails on an archive that was never
  migrated. The probe covers it, and AC7 pins it with the frozen fixtures.
- **Files at the size cap.** `Export.cpp` is at 1493 lines and must shrink; `ProjectLoader.cpp`
  is at 1498 and this design adds exactly 2; `ProjectModel.h` is at 1459 and gains about 20.
  `code-verify` fails the build past 1500, so an overrun is loud, not silent.
- **Digest drift.** A plain row must hash exactly as today or every existing session would read
  as tampered. The encoding is fed into the digest only for non-plain rows; AC1 pins it.
- **Regression mode with differing options.** The candidate project may have the float32 option
  set differently from the archived one. The child replays the frame lane only, which the
  float32 option never touches, so no value drift follows; to be confirmed during implementation.
- **Text identity.** Folding compares the display text as well as the number, so a dataset whose
  text changes while its value does not is not folded. Cheap to get wrong, covered by AC2.
- **Numeric flag per row.** A dataset that reads text on some ticks and a number on others would
  have its numbers dropped from report statistics if a merged row carried both. The merge rule
  splits at every flag change; a source with such a dataset merges less and is never larger
  than today. Covered by AC2.
- **External scripts.** Anyone decoding `values_blob` as `frames` float64 values breaks on a
  compact session. Mitigated by default-off and the manual (R11).
- **The premise is from 75 seconds of data.** AC9 measures a real test.

### Tests

- AC1, AC3: `app/tests/tst_sessions_export_worker.cpp`.
- AC2, AC4: `app/tests/tst_block_compactor.cpp`.
- AC4, AC8: `app/tests/tst_stream_block_codec.cpp`, `app/tests/fuzz/fuzz_block_codec.cpp`.
- AC5, AC6, AC9: `tests/integration/test_session_compact_storage.py` plus the existing
  `test_session_verification.py`, `test_session_regression.py` and
  `test_export_replay_fidelity.py`, run by the maintainer against a live app.
- AC7: `app/tests/tst_sessions_legacy_archive.cpp`, unchanged.
- AC10, AC13: maintainer walk in the running app.
- AC12: `app/tests/tst_block_compactor.cpp` (parser), `app/tests/tst_sessions_export_worker.cpp`
  (override), and the maintainer's start with a bad value.
- AC11: `scripts/documentation-verify.py` on the two manual pages.
- The maintainer runs `--benchmark-hotpath` once to confirm no delta.

## Implementation Record (2026-12-22)

What was built against this spec, where it differs, and what is not yet proven. Nothing below
has been compiled: the build tree holds no compile database, so `scripts/syntax-check.py`
skips every file and only the structural linter and the pinned formatter have run.

- **Size.** Net +2969 lines against the approved +1520 (1.95 times, after the review fixes
  below): code about 1300 (approved 800), tests about 1610 (approved 650), docs about 59
  (approved 68). The overrun is `BlockCompactor.cpp` at 563 lines against 260 (every merge precondition is its own function
  with its own brief, and the override plus option resolution moved here from `Export.cpp`),
  `StreamBlockCodec.h` at +200 against +110 (the single-sample readers for values and text),
  `BlockReader.h` at +155 against +90, `tst_block_compactor.cpp` at 723 against 275 and the
  integration test at 527 against 140. The size rule sent the spec back to `draft`; the
  maintainer accepted the diff at this size on 2026-12-22. It stays `in-progress` until a
  build has run the checks below.
- **AC1 and AC3 are checked at the encoder, not through a database.** `Sessions::ExportWorker`
  links the whole application, so no unit test can drive it. `tst_block_compactor` records the
  same frames plain and compact through `BlockCompactor::compact()` and `encodeBlockRow()` and
  compares the decoded samples; `tst_sessions_export_worker` rebuilds the pre-0138 digest field
  by field. The database-level half (every row plain and capture format 2 with the options off)
  is in `tests/integration/test_session_compact_storage.py`.
- **AC12's recorder half is checked at `resolveStorageOptions()`**, for the same reason: the unit
  test covers the override winning in both directions over the project keys, not a recorded
  file.
- **The override lives beside the compactor**, as `Sessions::setStorageOverride()` and
  `Sessions::resolveStorageOptions()` in `BlockCompactor.h/.cpp`, not as a static on
  `Sessions::Export`: `Export.cpp` sits at 1499 lines of its 1500 cap, and the command line
  then needs no reach into the exporter before its place in the module order.
- **The snapshot wiring moved into `Export::wireProjectSnapshot()`**: adding the new signal took
  `setupExternalConnections()` past the 100-line function cap.
- **`doc/help/Session-Database.md` is a three-line redirect to `Historian.md`**, so the schema
  column, the options and the compatibility note went into `Historian.md` ("Compact storage"
  and the `blocks` table), with a pointer from `Project-Editor.md`.
- **The toggles are hidden in a build without the Historian** (`visible: Cpp_CommercialBuild`),
  the way the other Pro-only controls are. This answers the second open question unless the
  maintainer prefers them shown disabled.
- **The integration test has never run.** Its replay case assumes the session player shows a
  frame on the dashboard after `sessions.replay` without a play command; if it does not, that
  one assertion needs a play step.
- **Static review (five blind readers, none with a compiler).** No compile, link, ownership or
  threading defect was found by reading. Fixed from it: the layout cell is read at full width
  through `blockEncodingFromCell()`, so a value past the known set, one that would wrap onto it
  as 32 bits, or a non-integer cell is refused instead of reading as plain (R10); the
  single-sample replay read falls back to the whole-row decode above 256 samples, so a crafted
  row with millions of samples at one instant stays linear; a failed column probe is logged;
  `encodeBlockRow()` asserts every array it reads, through the predicate `mergeable()` uses;
  the merged block is built with `clone_block_trimmed()` and reserved to the cap once; a
  `static_assert` in `Export.cpp` ties the merge cap to the frame lane's; `StorageOptions`'
  predicate is `isCompact()`; the fuzz target takes frames, layout and index from separate
  bytes; one test line that could not fail is gone.
- **Raised by the review and not changed.** A reader that meets a refused row skips it and
  reports success with those samples missing; only the verifier's cursor records damage, and
  no reader compares `capture_format` with what it knows. That is the behaviour the readers
  already had for a damaged row, and changing it is outside this spec. `writeBlocks()` still
  packs an irregular block's times without checking the array's length, as it did before; no
  producer emits such a block. The folded branch of the whole-row decoders allocates a
  one-element vector per blob. The long-row fallback of `decodeBlockRowAt()` has no test: it
  needs a database, and no unit test of the readers was in this spec's file list.
- **`sanitize-commit.py` ran** once the tree held only this spec's files; it regenerated
  `app/rcc/ai/search_index.json` from the changed manual pages and found no formatting drift.

## Open Questions

- **AC5's replay half has no automated check.** The integration test replayed the compact
  session through `sessions.replay`, and no API command closes the session player, so the
  first CI run left the app in playback and 39 later tests failed for want of live frames. The
  replay step was removed; the test still verifies the session as reproduced. Either a
  command that closes the player is added, or playback of a compact session stays a manual
  check.
- Does this ship in 4.3.0, whose scope is fixed by spec 0136, or after it?
- Should the toggles be hidden in a build without the Historian, or shown disabled?
- **Verification under a differing override (found in review, not fixed).** The verifier
  re-records a session with the project stored in the archive and compares samples bit for
  bit, and the recorder takes its layout from `--session-storage` before the project. A dense
  source the verifier can regenerate from raw bytes then compares 32-bit samples with 64-bit
  ones whenever the run that verifies was started with a different 32-bit setting from the run
  that recorded, and reports a divergence that is not one. Folding is lossless and the frame
  lane is never narrowed, so only such dense sources are exposed. Proposed fix: the
  regeneration follows the archive (32-bit when the session holds a 32-bit row) and ignores
  the process override. Unchecked: whether a regenerable dense source reaches that comparison.
