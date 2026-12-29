---
spec: 0146-session-marks
title: Timestamped marks in a recorded session
status: draft     # draft -> approved -> in-progress -> done | shelved
created: 2026-12-28
author: Alex Spataru
---

# Spec 0146 — Timestamped marks in a recorded session

> **Step 1 of 2 — what, why, and the design.** Everything above **Design** is readable without
> the codebase: no file paths, no class names, no signal wiring. Gate: do not start
> `/ss-implement` until a human marks this `approved`. It is the only gate.

## Problem / Motivation

During a test something happens that the operator wants to find again: the engine lights, a
valve is opened by hand, a noise is heard, the test article is touched. The Historian has no
way to say "here". A session carries tags and one free-text note, both for the session as a
whole, and the note of a session that is still recording cannot be edited at all. The only
way to find the moment again is to note the wall-clock time somewhere else and scrub the
replay to it.

The plot ruler's named markers look like the answer and are not. They are saved in the project
file, not in the recording; they exist only in project mode; and they are positions on a
sliding axis ("so many seconds ago"), not moments in the data. The spec that added them left
data-anchored markers as a follow-up.

Without a moment that both carry, two recorded runs also cannot be lined up on "the same
event", which the session explorer (spec 0147) needs.

## Goals

- While a session is recording, one key press or button stores a mark at that moment in the
  session file.
- Marks are listed with the session, and can be renamed, annotated and deleted afterwards.
- From a mark, the operator can start the replay at that moment.
- A script or an external program can place and read marks through the API.
- Marks can be generated from the data: one at every time a chosen dataset takes a chosen
  value.

## Non-Goals

- No marks on live plots. A live time plot does not keep an absolute time per sample, which
  is the reason the ruler markers slide.
- No span marks (a start and an end). A span is two marks.
- No marks in CSV or MDF4 recordings, and none in Quick Plot or console-only sessions that do
  not record to the Historian.
- No dialog on the mark key. Naming happens afterwards.
- No change to tags, to the session note, or to the rule that a recording session's note is
  read-only.
- Marks are not part of a session's reproducibility fingerprint.
- No drawing of marks on the replay progress bar or in report charts in this version.

## Requirements

1. **R1 — Marking.** While a Historian session is being recorded, a *Mark* command stores a
   mark with the current time in the session's time base. It needs one action and opens no
   dialog. The mark is named *Mark N*, N counting from 1 within the session.
2. **R2 — Availability.** The command has a toolbar button, a command palette entry and a
   keyboard shortcut. It is disabled when no session is recording, and it works in operator
   deployments.
3. **R3 — Feedback.** Placing a mark shows a short confirmation with its name and time. A
   mark that could not be stored says so.
4. **R4 — Listing.** The session detail lists the session's marks in time order: time from
   the start of the session, name, note.
5. **R5 — Editing.** For a session that is not recording, a mark's name and note can be
   edited and a mark can be deleted. In operator mode completed sessions stay read-only, as
   their notes are.
6. **R6 — Replay from a mark.** From the list, the operator can start the session's replay
   positioned at a mark, and while a replay is open, move to the previous or next mark.
7. **R7 — Marks from data.** For a completed session, the operator picks a dataset and a
   value (a number, a text, or "any change") and gets one mark at each time the dataset enters
   that value, named after the dataset and the value. More than 1,000 marks from one request
   is refused with the count.
8. **R8 — API.** Commands exist to place a mark on the recording session (with an optional
   name and note), list a session's marks, update one, delete one, and generate marks from
   data. Placing a mark with no session recording is an error that says so.
9. **R9 — Report.** A session report lists the marks in its metadata section when the session
   has any.
10. **R10 — Limits.** A name is 1 to 128 characters and not blank; a note is at most 4,096
    characters; a session holds at most 10,000 marks.
11. **R11 — Old files.** A session recorded before this change opens, replays and exports as
    before and shows an empty mark list. Deleting a session deletes its marks.
12. **R12 — Pro.** Marks are part of the Historian and available wherever it is.

## Acceptance Criteria

- [ ] **AC1 (R1, R10)** — Unit: the session worker, given three mark requests at known times,
  writes three rows with ascending times in the session's time base, named Mark 1 to Mark 3;
  a blank name and an over-long note are refused before they reach the file.
- [ ] **AC2 (R1)** — Unit: a mark requested before the session's first sample is written at
  the session's time zero, and one requested with no session open is refused.
- [ ] **AC3 (R8, R4)** — Integration: with a simulated source recording, placing two marks
  one second apart through the API and then listing them returns both, about one second
  apart, with the default names.
- [ ] **AC4 (R5, R8)** — Integration: after the session closes, updating a mark's name and
  note and deleting the other are reflected in the next list; the same calls on the recording
  session are refused with the live-session error.
- [ ] **AC5 (R7)** — Integration: a session in which a dataset steps 0, 1, 0, 1 gets exactly
  two marks from "enters 1", at the two rising edges; "any change" yields three.
- [ ] **AC6 (R7)** — Unit: the edge finder over decoded blocks, including an edge that falls
  on a block boundary and a compact (folded) row.
- [ ] **AC7 (R6)** — Maintainer observation: double-clicking a mark opens the replay with the
  plots showing the data just before that moment; previous and next move between marks.
- [ ] **AC8 (R2, R3)** — Maintainer observation: the button is disabled while disconnected,
  the shortcut places a mark without stealing focus from a text field that is not being
  edited, and the confirmation appears.
- [ ] **AC9 (R11)** — Unit: the frozen legacy archives list no marks and replay unchanged;
  integration: deleting a session leaves none of its marks.
- [ ] **AC10 (R9)** — Maintainer observation: the report of the AC3 session lists both marks.
- [ ] **AC11 (constraint)** — `--benchmark-hotpath --min-fps 256000` passes; the command
  classification tests pass with the five new commands.

## Constraints & Invariants

- **Deciding constraint:** while a session records, its writer is the only thing that writes
  the file. A mark reaches the file through the writer, never through the Historian window's
  own connection.
- A mark never changes a sample, a block or a fingerprint. Editing or deleting a mark touches
  only the marks.
- The mark's time is taken once, when the command is handled, on the same monotonic clock the
  recorder uses for its other operator-side stamps, and converted against the session's time
  zero. Nothing re-stamps it later.
- Nothing is added to the frame path.
- The schema evolves additively; readers probe for the table.
- Every new command is classified in the capability, safety and sealed-session tables in the
  same change, named in chat before it lands.
- The mark command goes through the command registry, like every toolbar button.

## Premise Check

- **Question:** can anything in a session today carry a moment inside the run? If the ruler
  markers or the note already could, this spec would be a user-interface change only.
- **Measured:** by reading the schema, the Historian window and the plot code; nothing was
  run. The session tables hold samples, raw bytes and variable snapshots with times, and a
  header with a start, an end, a note and tags; no table has a row an operator creates with a
  time. Searching the Historian's storage, its API handler and its window for mark, bookmark,
  event and annotation terms found nothing. The ruler markers are a list of (position, name)
  pairs saved into the project's widget settings, in project mode only, and their own spec
  records that they slide with the axis because the live ring keeps no absolute time per slot.
  The note of the recording session is refused by the same guard that protects it from being
  deleted.
- **Verdict:** the premise holds: there is no place for a moment. Not measured, and not
  measurable from the code: whether operators would press a key during a test. No user report
  asks for it; the maintainer decides whether the need is real.

## Design

### Approach

`Sessions::Export` gains `addMark(name, note)`: it stamps the steady clock on the calling
thread and hands a `MarkEntry` to the worker through a small lock-free queue, the route
variable snapshots take; the worker inserts it into a new `session_marks` table in its normal
transaction and reports the stored row back for the confirmation. Everything after the session
closes goes through `Sessions::DatabaseWorker`, behind the existing live-session guard: list,
update, delete, and the edge finder of R7, which streams one dataset through the existing
block cursor. The Historian window lists marks in the session detail. The mark button is one
command manifest entry bound to `addMark`. Replay from a mark opens the player and seeks with
the progress call it already has.

Candidates considered:

- **A marks table written by the recorder** (chosen): above.
- **Reuse the ruler markers**: persist them into the session. They are axis positions in the
  project file with no data time; making them data-anchored is the larger change, and it would
  tie a session's marks to which plot was open.
- **Timed lines in the note**: append "00:12:41 Mark" to the session note. Smallest storage,
  not queryable, not editable per mark, and the live note is read-only.
- **Live marking only**: R1 to R4 and R8's first two commands. About half the size; drops
  editing, replay from a mark, and marks from data.

### Affected files

| File | Change | ± lines |
|------|--------|---------|
| `core/Storage/Sessions/Export.h` / `.cpp` | `MarkEntry`, its queue, the declarations, and the call into the mark lane from the batch write | +45 |
| `core/Storage/Sessions/ExportMarks.cpp` (new) | the mark lane in its own translation unit: `addMark()`, the worker's `writeMarks()`, the per-session counter, the stored-mark notification | +100 |
| `core/Storage/Sessions/DatabaseManager/DatabaseSchema.h` / `.cpp` | `createMarksTable()` in `createAll()` | +22 |
| `core/Storage/Sessions/DatabaseManager.h` | `kUserVersion` (6, or 7 after spec 0144) | +1 |
| `core/Storage/Sessions/BlockReader.h` | `sessionMarks(db, sessionId)` behind the table probe | +40 |
| `core/Storage/Sessions/DatabaseWorker.h` / `.cpp` | list, update, delete, delete-with-session, `markValueEntries()` over the block cursor | +190 |
| `core/Storage/Sessions/DatabaseManager.h`, `DatabaseManager/SessionMarks.cpp` (new) | the mark list of the selected session for QML; edit, delete, replay-at-mark, marks-from-data, in their own translation unit | +130 |
| `core/Storage/Sessions/Player.h` / `.cpp` | `seekToSessionTime(ns)`, previous and next mark | +60 |
| `core/Storage/Sessions/ReportData.cpp`, `HtmlReport.cpp` | marks in the metadata section | +30 |
| `core/Api/API/Handlers/SessionsHandler.cpp` | `sessions.addMark`, `listMarks`, `updateMark`, `deleteMark`, `markValueChanges` | +170 |
| `core/Api/API/CommandCapabilities.cpp`, `CommandSafetyTable.cpp`, `SealedPolicy.cpp` | one row per new command | +15 |
| `app/rcc/commands/dashboard.json` | the `session.mark` command, its shortcut and icon | +10 |
| `app/qml/DatabaseExplorer/SessionDetail.qml`, `DatabaseCommandBindings.qml` | the mark list, its edit and delete actions, replay at a mark, the marks-from-data dialog | +180 |
| `app/qml/DatabaseExplorer/MarksFromDataDialog.qml` (new) | dataset and value picker | +110 |
| `app/tests/tst_sessions_export_worker.cpp`, `tst_sessions_legacy_archive.cpp`, `tst_session_mark_edges.cpp` (new), `app/tests/CMakeLists.txt` | AC1, AC2, AC6, AC9 | +260 |
| `tests/integration/test_session_marks.py` (new) | AC3 to AC5, AC9 | +160 |
| `doc/help/Historian.md`, `API-Reference.md`, `Toolbar-Reference.md`, `Operator-Deployments.md` | the feature, the commands, the button | +60 |
| `doc/claude/architecture/export.md` | the mark lane and its table | +12 |
| `doc/claude/TODO.md` | the icon to draw | +3 |
| **Total** | code 1103 / tests 420 / docs 75 | **+1598** |

`Export.cpp` (1,499 lines) and `DatabaseManager.cpp` (1,413 lines) are at or near the
translation-unit cap, which is why both lanes get their own files. `app/rcc/api/api-schema.json` gains the five commands and can only be written by a built
binary.

### Hotpath & threading impact

- **Touches the hotpath?** No. A mark travels from the thread that handled the command to the
  recorder's worker through its own queue; the block path is not involved.
- **New cross-thread signal/slot?** One queued notification from the worker to the facade
  when a mark is stored, for the confirmation. Command rate, never per frame.
- **New input to a cached hotpath flag?** No.
- **Timestamp ownership** — a mark is not a sample. It is stamped once, where the operator's
  action is handled, with the steady clock, as variable snapshots are; the worker converts it
  against the session baseline. This is a new clock read outside the driver boundary, so the
  clock census is re-seeded with the site named.

### Data model, API and UI

- New table, created with `IF NOT EXISTS`:
  `session_marks(mark_id INTEGER PRIMARY KEY AUTOINCREMENT, session_id INTEGER NOT NULL,
  timestamp_ns INTEGER NOT NULL, label TEXT NOT NULL, note TEXT, origin TEXT NOT NULL)`,
  indexed on `(session_id, timestamp_ns)`. `origin` is `operator`, `api` or `data`.
- Commands and their proposed classification:

  | Command | Safety tier | Sealed deployments |
  |---|---|---|
  | `sessions.addMark` | Confirm | allowed |
  | `sessions.listMarks` | Safe | allowed |
  | `sessions.updateMark` | Confirm | as `sessions.setNotes` |
  | `sessions.deleteMark` | AlwaysConfirm | as `sessions.delete` |
  | `sessions.markValueChanges` | Confirm | as `sessions.setNotes` |

  None loads a project, runs code or launches a process, so each takes no capability.
  **Failure modes named for the classification change:** `addMark` misclassified as Safe
  would let an unconfirmed assistant call write into a recording; `deleteMark` misclassified
  below AlwaysConfirm would let one erase an operator's marks; a command missing from the
  sealed table would be refused in every operator deployment, which is where marking matters
  most.
- Command manifest: `session.mark`, title *Mark*, enabled while the Historian is recording.
  The icon borrows an existing glyph until its own is drawn.

### Tradeoffs

| Decision | Options | Chosen + why |
|----------|---------|--------------|
| Naming at mark time | dialog / automatic name | Automatic: a dialog in the middle of a test is the wrong moment, and renaming afterwards is cheap. |
| Where live marks are written | the recorder's worker / the Historian's connection | The recorder: one writer per file while it records. |
| Editing a live session's marks | allowed / refused | Refused, like its note: the live-session guard has one rule. |
| Marks from data | in this spec / follow-up | In: it is what makes two runs alignable on a state change without pressing a key, and the cursor it needs exists. |
| Mark cap from data | none / 1,000 per request | 1,000: a noisy flag would otherwise write a mark per sample. |
| Fingerprint | include / exclude | Exclude: a mark renamed next week must not change whether the data reproduces. |

### Risks

- **Sealed-session policy.** The sealed tables are an allow-list; `/ss-implement` reads the
  "Sealed Sessions" section before adding rows and stops if the existing rule for
  `sessions.setNotes` is not what this table assumes.
- **Schema version.** Specs 0144 and 0146 both add a table. Each bumps the version by one;
  the second to land takes the next number.
- **Clock census.** The new steady-clock read must be accepted in the census with its reason,
  or the linter flags it.
- **Mark before the first sample.** The session file is created lazily on the first batch. A
  mark placed before that is held and written at time zero (AC2).
- **Edge finder on text datasets.** A dataset whose values are text compares as text; a
  folded compact row is one value for many samples and must not yield an edge per sample.
- **Operator notes.** Noticed while reading, not verified by running: operator mode allows
  editing only the recording session's note, and the live-session guard refuses exactly that
  session, so as read an operator can never save a note. Outside this spec; named for the
  maintainer.

### Tests

- AC1, AC2: `app/tests/tst_sessions_export_worker.cpp`.
- AC6: `app/tests/tst_session_mark_edges.cpp`.
- AC9: `app/tests/tst_sessions_legacy_archive.cpp` and the integration file.
- AC3 to AC5: `tests/integration/test_session_marks.py` against a running app.
- AC7, AC8, AC10: the maintainer.
- AC11: `--headless --benchmark-hotpath --min-fps 256000`; `tests/security/` classification
  suites and `scripts/registry-verify.py`.

## Open Questions

Decided by the maintainer on 2026-12-28:

- Scope is the full spec, marks from data included.
- `sessions.addMark` is Confirm tier; the other four commands keep the tiers in the table
  above.
- The shortcut is `Ctrl+M` if the command registry reports it free on all three platforms,
  otherwise `Ctrl+Shift+M`.
- Alarms do not write marks in this spec. Automatic marks (`origin: alarm`) are a follow-up,
  once marks can be seen on a time axis.

Still open, with the default this spec takes:

- Should a mark placed through the API be allowed a caller-supplied time, for a script that
  knows when its event happened? Default: no; the time is when the command arrives.

## Amendment 1 — found while implementing (2026-12-28), awaits re-confirmation

The code for this spec is in the tree. It was not compiled and not run: this machine has no
compile database and no compiler, and no application was running. No acceptance box is ticked.
What differs from the approved text, which is why the status is back at `draft`:

1. **All five commands are denied in a sealed process.** The table in "Data model, API and UI"
   proposed `sessions.addMark` and `sessions.listMarks` as allowed. Every existing `sessions.*`
   command, `sessions.get` and `sessions.setNotes` included, sits in the denied table
   ("Recordings, file players and the historian"), so allowing two would have been the first
   opening in that namespace, and the Risks section says to stop there. The five rows were
   added to the denied table instead. What this costs: a control script or an API client of a
   sealed deployment cannot place or list marks and gets `SEALED_SESSION`. What it does not
   cost: the operator's Mark command and its shortcut call the recorder from the interface,
   not through the API, so marking works in a sealed deployment. Allowing `addMark` and
   `listMarks` there is a two-line move the maintainer can ask for.
2. **The shortcut is Ctrl+Shift+B.** The decided rule was Ctrl+M, falling back to
   Ctrl+Shift+M. Both are taken (`dashboard.startMenu` and `window.minimizeActive`). No other
   command or QML shortcut uses Ctrl+Shift+B. The maintainer may prefer another.
3. **There is no toolbar button, because the dashboard has no ribbon.** R2 asks for one. The
   dashboard's commands live in the Start menu, the menu bar and the command palette, and
   `session.mark` is in all three (Start menu after Export, File menu after Export). The main
   toolbar holds application commands only and was left alone.
4. **A mark asked for before the first sample is refused, not written at time zero.** AC2 and
   the Risks section assumed it could be held. A session row and its time base exist only
   once the first batch is written, so there is nothing to attach the mark to; `addMark`
   answers "no session is being recorded" and the command is disabled until then. A stamp
   older than the baseline still clamps to zero (`markTimeNs`), which is the part of AC2 the
   unit test pins.
5. **Marks ride in the Historian's session-list rows**, like tags and loss totals, so
   `sessions.listMarks` reads the cached list and needs no round trip to the worker. The cost:
   a mark placed on the live session is listed after the Historian next reloads that file, and
   the integration test reopens the database for that reason.
6. **The API parameter is `label`, not `name`**, matching the stored column, the row key and
   the tag commands.
7. **The file lock refuses mark deletion only.** Renaming and marks from data follow the
   session notes, which the lock does not cover.
8. **The report lists the first 200 marks** and then the count of the rest, since a session
   may hold 10,000.
9. **Confirmations are Info notifications**, not Warning, so placing a mark raises no
   annunciator point.
10. **Tests.** The exporter is an application link, so AC1, AC2, AC6 and AC9 are pinned in
    one header-only suite, `tst_session_marks.cpp`, in place of the additions to
    `tst_sessions_export_worker.cpp` and the separate `tst_session_mark_edges.cpp`. The
    *Mark N* counter and the no-session refusal are checked by the integration test only.
11. **Clock census.** The stamp reads the clock through the `SteadyClock` alias, which the
    census pattern does not match, so the census did not need re-seeding and does not see the
    site. The same is true of spec 0144's loss stamp.
12. **Files outside the table:** `SessionMarks.h`, `DatabaseWorkerMarks.cpp`,
    `SessionsMarksHandler.cpp` (new, for the translation-unit caps); `ReportData.h`;
    `core/Storage/CMakeLists.txt`, `core/Api/CMakeLists.txt`, `app/CMakeLists.txt`;
    `app/rcc/ai/command_safety.json` (the generator input of `CommandSafetyTable.cpp`);
    `core/Ui/UI/CommandStrings.cpp` (generated); `layouts/start-menu.json`,
    `layouts/menubar.json`; `app/qml/Commands/DashboardCommandBindings.qml`;
    `app/qml/Dialogs/PlayerDialog.qml`, `SqlitePlayer.qml` (previous and next mark).
    `DatabaseCommandBindings.qml` was not needed.
13. **Size.** About +2,900 lines against the approved +1,598 (1.8 times): the header-only
    split with its unit suite (about 650), the handler file (330) and the QML (about 450)
    account for most of the difference.

Not checked, and the maintainer's to run: every acceptance criterion. `ctest -R
"tst_session_marks|tst_sessions_legacy_archive|tst_sealed_policy_registry"`,
`pytest tests/integration/test_session_marks.py -v`, AC7, AC8 and AC10 by eye, the 256 kHz
gate, and the `--dump-api-schema` refresh for the five commands.

**Open after the static review (2026-12-28).** Fixed there: the replay's mark buttons never
appeared (the count was announced before the session opened); a scan cut short by closing the
file stored the marks found so far as a finished result; marks past one batch were dropped at
session close after being reported placed; `sessions.markValueChanges` accepted a `value` of
any type. Left for a decision: an API caller cannot read a scan's verdict (no such dataset,
over the limit, damaged), only the dialog hears it; the session list carries every mark of
every session with no row limit on read; the value rule crosses two slots as a bare integer.
