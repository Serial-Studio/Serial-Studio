---
spec: 0147-session-explorer
title: See a whole recorded session, and compare two
status: draft           # draft -> approved -> in-progress -> done | shelved
created: 2026-12-28
author: Alex Spataru
---

# Spec 0147 — See a whole recorded session, and compare two

> **Step 1 of 2 — what, why, and the design.** Everything above **Design** is readable without
> the codebase: no file paths, no class names, no signal wiring. Gate: do not start
> `/ss-implement` until a human marks this `approved`. It is the only gate.

## Problem / Motivation

A recorded session can be replayed, exported to CSV, or printed as a report. None of those
shows the run. A replay feeds the dashboard as if the device were live, so the operator sees a
sliding window and has to scrub to find the part that matters; the widest a plot can show is
its time range. The report has a chart per dataset, on paper, with no zoom. To look at an hour
of data as one trace and zoom into ten milliseconds of it, the operator exports a CSV and
opens another program.

The same holds for the most common question after a second test: what changed against the
first. The Historian can compare a session's stored project with the current one, and a
session's data with its own fingerprint. It cannot put two runs on one axis.

The storage already carries what a whole-run view needs. Every stored block has its minimum,
maximum, sum and count beside the samples, written at record time and used so far only by the
report.

## Goals

- Open a recorded session and see chosen datasets over the whole run on one time axis.
- Zoom from the whole run down to individual samples, and pan, without waiting.
- Read values and statistics between two cursors.
- Put a second session of the same database on the same axis, shifted so the two line up, and
  see the difference.
- A short spike is visible at every zoom level.

## Non-Goals

- No view of a session that is still recording.
- No sessions from two different database files, and no CSV or MDF4 files, in one view.
- No editing of data, and no derived channels beyond the difference of two runs.
- No spectrum, histogram or XY view; time plots only.
- No text datasets on the plot. They stay in the replay and the CSV export.
- No standard deviation in the cursor statistics; the storage holds no sum of squares (Open
  Questions).
- No change to the live dashboard, to plot rings, or to anything on the acquisition path.
- No change to the session file. This spec adds no table, column or index.
- No export of the view as an image or of a cursor range as CSV in this version.

## Requirements

1. **R1 — Open.** From a completed session in the Historian, an *Explore* command opens a view
   of that session. The command is disabled for the recording session.
2. **R2 — Choose datasets.** The view lists the session's numeric datasets grouped as the
   project grouped them, and the operator shows or hides each. At most 16 are shown at once.
   The choice is remembered per database.
3. **R3 — Whole run.** On opening, the time axis spans the session from its first to its last
   sample, and each shown dataset is drawn across it.
4. **R4 — Nothing hidden.** At any zoom, each horizontal pixel of a trace shows the range
   between the smallest and largest sample that fall in it. A single-sample spike is drawn at
   every zoom level.
5. **R5 — Zoom to samples.** Zooming in far enough draws the individual samples at their
   recorded times.
6. **R6 — Responsiveness.** For a one-hour session at 1 kHz, the whole run of one dataset is
   on screen within one second of being chosen, and a zoom or pan that stays above block
   resolution redraws within one display refresh, without reading the file.
7. **R7 — Axes.** Time is shown from the session start, with wall-clock time available.
   Datasets with the same unit share a value axis; the operator can give a dataset its own.
8. **R8 — Cursors.** Two cursors can be placed. For each shown dataset the view states the
   value at each cursor, the difference, the time between them, and the minimum, maximum and
   mean of the samples between them. Minimum, maximum and mean are exact, not estimated from
   what is drawn.
9. **R9 — Gaps.** A stretch with no samples is drawn as a gap, not as a line joining its two
   sides.
10. **R10 — Marks and losses.** When the session has marks (spec 0146) or loss records (spec
    0144), they are drawn on the time axis and a cursor can snap to a mark. A session without
    them, or a database that predates them, shows none.
11. **R11 — Compare.** A *Compare With* command adds a second completed session from the same
    database. Its datasets are paired with the first session's by identity, falling back to
    name and unit, and each pair is drawn in the same colour, the second dashed.
12. **R12 — Alignment.** The second session can be aligned by start (both begin at zero), by a
    mark chosen in each session, or by a typed offset in seconds; dragging adjusts the offset.
    The offset in force is shown.
13. **R13 — Difference.** For a chosen pair, the view can draw the first minus the second, and
    the cursor statistics state the difference of the two means over the cursor range.
14. **R14 — API.** A command returns, for one session, dataset, time range and number of
    columns, the minimum, maximum, mean and sample count per column, so a test or a script can
    read what the view draws.
15. **R15 — Old files.** Sessions stored in the pre-block format open in the view. If that
    cannot be done within R6, the view says the session must be opened with the replay.
16. **R16 — Pro.** The view is part of the Historian and available wherever it is.

## Acceptance Criteria

- [ ] **AC1 (R4)** — Unit: a session with one sample of 100 among 3.6 million samples near
  zero is reduced to 1,920 columns over the whole run; exactly one column has a maximum of
  100, at the right time.
- [ ] **AC2 (R5, R8)** — Unit: column reduction and cursor statistics over a generated session
  whose blocks include an irregular one, a fixed-rate one and a folded (compact) one match a
  brute-force pass over every decoded sample: minimum, maximum and count exactly, mean to
  1e-9 relative.
- [ ] **AC3 (R8)** — Unit: cursors that fall inside a block give statistics that include only
  the samples between them, not the whole block.
- [ ] **AC4 (R9)** — Unit: a 30 s hole in the data yields columns with a zero count, and the
  series built from them has a break there.
- [ ] **AC5 (R6)** — Unit, timed: the summary of one dataset of a generated one-hour, 1 kHz
  session loads in under one second on the test machine, and 1,000 successive reductions to
  1,920 columns at random zoom levels above block resolution average under 2 ms.
- [ ] **AC6 (R14)** — Integration: a session recorded from a simulated ramp returns columns
  through the API whose minima and maxima are monotonic and whose counts sum to the session's
  sample count.
- [ ] **AC7 (R11, R12, R13)** — Unit: two generated sessions holding the same signal, the
  second starting 2.5 s later in its own time, aligned by a mark placed at the same event in
  each, give a difference trace of zero within rounding.
- [ ] **AC8 (R1, R2, R3, R7)** — Maintainer observation: opening a real session shows the
  whole run; hiding and showing datasets works; two datasets with one unit share an axis.
- [ ] **AC9 (R5, R6)** — Maintainer observation: zooming from the whole run to single samples
  on a one-hour session is continuous, with no visible stall.
- [ ] **AC10 (R10)** — Maintainer observation, once specs 0144 and 0146 have landed: marks and
  loss records appear on the axis; an older database shows the view without them.
- [ ] **AC11 (R15)** — Unit: the frozen legacy archives either produce columns or return the
  stated refusal; neither crashes nor returns empty columns without saying so.
- [ ] **AC12 (constraint)** — `--benchmark-hotpath --min-fps 256000` passes; no file under the
  acquisition pipeline is changed.

## Constraints & Invariants

- **Deciding constraint:** the overview is drawn from the per-block summaries already in the
  file. The sample blobs are read only for the part of the axis that is zoomed past block
  resolution, and only for that part. No schema change.
- The view never writes to the database and opens it read-only on its own connection, on a
  worker thread. The interface thread never runs a query.
- A session that is recording is refused, by the guard the Historian already has.
- Reading a session's data outward is classified for sealed deployments in the same change as
  the new API command.
- Every reader of blocks keeps working on a read-only legacy archive: it probes, never
  assumes a column or table.
- A result that arrives for a view the operator has already left is dropped.
- The live plot path, its rings and its downsampler are not touched; the explorer has its own
  reduction over stored summaries.

## Premise Check

- **Question:** can a whole session be drawn from the stored per-block summaries fast enough
  to pan and zoom from memory, without adding anything to the file? If loading one dataset's
  summary took many seconds, the design would need a new index or a second, coarser table.
- **Measured:** a throwaway script in the scratchpad built a session with the real block
  table and both of its indexes: one hour at 1 kHz, 8 datasets, 64-sample irregular blocks
  with values, raw values and times stored as blobs. 56,250 block rows per dataset, 945 MB.
  With a warm file cache and a read-only connection, best of three:
  reading the summary columns of one dataset over the whole hour, 254 ms; letting SQL reduce
  them to 1,920 columns, 204 ms; decoding the blobs of a 2 s window, 86 ms for 32 rows when
  the query bounded the block start on one side only, because it then scans half the dataset's
  index. With a covering index holding the summary columns (built in 1.1 s, file 2.5% larger)
  the summary read took 58 ms and the SQL reduction 28 ms.
- **Verdict:** the premise holds without the index: about a quarter of a second per dataset
  per hour, once, then everything above block resolution is arithmetic on about 56,000 rows
  in memory. The measurement also fixed a design rule: a window query bounds the block start
  on both sides. Not measured: a cold file cache, the cost through Qt's SQL layer in place of
  the script's, sessions from a stream source (4,096-sample blocks, so fewer and larger
  rows), and sessions much longer than an hour.

## Design

### Approach

Two milestones: **M1** is the single-session view (R1 to R10, R14 to R16), **M2** adds
comparison (R11 to R13).

A loader in the Storage library reads, for one session and dataset, the block summaries
`(t0_ns, t_end_ns, min_value, max_value, sum_value, finite_count)` in time order into one
contiguous array. A pure function reduces that array to N columns for a time range: a binary
search finds the first block, then one pass folds blocks into columns. When the range is
narrow enough that a column holds less than one block, the loader decodes the blobs of the
blocks that intersect the range, through the existing block cursor, with the block start
bounded on both sides, and the same reduction runs over samples. Cursor statistics use
summaries for blocks wholly inside the range and decoded samples for the two edge blocks.
The loader runs on a worker thread with its own read-only connection; each request carries a
generation number and stale results are dropped.

A model in the Ui library owns the view state (shown datasets, range, cursors, the second
session and its offset), asks the worker, and writes each trace into a line series as
alternating minimum and maximum points per column, which the existing curve item draws. The
QML view reuses the plot widget for axes, zoom, pan and cursors.

Candidates considered:

- **Summaries in memory** (chosen): above.
- **Covering index**: add an index holding the summary columns. Four times faster to load,
  and it adds 2.5% to every recording and a write on every block insert to speed up a view
  most sessions never open.
- **Replay into the plot rings**: feed the session through the player into a hidden dashboard
  with a very long time range. Reuses everything, and it is capped by the ring ceiling, takes
  as long as decoding every sample, and cannot hold two sessions.
- **Overview only**: M1 without cursors' statistics and without M2. About a third of the
  size; drops R8's statistics and R11 to R13.

### Affected files

| File | Change | ± lines |
|------|--------|---------|
| `core/Storage/Sessions/SessionOverview.h` / `.cpp` (new) | summary row, `loadSummary()`, the pure `reduceToColumns()`, `rangeStatistics()`, window decode through `ReadingCursor` | +420 |
| `core/Storage/Sessions/SessionOverviewWorker.h` / `.cpp` (new) | the worker object: its connection, request and result types, generation check | +210 |
| `core/Storage/Sessions/BlockReader.h` | a both-sides-bounded window query for one dataset | +30 |
| `core/Ui/UI/Widgets/SessionExplorer.h` / `.cpp` (new) | the view model for QML: datasets, range, cursors, series filling, statistics rows; M2: second session, pairing, offset, difference | +520 |
| `app/src/Misc/ModuleManager.cpp` | register the QML type | +2 |
| `core/Storage/Sessions/DatabaseManager.h` / `.cpp` | `exploreSelectedSession()` and the dataset list for the view | +40 |
| `core/Api/API/Handlers/SessionsHandler.cpp` | `sessions.getOverview` | +80 |
| `core/Api/API/CommandCapabilities.cpp`, `CommandSafetyTable.cpp`, `SealedPolicy.cpp` | one row each for the new command | +3 |
| `app/qml/DatabaseExplorer/SessionExplorer.qml` (new) | the window: dataset list, plot, cursor table | +340 |
| `app/qml/DatabaseExplorer/SessionExplorerTraces.qml` (new) | the plot area: series, axes, marks and loss ticks | +220 |
| `app/qml/DatabaseExplorer/CompareSessionDialog.qml` (new, M2) | pick the second session and the alignment | +140 |
| `app/qml/DatabaseExplorer/DatabaseCommandBindings.qml`, `app/CMakeLists.txt` | bind the two commands; list the new QML files | +25 |
| `app/rcc/commands/database.json`, `layouts/database-detail-toolbar.json` | `db.explore`, `db.compareSession` | +30 |
| `app/tests/tst_session_overview.cpp` (new), `tst_sessions_legacy_archive.cpp`, `app/tests/CMakeLists.txt` | AC1 to AC5, AC7, AC11 | +420 |
| `tests/integration/test_session_overview.py` (new) | AC6 | +90 |
| `doc/help/Historian.md`, `API-Reference.md`, `Toolbar-Reference.md` | the view, the command, the buttons | +70 |
| `doc/claude/architecture/export.md` | the overview reader and its rules | +16 |
| `doc/claude/TODO.md` | two icons to draw | +3 |
| **Total** | code 2060 / tests 510 / docs 89 | **+2659** |

M1 is about 1,900 of those lines, M2 about 750. `app/rcc/api/api-schema.json` gains the
command and can only be written by a built binary.

### Hotpath & threading impact

- **Touches the hotpath?** No. Nothing under the acquisition pipeline, the dashboard's frame
  draw or the live plot rings is edited. Benchmark plan: AC12.
- **New cross-thread signal/slot?** Yes, two, both at request rate: the model posts a request
  to the overview worker and the worker posts the result back, queued. Neither is on or near
  the frame path, and the worker thread is new and owned by the model.
- **New input to a cached hotpath flag?** No.
- **Timestamp ownership** — unchanged. The view reads stored times and stamps nothing. The
  alignment offset is a display shift and is never written.

### Data model, API and UI

- No project key, no session schema change. The shown-dataset choice is stored in the
  application settings per database path.
- `sessions.getOverview { sessionId, uniqueId, fromNs?, toNs?, columns }` returns
  `{ fromNs, toNs, columns: [{ tNs, min, max, mean, count }] }`, `columns` capped at 4,096.
  Proposed classification: Safe tier, no capability; in sealed deployments, the same rule as
  `sessions.get`. **Failure mode named for the classification change:** this command returns
  recorded data outward, so a sealed deployment that must not release data has to refuse it;
  giving it a looser rule than the existing session reads would open a path around the seal.
- Commands `db.explore` (*Explore*) and `db.compareSession` (*Compare With*) in the session
  detail toolbar, disabled for the recording session and when no session is selected.
- The view is a separate window, like the report dialogs, so the Historian list stays usable.

### Tradeoffs

| Decision | Options | Chosen + why |
|----------|---------|--------------|
| Source of the overview | stored summaries / decode everything / new coarse table | Summaries: they exist, the measurement says they are fast enough, and nothing is added to the file. |
| Index | none / covering | None: a quarter of a second once per dataset does not justify a cost on every recording. |
| Where reduction runs | in memory / in SQL per view change | In memory: a pan must not wait on a query. SQL is the fallback for a session too long to hold (Risks). |
| Trace drawing | min and max points on one line / a filled band | One line of alternating points: it is what the curve item draws today and it shows a spike as a vertical stroke. |
| Second session | same database only / any file | Same database: the pairing by identity is only meaningful under one project, and one connection serves both. |
| Difference | of column means / sample by sample | Column means: the two runs do not share sample times, and resampling invents data. |
| Mark alignment | requires spec 0146 / own mechanism | Uses 0146 when present; without it, start and typed offset still work. |
| Window | separate / a page inside the Historian | Separate: the operator keeps the list open to pick the second session. |

### Risks

- **Very long sessions.** A dataset's summary is about 48 bytes per block: 2.7 MB per hour at
  1 kHz with 64-sample blocks, so 16 datasets over 24 hours is about 1 GB. Above a budget
  (proposed: 2 million blocks per dataset) the loader asks SQL for a fixed number of
  pre-reduced columns and queries again on zoom, which the measurement puts at about 200 ms
  per query. That path makes R6's "without reading the file" false for such sessions, and the
  view says so.
- **Static series through the curve item.** The curve item takes a line series as its source,
  and the design assumes a series filled by the model draws like one filled by the dashboard.
  Read from the header, not run.
- **Plot widget reuse.** The plot widget was built for dashboard windows. If it assumes a
  dashboard model in places not seen while reading, the traces file grows or the widget needs
  a small seam, which would then be named before it is made.
- **Folded rows.** A compact row stands for many equal samples; reduction must weight it by
  its count, and the edge decode must expand it (AC2).
- **Mean across a gap or a rate change.** The mean is of samples, not of time. The cursor
  table labels it as such.
- **Pairing by name.** Two datasets with the same title and unit in different groups pair
  wrongly on the fallback; identity is tried first and the pairing is shown and editable.
- **Composition root size.** The root's file is over the translation-unit cap; the type
  registration adds two lines to it. If the census refuses, the registration moves beside
  the other Historian types.
- **Silent-breakage class:** a window query with one-sided bounds works and is slow; nothing
  fails. The both-sides query lives in one helper and the timed unit (AC5) covers it.

### Tests

- AC1 to AC5, AC7: `app/tests/tst_session_overview.cpp`, on sessions generated in the test.
- AC11: `app/tests/tst_sessions_legacy_archive.cpp`.
- AC6: `tests/integration/test_session_overview.py` against a running app.
- AC8 to AC10: the maintainer.
- AC12: `--headless --benchmark-hotpath --min-fps 256000`.

## Open Questions

Decided by the maintainer on 2026-12-28:

- M1 lands first and M2 after it, as two changes under this one spec. M2's mark alignment
  waits on spec 0146.
- No standard deviation here. A sum of squares in the block table is a separate spec, since
  it changes what every recording writes. A search pass reported that the report's standard
  deviation is zero for sessions in the block format for the same reason; that was not
  re-verified here.
- `sessions.getOverview` follows the sealed-deployment rule of `sessions.get`, with no rule of
  its own.

Still open, with the default this spec takes:

- Is 16 shown datasets the right cap? Default: yes for the first version.
- Should the view be reachable from the replay (jump from a cursor to the replay at that
  time)? Default: not in this spec; a follow-up that reuses the seek spec 0146 adds.

## Amendment 1 — found while implementing (2026-12-28), awaits re-confirmation

Both milestones are written. Nothing was compiled or run: the authoring machine has no
compiler and no compile database, so `syntax-check.py` skipped. What was run: the structural
linter, the formatter, the layer, singleton, translation-unit and registry checks, `qmllint`
for syntax, and a scratchpad script that replays the reduction, the range statistics, the
hole rule and the spike case against a brute-force pass. Where the code left the approved
design:

1. **What "exact" covers (AC2).** A column above block resolution holds whole blocks: each
   block's samples are counted in the column where the block starts, and a block longer than a
   column draws its range in every column it crosses. Counts, minima and maxima are conserved
   over any range, but a column's own count is not the count of the samples whose time falls
   in it. Per-column equality with a brute-force pass holds past block resolution, and the
   cursor statistics are exact at every zoom. The unit suite checks both, plus conservation
   above block resolution.
2. **The difference (R13, AC7)** is exact past block resolution and, above it, the difference
   of the block means attributed to each column. AC7 is pinned past block resolution. The
   manual says so.
3. **The second session is drawn fainter, not dashed (R11).** The curve item has no dash
   pattern, and breaking the polyline to imitate one would hide samples, which R4 forbids.
4. **A hole is measured against the sample spacing beside it**, not against one figure for
   the dataset: more than eight times the longer of the two neighbouring steps. The first
   version, eight times the dataset's mean spacing, cut a dataset in two wherever its rate
   changed.
5. **The explorer drives the plot's time range itself.** The plot widget's wheel zoom stops
   at 100 times and zooms both axes, which cannot reach single samples in an hour of data.
   The wheel zooms time only, Shift or a sideways scroll pans, and a scroll bar shows the part
   of the run on screen. Dragging the plot does not pan. Value ranges stay those of the whole
   run; there is no value zoom.
6. **R12's drag** is a strip above the plot, not a drag on the traces, so it cannot be
   confused with placing a cursor.
7. **R7's wall-clock time** is the session's start time in the window header. The axis and
   the cursors read seconds from the start only.
8. **R15: pre-block sessions are refused** with the stated message, for the reason the Risks
   section gave. AC11 pins the refusal.
9. **A long dataset is thinned, never refused:** above 500,000 blocks, neighbouring summaries
   are merged while loading, exactly and never across a pause.
10. **`sessions.getOverview` is denied in a sealed process**, which is what "the rule of
    `sessions.get`" turned out to mean: the whole namespace is in the denied list. Safe tier,
    no capability. It reads the file on the GUI thread over its own read-only connection,
    4,096 columns at most, and refuses the session being recorded.
11. **The view model is registered from `main.cpp`**, not `ModuleManager.cpp`: that file is
    over the translation-unit cap and the ratchet sits exactly at its baseline.
12. **`DatabaseManager` is unchanged.** The window takes the file path and the session id
    from the properties the Historian already exposes, and the live-session guard is in the
    command binding and in the API handler.
13. **The dataset list is its own file** (`SessionExplorerTraces.qml` holds the list, not the
    plot area), and the marks and loss ticks are in `SessionExplorer.qml`.
14. **Files outside the table:** `core/Storage/CMakeLists.txt`, `core/Ui/CMakeLists.txt`,
    `app/src/main.cpp`; `SessionsHandler.h` and `SessionsMarksHandler.cpp` (the handler sits
    beside the mark handlers to keep `SessionsHandler.cpp` under its cap);
    `app/rcc/ai/command_safety.json`; `core/Ui/UI/CommandStrings.cpp` (generated);
    `DatabaseExplorer.qml` and `SessionDetail.qml` (they hand the window to the two command
    surfaces). `Toolbar-Reference.md` was not touched: it documents the main window only.
15. **Size.** About +5,050 lines against the approved +2,659 (1.9 times). The reader is one
    header of about 1,000 lines where 420 were planned, since the outline, the polyline
    builders, the hole rule and the comparison helpers moved into it to be testable; the view
    model is about 1,480 with its header against 520; the unit suite is about 790 against 420.

Not checked, and the maintainer's to run: every acceptance criterion. `ctest -R
"tst_session_overview|tst_sessions_legacy_archive|tst_sealed_policy_registry"`,
`pytest tests/integration/test_session_overview.py -v`, AC8 to AC10 by eye, the 256 kHz gate,
and the `--dump-api-schema` refresh. AC5's two timings are asserted in the unit suite and may
need a wider margin on a slow CI runner.

**Open after the static review (2026-12-28).** Fixed there: starting a second comparison kept
the first one's offset on screen; dragging the offset rebuilt every mark and loss marker per
pointer move; a view shorter than the sample spacing drew a band or nothing where the line
between the two neighbouring samples belongs. Left open, none measured:

- `sessions.getOverview` reads every block row of the dataset on the GUI thread, so a call on
  a long session while a link is live can stall the display. A row limit or a worker would
  bound it.
- Every wheel step re-reduces every shown trace over the blocks in view on the GUI thread; at
  the 500,000-block budget with 32 traces that may be slow.
- The block budget is not a hard cap: summaries are never merged across a pause, so a bursty
  recording keeps one per burst, and a failed row count thins nothing.
- The marks are read once when a session opens; a mark edited in the Historian shows after
  reopening.
- In difference mode, a range with fewer blocks than columns but more samples than the decode
  limit pairs few columns, so the curve may be mostly breaks.
