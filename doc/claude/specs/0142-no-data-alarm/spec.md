---
spec: 0142-no-data-alarm
title: No-data alarm for a silent source
status: draft  # draft -> approved -> in-progress -> done | shelved
created: 2026-12-28
author: Alex Spataru
---

# Spec 0142 — No-data alarm for a silent source

> **Step 1 of 2 — what, why, and the design.** Everything above **Design** is readable without
> the codebase: no file paths, no class names, no signal wiring. Gate: do not start
> `/ss-implement` until a human marks this `approved`. It is the only gate.

## Problem / Motivation

When a connected device stops sending, the dashboard keeps showing its last values. A gauge
that froze ten minutes ago looks the same as a gauge whose value has not changed, and nothing
tells the operator which one they are looking at. Band alarms do not help: they are evaluated
when new data arrives, so a source that goes quiet also stops being evaluated, and whatever
alarm state it had stays as it was.

Three things come close today and none covers it. The console prints a hint ten seconds after
connect if no frame was ever extracted, once, and never again. The Problem Center reports a
link that receives bytes but completes no frame, which is not a link that receives nothing.
The link-drop handling follows the connection as a whole, which stays up while any source is
open, so one of several sources falling silent is not a drop. A deployed test cell project
works around the gap with a staleness alarm written in its control script; that script measures
how old its own copy of the data is, which lags by a display tick, not how long the bus has
been quiet.

## Goals

- A source can be given a time limit, and going silent for longer raises an alarm the operator
  hears and sees like any other.
- The alarm clears by itself when the source sends again.
- A project that sets no limit behaves exactly as it does today.
- Detecting silence costs nothing on the acquisition pipeline.

## Non-Goals

- No per-dataset staleness. A frame republishes every dataset of its source, so the application
  cannot tell a fresh repeat of a value from a held one; a script that knows the protocol can
  still post its own notification.
- No learned or automatic time limit. An event-driven source has no steady interval, and an
  alarm that guesses wrong teaches operators to ignore it.
- No change to how widgets draw a value from a silent source; they keep the last reading.
- No record of silent periods in the session file.
- No change to the handling of a dropped link, to band alarms or to the ISA-18.1 sequences.

## Requirements

1. **R1 — The option.** Every source has a *No-Data Alarm* time limit in seconds. Zero means
   off and is the default.
2. **R2 — The condition.** A source with a limit is *silent* when its link is open, the session
   is not paused, no recording is being replayed, and it has delivered nothing for longer than
   the limit. The time counts from the last delivery, or from the moment the link opened if
   nothing has arrived yet.
3. **R3 — The alarm.** A source becoming silent raises one alarm point at Caution priority,
   titled with the source's name and labelled *No data*, and posts one notification on the
   Alarms channel. The point follows the active ISA-18.1 sequence: it sounds, can be
   acknowledged, silenced and reset, and appears in the alarm panel and the alarm state the API
   exposes, with a kind that tells it apart from band and notification points.
4. **R4 — Return to normal.** The first delivery from a silent source clears the condition, and
   the point returns to normal as a band point does when its value leaves the band.
5. **R5 — Promptness.** Silence is detected within one second after the limit elapses, and a
   delivery clears it within one second.
6. **R6 — Link close.** Closing the link, whether the operator asked for it or the link
   dropped, removes every no-data point; the existing link-closed handling covers what happens
   next. After a reconnect the count starts again from the moment the link opens.
7. **R7 — Pause and replay.** Pausing the session removes no-data points and stops the count;
   resuming starts it again. Nothing is raised while a recording is replayed.
8. **R8 — Every kind of source.** The option works the same for sources that deliver frames
   and for sources that deliver sample blocks.
9. **R9 — Editor and file.** The source form has a *No-Data Alarm (s)* field, one undo step per
   change. The project file stores the limit only when it is above zero; a file without it
   loads with the option off, and resaving a project that never used it leaves the file
   unchanged.
10. **R10 — API.** The limit is readable and writable through the source property commands and
    is returned by a source read.
11. **R11 — Project defines alarms.** A project with a limit on any source counts as defining
    alarms: the alarms-disabled indicator and the Problem Center warning for a disabled master
    enable apply to it.
12. **R12 — Build parity.** Identical in GPL and commercial builds and in operator deployments.

## Acceptance Criteria

- [ ] **AC1 (R2, R4, R5)** — A unit test feeds the silence rule a table of delivery counts and
  times: silent exactly when the limit is exceeded, cleared on the next delivery, never silent
  with a limit of zero, and counting from link open when nothing has arrived.
- [ ] **AC2 (R2)** — The same unit shows that a counter that goes backwards (the source was
  reconfigured) restarts the count and raises nothing.
- [ ] **AC3 (R3, R5)** — Integration: a network source with a 2 s limit receives data, the
  sender stops, and within 4 s the alarm state lists one point of the new kind with the
  source's title; the notification is posted once.
- [ ] **AC4 (R4)** — Integration, continuing AC3: the sender resumes and the point leaves the
  alert state within 2 s.
- [ ] **AC5 (R6, R7)** — Integration: with the point raised, pausing removes it; with it raised
  again, disconnecting removes it and a reconnect does not bring it back until the limit
  elapses again.
- [ ] **AC6 (R8)** — Integration or maintainer observation: an audio source with a limit raises
  the point when its input device is muted at the driver or unplugged without the link closing.
- [ ] **AC7 (R9, R10)** — Integration: the limit set through the API is present in the saved
  project and survives a reload; a project that never set it saves without the key.
- [ ] **AC8 (R11)** — Integration: with the master enable off, a project whose only alarm is a
  source limit reports the alarms-disabled finding.
- [ ] **AC9 (constraint)** — `--benchmark-hotpath --min-fps 256000` passes and nothing new runs
  per frame.
- [ ] **AC10 (R1)** — The existing alarm integration suite passes unchanged.

## Constraints & Invariants

- **Deciding constraint:** silence is derived from counters the pipeline already keeps, pulled
  once a second. No stamp, signal, allocation or lock is added to the frame path.
- A project without the option alarms exactly as before; the option is off by default and
  absent from the file.
- The alarm point table keeps its fixed cap and its existing states; the new point is a new
  kind, not a new state.
- The held point table of a dropped link is not reaped by this feature, and a no-data point is
  never held across a drop.
- A recreated reader restarts its counters at zero; a decrease means "reset", never silence.
- Identical behaviour in every build and in sealed deployments.

## Premise Check

- **Question:** does anything today announce a connected source that stops delivering? If one
  of the existing checks already did, this spec would be a duplicate.
- **Measured:** by reading the code; the application was not running, so nothing was observed
  live. Band evaluation runs only on the dashboard's update notification, which fires only when
  new data set the update flag. The console hint fires once, ten seconds after connect, and
  only if no frame was ever extracted. The Problem Center's link check needs bytes without
  frames, so zero bytes reports nothing. The link-drop path keys on the connection being open,
  which is true while any source is. A search of the alarm, dashboard and pipeline code for
  staleness, timeout, idle and last-arrival terms found per-driver keep-alives and the remote
  mirror's heartbeat, and no check on a data source.
- **Verdict:** the premise holds. Not measured: how often an explicit limit would false-alarm
  on real projects. That is why the option is opt-in and explicit, and why the automatic
  variant is left as an open question.

## Design

### Approach

A small pure class, `UI::Alarms::SourceSilenceWatch`, holds one row per source with a limit:
the last delivery count seen, when it last changed, and whether the source is currently
silent. The annunciator's existing 1 Hz health tick pulls a per-source delivery count from the
pipeline host, feeds the watch, and turns its transitions into `raisePoint` / `clearPoint`
calls on a new point kind, `PointKind::Source`. The count is `framesExtracted` of each frame
reader plus `blocksProcessed` of each stream worker, read the way `linkStats()` reads them
today. The limit is one new field on `DataModel::Source`.

Candidates considered:

- **Source limit** (chosen): above.
- **Learned interval**: no setting; alarm after a multiple of the interval the source has
  shown. On by default, so it changes every existing project, and it has no answer for a source
  that only sends on events.
- **Dataset staleness**: stamp every dataset on ingest and alarm per dataset. Adds a write per
  dataset per block on the display path and still cannot tell a held value from a repeated one.
- **Finding only**: a Problem Center finding and no alarm point. About a third of the size;
  drops R3, so nothing sounds and nothing can be acknowledged.

### Affected files

| File | Change | ± lines |
|------|--------|---------|
| `core/Ui/UI/Alarms/SourceSilenceWatch.h` / `.cpp` (new) | the rule: rows, `configure`, `sample(nowMs, counts)`, transitions | +160 |
| `core/Ui/UI/Alarms/AnnunciatorSequence.h` | `PointKind::Source = 2` | +1 |
| `core/Ui/UI/Alarms/AlarmAnnunciator.h` / `.cpp` | own the watch; call the sampler from `onHealthTick`; drop source points in `onLinkClosed` and on pause; three-way kind string for the API | +40 |
| `core/Ui/UI/Alarms/AnnunciatorSources.cpp` (new) | the annunciator's source-silence members in their own translation unit: rebuild the rows on project and source changes, sample, raise and clear | +80 |
| `core/Ui/UI/Alarms/AnnunciatorChecker.cpp` | `definesAlarms` counts a source limit | +8 |
| `core/Pipeline/IO/PipelineHost.h` / `.cpp` | `sourceActivity()`: per-source delivery counts, pulled, beside `linkStats()` | +35 |
| `core/Core/DataModel/Frame.h`, `FrameKeys.h` | `Source::noDataTimeout`, `Keys::NoDataTimeout` | +4 |
| `core/Pipeline/DataModel/Project/ProjectSources.cpp`, `ProjectLoader.cpp` | read and write the key, written only when positive | +14 |
| `core/Api/API/Handlers/SourceHandler.cpp` | the property in get, set and update, with its range check | +25 |
| `core/Ui/ProjectEditor/EditorForms.cpp`, `ProjectEditorItemIds.h`, `EditorCommit.cpp` | the form row and its commit | +45 |
| `app/tests/tst_source_silence_watch.cpp` (new), `app/tests/CMakeLists.txt` | AC1, AC2 | +150 |
| `tests/integration/test_no_data_alarm.py` (new) | AC3 to AC5, AC7, AC8 | +170 |
| `doc/help/Aural-Alerts.md`, `Project-Editor.md`, `API-Reference.md` | the option, the point kind, the property | +30 |
| `doc/claude/architecture/dashboard.md` | the watch, its tick, the point kind | +12 |
| `app/rcc/ai/skills/alarms.md` | the option, for the assistant | +6 |
| **Total** | code 412 / tests 320 / docs 48 | **+780** |

`AlarmAnnunciator.cpp` is 1,485 lines today, 15 under the translation-unit cap, which is why
the new members get their own file. `app/rcc/api/api-schema.json` changes with the source
property and can only be written by a built binary.

### Hotpath & threading impact

- **Touches the hotpath?** No. The frame reader and the stream worker already count what they
  deliver. `sourceActivity()` reads those plain counters from the GUI thread once a second,
  the documented deviation `linkStats()` already relies on, and must never be called on the
  frame path. Benchmark plan: AC9, expected unchanged.
- **New cross-thread signal/slot?** No.
- **New input to a cached hotpath flag?** No.
- **Timestamp ownership** — unchanged. The watch times silence with the GUI thread's clock; it
  stamps no sample.

### Data model, API and UI

- Project file: optional source key `noDataTimeout` (seconds, double), written only when above
  zero. No schema version bump; an older version ignores the key and does not alarm.
- API: the property joins `project.source.getConfig`, `setProperty`, `setProperties` and
  `update`. `alarms.state` reports `kind: "source"` for the new points. No new command.
- Editor: one float field on the source form, range 0 to 86400.
- Point identity: `PointKey{PointKind::Source, sourceId}`; title is the source title, channel
  is Alarms, label is *No data*.

### Tradeoffs

| Decision | Options | Chosen + why |
|----------|---------|--------------|
| Scope of the limit | per source / per project / per dataset | Per source: it is the unit that goes quiet, and sources in one project have different rates. |
| Default | off / automatic | Off: an existing project must not gain an alarm on upgrade. |
| Start of the count | first delivery / link open | Link open: an operator who set a limit expects "connected and nothing arrives" to alarm too. |
| Priority | Caution / Warning / selectable | Caution, fixed: one setting less. Decided by the maintainer. |
| Sampling | 1 Hz health tick / own timer at 10 Hz | 1 Hz: the tick exists, and one second on top of a limit measured in seconds is within R5. |
| Dropped link | hold the point / remove it | Remove: the link-closed handling already speaks for a dead link, and a held "no data" point would sound for a link nobody can receive on. |

### Risks

- **Source id against device id.** The reader table is keyed by device id. The design assumes
  it equals the source id in a multi-source project; `/ss-implement` confirms that before the
  first task and amends this spec if it does not hold.
- **Kind exhaustiveness.** Code that treats "not a band point" as "a notification point" (the
  API string is a two-way choice today, the tracker reap filters on band) must be checked for
  the third kind.
- **Event-driven sources.** A source that legitimately sends once a minute alarms with a
  10 s limit. The option text must say what it does.
- **Reconfiguration mid-session.** A changed parser or framing recreates the reader; the count
  restarts (AC2) so the alarm is delayed by up to one limit, never raised falsely.
- **Paused polling drivers.** Not checked: whether a polled driver stops counting while the
  application is busy. If it does, a long stall of the application could raise the alarm.

### Tests

- AC1, AC2: `app/tests/tst_source_silence_watch.cpp`, run by the maintainer through `ctest`.
- AC3 to AC5, AC7, AC8: `tests/integration/test_no_data_alarm.py` against a running app.
- AC6: the maintainer, with an audio source.
- AC9: `--headless --benchmark-hotpath --min-fps 256000` on a build of this change.
- AC10: `tests/integration/test_aural_alerts.py`.

## Open Questions

Decided by the maintainer on 2026-12-28:

- The limit is seconds only, off by default. No automatic setting.
- The priority is fixed at Caution.

Still open, with the default this spec takes:

- Should a widget showing a dataset of a silent source mark it, the way a face parks its needle
  on an invalid sample? Recommendation: a separate spec, since it touches every widget.

## Amendment 1 — found while implementing (2026-12-28), awaits re-confirmation

The code for this spec is in the tree. It was not compiled and not run: this machine has no
compile database and no compiler, and no application was running. Three things differ from
the approved text, which is why the status is back at `draft`:

- **The API cannot write the limit in a free build (R10, R12).** The Design said the property
  "joins `project.source.getConfig`, `setProperty`, `setProperties` and `update`". That was
  wrong about the code: `setProperty` and `setProperties` set a driver's connection settings,
  not source fields, and `project.source.update` is a Pro command. The implementation adds the
  field to `project.source.update` (Pro, range-checked) and to `project.source.list` (every
  build), and `getConfig` returns it through the serializer. In a free build the limit is set
  in the Project Editor or in the project file; the alarm itself is identical in every build.
  No gate was moved. The alternative, if a free-build API write is wanted, is to accept the
  field in `project.frameParser.update`, which works in every build and already takes a
  source id; that file is outside this spec's list.
- **Files.** `ProjectSources.cpp` and `ProjectLoader.cpp` needed no change: a source is read
  and written in `Frame.h`. Two files outside the table were touched: `core/Ui/CMakeLists.txt`
  (three lines registering the new files) and `MasterAnnunciator.qml` (one line: the panel's
  second column chose between two kinds and now shows the label for a source point).
  `IO::SourceActivity` also carries the two drop counters spec 0144 reads from the same
  accessor.
- **Size.** About +1,150 net lines against the approved +780 (1.48 times): the unit test is
  249 lines against an estimated 150, the integration test 302 against 170, and the five new
  files carry 100 lines of licence header.

Settled: the Risk "source id against device id" holds in project mode (the connection manager
creates one device per source, keyed by the source id). Not covered by a test: AC3's "the
notification is posted once" (the notification list is a Pro command) and AC6 (an audio
source). A source that flaps between silent and delivering posts one notification per
episode; band alarms have a 3 s cooldown and this has none.

**Open after the static review (2026-12-28).** Fixed there: the form field is bounded to 0 to
86,400, an edit is one undo step, and `project.source.update` refuses a `noDataTimeout` that
is not a number (it was read as 0, which turned the alarm off). Left open: the per-source
activity read takes a stream worker's block counter across threads without an atomic, as
`stream.getStatus` already does.
