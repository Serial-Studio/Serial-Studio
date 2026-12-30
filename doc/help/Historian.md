# Historian (Pro)

You ran a test bench for a week and now want to look at Tuesday's run again. The Historian keeps every connected session, from connect to disconnect, in one SQLite file (a single-file database most languages can read) per project. A year of test flights is one file, not 400 CSVs.

You can browse, tag, annotate, export to CSV and replay any session through the dashboard. To see one again after a run, open **Historian**, pick the session and press **Replay**.

The Historian is a Pro feature. The official build runs Pro features with a license or during the 14-day trial that starts at first launch. After a license or trial ends, Serial Studio stops opening the database. The file stays a standard SQLite database that any SQLite tool can read.

## Turning recording on

1. Open or create a project. The project title names the database file.
2. Open the **Setup** pane.
3. Under **Data Export**, switch on **Historian Database** (Pro). The toggle is hidden in the free build and greyed out when the operation mode is Console Only (see [Operation Modes](Operation-Modes.md)).
4. Connect your device. Recording starts on connect, and each connection adds a new session to the project's database.
5. Disconnect. Recording stops and the session's end timestamp is written.

The session then appears in the Historian window. Serial Studio picks the path and creates the schema on first use. Writing happens on a background thread, in batched transactions, so disk I/O does not block the data path.

### File location

All sessions for a given project title live in a single `.db` file, grouped by project name:

```
<Workspace>/Session Databases/<Project Title>/<Project Title>.db
```

The workspace root is the folder set as the **Workspace Folder** in Settings. Project titles are sanitized so the filename is safe on every OS, and a project with no title falls back to `Untitled`. Sessions are separated inside the file by row, not by file.

If you'd rather keep one file per test, start Serial Studio with `--session-db <file>` (see the [Command-Line Interface](Command-Line-Interface.md#operator-runtime--export-pro)). Every session of that run goes into the file you name, whatever the project title. The next normal start uses the project's own file again.

## What gets recorded

A line like `25.3,1013` from `Serial.println` becomes two datasets, Temperature and Pressure, and each frame's values are stored with their time. "Final" values are what the dashboard shows, after any [dataset transform](Dataset-Transforms.md), and "pre-transform" values are the same numbers before the transform ran. Both are stored, numeric and text.

Each session also stores every raw byte that arrived on the driver exactly as received, and your [Variables](Variables.md), polled once a second with only the changed ones written. On top of that it keeps a snapshot of the project JSON as it was when recording started, which is how a session recorded with one version of the project replays faithfully later, even if the live project has changed.

Replay re-renders widgets from the stored final values. The raw byte stream is archived for inspection, CSV, or external analysis, and it is not parsed into datasets again during replay. The one thing replay reads from it is pictures: an [Image View](Widget-Reference.md#image-view-pro) shows the pictures its device sent, in step with the rest of the dashboard.

## The Historian window

The **Historian** button on the toolbar opens the Historian. Without an active Pro license or trial, the button shows the trial/activation prompt instead of the window. The window opens one project's database and lists every session recorded in that file, newest first.

In operator mode (see [Operator Deployments](Operator-Deployments.md)) the Historian opens only while Historian Database is on, and it shows only the current project's database.

Select a session, then use the toolbar buttons (**Replay**, **Explore**, **Compare With**, **Export CSV**, **Export PDF**, **Restore Project**, **Delete**; **Lock** applies to the whole file) to:

- Replay it through the dashboard.
- [Explore](#exploring-a-session) it: see the whole run of the datasets you choose in one plot, zoom down to single samples, and lay a second session over it.
- Export it to CSV: final (post-transform) values, one column per dataset plus a timestamp column, written to the workspace.
- Generate an HTML or PDF report with a cover page, metadata, summary statistics and interactive plots. See [Session Reports](Session-Reports.md).
- Tag it with freeform labels such as `flight-test` or `anomaly`, and add notes. Tags are shared across every session in the project database, so one label can group sessions from different runs. In operator mode only the session being recorded accepts notes; completed sessions are read-only.
- Review its [marks](#marks): the moments someone flagged while it was recording, or that you generate from the data afterwards.
- Delete it, with its blocks, raw bytes, tags, marks and table snapshots, in a single transaction.

**Restore Project** extracts the project JSON embedded in the session into a standalone `.ssproj` file and opens it in the editor. **Lock** sets a password on the database, and session deletion is blocked until you unlock it with the same password. There is no password recovery, so store it somewhere safe.

## Replay

To replay a Historian session, select it in the Historian window and press **Replay**. Replay (Pro) plays the session back through the dashboard as if the device were connected, and drives MQTT and the API like a live connection. While any player (CSV, MDF4 or Historian replay) is open, CSV, MDF4 and Historian recording are suppressed, so replaying a session writes no new export files.

The controls are the ones from the [CSV player](CSV-Export-Playback.md): Play/Pause, previous/next frame and a progress slider. On a dashboard with an Image View, the picture follows playback and follows the slider while you drag it. When the slider rests, or after you step a frame, it shows the last picture recorded in the four seconds before that moment; during the drag it looks back one second. Replay never writes picture files, even with image export switched on. A session that has [marks](#marks) adds two buttons at the ends of the row that jump to the previous and the next mark.

When replay starts, Serial Studio saves the current operation mode and project path, and the session's embedded project is restored for the run. When replay ends, it restores the saved operation mode and project path. This means you can replay a session while your live project differs.

Replay is read-only and does not modify the recorded session.

## Marks

A mark is a named moment in a session. Place one when something happens that you will want to find again, such as a valve opening, a fault or the start of a test step, and go back to it after the run.

### Placing a mark

While the Historian is recording, choose **Mark** from the dashboard's Start menu, the **File** menu or the [Command Palette](Command-Palette.md), or press **Ctrl+Shift+B**. No dialog opens. The mark takes the time at which you asked for it and the name *Mark 1*, *Mark 2* and so on, counted within the session, and a notification confirms the name and the time. The command is disabled until the session has recorded its first sample, and it stays available in [operator deployments](Operator-Deployments.md).

Scripts and external programs place marks with `sessions.addMark`, which also takes a name and a note. See the [API Reference](API-Reference.md).

### Reviewing marks

The session detail in the Historian window lists the marks in time order: the time from the start of the session, the name and the note. For each mark you can:

- **Replay from it.** Double-click the mark or press its play button. Replay opens positioned at the mark, with the plots already holding the data that led up to it.
- **Rename or annotate it.** Press the pencil button, edit the name and the note, and press Enter. A name holds 1 to 128 characters and a note up to 4,096.
- **Delete it.** A locked database refuses the deletion, as it refuses deleting a session.

Marks of the session being recorded can be listed but not edited or deleted, and in operator mode the marks of every session are read-only. A session holds at most 10,000 marks.

### Marks from data

**Marks from Data** adds marks where a recorded dataset changes, so you do not have to look for the moments by eye. Pick the dataset and type the value to look for:

- A number, such as `1`, marks each time the dataset changes to that number.
- A text, such as `RUN`, marks each time a text dataset changes to that text.
- An empty value marks every change.

Each mark is named after the dataset and the value it took. The value the session starts with is not a change and gets no mark. A request that would add more than 1,000 marks is refused and tells you how many it found, so narrow it to a value. Marks from data work on completed sessions only.

A [session report](Session-Reports.md) lists the first 200 marks of the session under its notes.

## Exploring a session

Replay shows a session the way it happened, one moment at a time. **Explore** shows all of it at once: select a completed session, press **Explore**, and a window opens with the session's time axis running from its first sample to its last. The session being recorded cannot be explored; stop the recording first.

The list on the left holds the session's numeric datasets under the groups your project gave them. Tick a dataset to draw it. Up to 16 are drawn at once, and the choice is remembered for the session file, so the next session you explore from it starts with the same datasets.

### Moving through time

- Turn the mouse wheel over the plot to zoom the time axis around the pointer.
- Hold **Shift** while turning the wheel, scroll sideways, or drag the scroll bar under the plot to move along the session.
- **Whole Run** returns to the full session.

Zooming changes the time axis only. Each dataset keeps the value range of its whole run, so a trace does not rescale under you while you move.

### What the traces show

At every zoom level, each horizontal pixel of a trace covers the range from the smallest to the largest sample that falls in it. A spike one sample long is drawn at full height when the plot shows an hour, as it is when the plot shows a second. Once you zoom in far enough that single samples are apart on screen, the trace becomes a line through each recorded sample at its recorded time.

A stretch with no samples is left empty. The explorer never joins the two sides of a pause with a line.

Datasets with the same unit share one value range, so their traces can be compared by eye. Tick **Own axis** to give a dataset its own range. The scale on the left belongs to one dataset at a time: click a drawn dataset's name in the list to see its scale.

Drawing the whole run reads only the per-block summaries the Historian stores beside the samples, which is why an hour of data appears at once. Samples are read from the file only for the part you zoom into.

### Cursors

Press **Cursors**, then click the plot to place cursor A and click again to place cursor B. Right-click a cursor to remove it. The table under the plot lists, for each drawn dataset:

- the value at each cursor and the difference between the two;
- the minimum, maximum and mean of the samples between the cursors, and how many there are.

These figures are computed from the recorded samples, not from what is drawn, so they are exact at any zoom level. The header of the table shows the time between the cursors. **Zoom to Cursors** fits the time axis to them.

A cursor placed inside a pause reads no value at that point.

### Marks and loss records

The session's [marks](#marks) are drawn as labeled lines on the time axis, and a cursor placed within a few pixels of a mark snaps to it. [Loss records](#loss-records) are drawn in the alarm color with the site and the amount lost. A session without them, or a database recorded before they existed, shows the plot without them.

### Comparing two sessions

**Compare With** lays a second completed session from the same session file over the one you are exploring. Datasets are paired by identity, and when a dataset's identity changed between the two recordings, by name and unit. Each pair is drawn in one color with the second session's trace fainter. A dataset the second session does not have is drawn alone.

Both sessions start at zero. To line them up on an event instead:

- **Align Marks** shifts the second session so a mark you pick in it falls on a mark you pick in the first.
- **Offset** takes a shift in seconds. A positive value moves the second session to the right.
- The strip above the plot shows the shift in force. Drag it sideways to adjust the shift by hand.
- **Align Starts** returns to zero.

Tick **Difference** to draw each pair as the first session minus the second. With cursors placed, the table also shows the difference between the two means over the cursor range. Zoomed in to single samples, the difference is computed sample group by sample group and is exact when both sessions were sampled at the same instants. Zoomed out, it is the difference of the block means, which is a close reading of a slow signal and a rough one of a fast signal.

### Sessions recorded by older versions

Sessions recorded before block storage hold no summaries, and the explorer says so instead of drawing them. Open those sessions with **Replay**.

## Performance notes

Sessions are written in Write-Ahead-Logging (WAL) mode with `synchronous=NORMAL`. Because of WAL, the Historian and external tools can read the database while a recording is running.

| Setting                          | Value |
|----------------------------------|-------|
| Block queue                      | 8,192 entries |
| Flush threshold / interval       | 1,024 queued blocks or once per second |
| Raw-byte chunks per transaction  | up to 10,000 |
| Table-snapshot queue             | 1,024 entries |
| Table-snapshot rows per transaction | up to 1,000 |

If the disk falls behind and the block queue fills, the blocks that arrive next are discarded. The session records that loss, with every other place where recorded data can go missing, in its loss records.

### Loss records

A gap in a recorded channel has two possible causes: the device sent nothing, or Serial Studio lost the samples. The session file tells them apart. Once a second the recorder reads the loss counters, and each one that grew writes a row to the `session_losses` table: where the data was lost, which source it belonged to where that is known, how much, and when the loss was noticed. A gap with no loss record beside it means the device was quiet.

| Site (`site`)    | Unit     | What was lost |
|------------------|----------|---------------|
| `link-queue`     | `frames` | Frames a source's frame queue dropped before they were parsed, per source |
| `stream-block`   | `blocks` | Whole blocks of samples an audio or stream-lane source discarded before publishing them, per source |
| `recorder-queue` | `blocks` | Published blocks the session recorder discarded because its queue was full |
| `raw-queue`      | `chunks` | Raw-byte chunks the recorder discarded because that queue was full |
| `snapshot-queue` | `rows`   | Variable snapshots that did not fit their queue |

The time is the moment the one-second sample noticed the loss, so the samples went missing in the second before it. A stalled application samples late, and then the record is later than the loss by the length of the stall. Consecutive seconds with loss write one row each. A session with any loss record shows a **Data lost** line in the Historian window and in its report, and `sessions.get` returns the totals.

`sessions.frames_dropped` and `sessions.overflow_bytes` are older, coarser figures: the frames dropped by the link queues and the bytes that overflowed the receive buffers, summed over every device for the whole session. They do not include the recorder's own queue. A failed database write cannot record itself: the recording indicator turns off, `sessions.getStatus` reports `writeFailed`, and the session carries no fingerprint. CSV and MDF4 files hold no loss record; a CSV or MDF4 recorder that discards blocks is reported in the [Problem Center](Problem-Center.md).

Databases grow linearly with data rate and session length. As a floor, each stored numeric value takes 8 bytes (float64), twice that with its pre-transform twin, plus the raw bytes. [Compact storage](#compact-storage) lowers that floor for values that repeat and for audio samples. There is no retention policy: delete sessions in the Historian window or with the `sessions.*` API commands.

## Compact storage

A project with hundreds of slow datasets records the same number again and again, and a project that records audio spends most of its file on samples. Two Historian options, both off by default, make those recordings smaller. They are saved in the project file. To reach them in the Project Editor, select the project root and click the **Settings** button (wrench icon) next to the Project Title; the two toggles sit below **Fast Lua Execution**.

| Option | What it stores | What it costs |
|--------|----------------|---------------|
| **Compact Session Storage** | For frame-driven sources: one row per dataset for up to 64 consecutive samples instead of one row per published block, and a single value and text when a dataset did not change within that row. | Nothing. Every sample, timestamp and text reads back exactly as recorded. |
| **32-Bit Session Samples** | For stream-driven sources such as audio: each sample as a 32-bit float, 4 bytes instead of 8. | Precision. About seven significant digits survive, a relative error of at most 6 × 10⁻⁸. |

**32-Bit Session Samples** never touches a frame-driven dataset, so a counter or a timestamp with more than seven digits keeps all of them. A row keeps its 64-bit values when it carries text or pre-transform values, or when one of its samples is outside the 32-bit range.

A change applies to the next session, saved or not. The recording in progress keeps the layout it started with, and sessions already in the file are never rewritten.

To set the layout for one run without editing the project, start Serial Studio with `--session-storage` (see the [Command-Line Interface](Command-Line-Interface.md#operator-runtime--export-pro)). `--session-storage fold,float32` turns both options on and `--session-storage plain` turns both off, whatever the project says.

A session recorded with either option on is a compact session, marked with `sessions.capture_format = 3`. This version of Serial Studio replays, exports, reports on and verifies compact sessions like any other. An earlier version cannot read their compact rows, and neither can a script that decodes every `values_blob` as `frames` float64 values: check the `encoding` column first, as described in [Sample data: the `blocks` table](#sample-data-the-blocks-table).

## Choosing between CSV, MDF4, Historian and reports

| Goal                                                              | Best option               |
|-------------------------------------------------------------------|---------------------------|
| Hand a single file to a collaborator who uses Excel or pandas     | CSV export (free)         |
| Long recordings, high data rates, automotive toolchain            | [MDF4 export](MDF4.md) (Pro) |
| Archive every run of a project, then search, tag, or replay later | Historian (Pro)           |
| A shareable, printable summary with charts for a customer or lab notebook | Session report (Pro) |

Session reports are rendered on demand from the database.

## Database format (for developers)

The Historian file is a standard SQLite 3 database: no custom container, no compression, no encryption. Any SQLite client can open it directly, so you can use recorded sessions from your own software without going through Serial Studio at all. The schema is created with `PRAGMA user_version = 7` and evolves additively (new columns and tables are added, existing ones are never renamed or reordered). Queries that name their columns therefore keep working across application upgrades.

The database runs in WAL mode (see [Performance notes](#performance-notes)), so reading it while Serial Studio is recording is safe. From external tools, open it read-only (`file:...?mode=ro` in SQLite URI syntax), because a second writer makes the recorder's transactions wait on the lock or fail with `SQLITE_BUSY`.

You can also drive the recording and the Historian from code. The [API](API-Reference.md) exposes the `sessions.*` commands, such as `sessions.setExportEnabled`, `sessions.list` and `sessions.replay`, and the `--session-export` flag in the [Command-Line Interface](Command-Line-Interface.md) turns recording on at startup.

### Tables

| Table             | Contents |
|-------------------|----------|
| `blocks`          | Per-dataset final and pre-transform values for every published block |
| `raw_bytes`       | Every byte that arrived on the driver, as received |
| `table_snapshots` | Variables, captured on change at a 1 Hz poll; not a per-frame record |
| `session_losses`  | What the capture lost, one row per site, source and second; see [Loss records](#loss-records) |
| `session_marks`   | Named moments in a session; see [Marks](#marks) |
| `sessions`        | Project title, start and end time, embedded project JSON (`project_json`), notes |
| `columns`         | Dataset title, group, units, widget type, virtual flag |

Databases recorded by older versions store per-frame rows in `readings` (one row per dataset per frame, `raw_*` and `final_*` value pairs) and `stream_blocks` (float64 sample blobs encoded like `values_blob`) instead of `blocks`. Current builds still read those tables for replay and CSV export, but no longer write them. To tell which format a session uses, read `sessions.capture_format`: `3` for a block-format session recorded with [compact storage](#compact-storage), `2` for the block format without it, `1` or NULL for the legacy per-frame format.

### Timestamps

Every `*_ns` column is a 64-bit signed integer counting nanoseconds from the session's first recorded sample, not from the Unix epoch. The wall-clock anchor is `sessions.started_at`, an ISO 8601 local timestamp such as `2026-08-20T14:03:11`. To place a sample in calendar time, add a `timestamp_ns` value to it. `sessions.ended_at` uses the same format. Within `raw_bytes`, timestamps are strictly increasing: entries that arrive in the same nanosecond are stepped forward by 1 ns so ordering is unambiguous.

### Sample data: the `blocks` table

There is one row per dataset per published block, for frame-driven and stream-driven sources alike. To resolve the dataset's title, group, units, and widget type, join `blocks` to `columns` on `(session_id, unique_id)`.

| Column | Meaning |
|--------|---------|
| `session_id`, `unique_id`, `source_id` | Session, dataset, and stream source the row belongs to |
| `block_number` | Publication counter, increasing per session |
| `frames` | Number of samples encoded in the blobs of this row |
| `t0_ns`, `t_end_ns` | Timestamps of the first and last sample in the block |
| `dt_ns` | Sample period. Non-zero: sample *i* sits at `t0_ns + i * dt_ns`. Zero: the block is irregular and per-sample offsets live in `times` |
| `is_numeric` | 1 when every sample in the block is numeric |
| `encoding` | Layout of the blobs in this row: NULL or 0 plain, 1 folded, 2 float32. Only a [compact session](#compact-storage) holds a row that is not plain |
| `min_value`, `max_value`, `sum_value`, `finite_count` | Precomputed statistics over the finite final values, NULL when the block has none |

The sample payloads are binary blobs, all little-endian regardless of the recording machine:

| Column | Encoding |
|--------|----------|
| `values_blob` | `frames` IEEE-754 float64 values (8 bytes each): the final, post-transform values |
| `raw_values` | Same encoding, the pre-transform values; NULL when the block carries no pre-transform twin. Frame-driven sources always write it, so without a transform it duplicates `values_blob` |
| `texts` | `frames` entries, each a uint32 byte count followed by that many UTF-8 bytes: the final text values; NULL for numeric-only datasets |
| `raw_texts` | Same encoding as `texts`, the pre-transform text; NULL unless the dataset has both |
| `times` | `frames` int64 values: per-sample nanosecond offsets from `t0_ns`; present only when `dt_ns` is 0 |

That table describes a plain row. The other two layouts change the value and text blobs and leave `times` alone:

| `encoding` | `values_blob`, `raw_values` | `texts`, `raw_texts` |
|------------|-----------------------------|----------------------|
| 1 (folded) | One float64: every one of the `frames` samples has this value. `frames` is at least 2 and `dt_ns` is 0 | One length-prefixed entry: every sample has this text |
| 2 (float32) | `frames` IEEE-754 float32 values (4 bytes each); `raw_values` is NULL | NULL |

A blob whose length does not match its layout (`frames` times 8 for a plain value blob or for `times`, 8 for a folded one, `frames` times 4 for float32) is truncated or foreign. Reject it; do not decode past its end, and do not try another layout. Treat an `encoding` value you do not know the same way.

### Metadata tables

- **`sessions`**: one row per recording. It also carries `app_version`, `capture_format`, `repro_class` (the verifier's reproducibility classification), `frames_dropped` and `overflow_bytes` (link-loss counters), `raw_sha256` and `readings_sha256` (integrity fingerprints checked by the built-in verifier), and `view_state` (the dashboard layout at recording time).
- **`columns`**: the per-session dataset catalog: `unique_id`, `title`, `group_title`, `units`, `widget`, `is_virtual`, plus `source_id` and `source_title` for stream sources.
- **`raw_bytes`**: `data` is the received byte stream as a BLOB, `device_id` distinguishes devices on multi-device links.
- **`table_snapshots`**: `table_name` and `register_name` (the column name for a Variables entry) identify the variable; exactly one of `numeric_value` or `string_value` is set.
- **`session_losses`**: `noticed_ns` is on the session's time base, `site` and `unit` are text, `amount` is a count in that unit, and `source_id` is NULL when the site belongs to no source. The table is absent from a database that no current version has opened for writing, so check that it exists before querying it. Keep a `site` value you do not know. Loss records are not part of the integrity fingerprints.
- **`session_marks`**: `timestamp_ns` is on the session's time base, `label` is the name, `note` is NULL when the mark has none, and `origin` is `operator` (the Mark command), `api` (`sessions.addMark`) or `data` (Marks from Data). Like `session_losses`, the table is absent from a database that no current version has opened for writing. Marks are not part of the integrity fingerprints.
- **`tags`** and **`session_tags`**: the tag catalog (labels unique, case-insensitive) and the session-to-tag join table.
- **`project_metadata`**: key/value store. `created_at` stamps database creation; `lock_password_hash` appears when the database is locked. The lock blocks deletion inside Serial Studio only; the file is not encrypted.
- **`verifications`**: append-only log of verifier runs with timestamp, application version, verdict, and detail JSON.

### Reading a session from Python

You can pull a dataset into your own tooling by decoding the blobs directly. This script reads the `Temperature` dataset of session 1.

```python
import sqlite3
import struct

db = sqlite3.connect("file:My Project.db?mode=ro", uri=True)

for sid, started in db.execute("SELECT session_id, started_at FROM sessions"):
    print(sid, started)

query = """
  SELECT b.t0_ns, b.dt_ns, b.frames, b.values_blob, b.times, b.encoding
  FROM blocks b
  JOIN columns c ON c.session_id = b.session_id AND c.unique_id = b.unique_id
  WHERE b.session_id = ? AND c.title = 'Temperature'
  ORDER BY b.t0_ns
"""
for t0, dt, frames, blob, times, encoding in db.execute(query, (1,)):
    if encoding == 1:
        values = struct.unpack("<d", blob) * frames
    elif encoding == 2:
        values = struct.unpack(f"<{frames}f", blob)
    else:
        values = struct.unpack(f"<{frames}d", blob)
    if dt:
        stamps = [t0 + i * dt for i in range(frames)]
    else:
        stamps = [t0 + off for off in struct.unpack(f"<{frames}q", times)]
```

Each iteration yields one block: `values` holds the final values and `stamps` their session-relative timestamps in nanoseconds. The three branches cover the [row layouts](#sample-data-the-blocks-table) a compact session can hold; a database created by a version without the `encoding` column needs the query without it. Use the same pattern with `raw_values` to recover pre-transform values. For `texts`, walk the uint32 length prefixes.

## See also

- [Session Reports](Session-Reports.md): export sessions as self-contained HTML or PDF reports with charts.
- [CSV Export & Playback](CSV-Export-Playback.md): live CSV export and CSV playback.
- [MDF4 Export & Playback](MDF4.md): binary logging with per-channel sample rates and channel metadata (Pro).
- [Data Flow](Data-Flow.md): where session recording sits in the overall pipeline.
- [Dataset Value Transforms](Dataset-Transforms.md): transforms contribute to the recorded final values.
- [Variables](Variables.md): recorded in `table_snapshots` alongside frames.
- [Pro vs Free Features](Pro-vs-Free.md): full list of Pro-only features.

*Formerly called Session Database. The feature, its file layout and its `sessions.*` API are unchanged; only the name shown in the UI and docs changed.*
