---
spec: 0150-replay-image-view
title: Replay shows the pictures a session recorded
status: done            # draft -> approved -> in-progress -> done | shelved
created: 2026-12-29
author: Alex Spataru
---

# Spec 0150 — Replay shows the pictures a session recorded

> **Step 1 of 2 — what, why, and the design.** Everything above **Design** is readable without
> the codebase: no file paths, no class names, no signal wiring. Gate: do not start
> `/ss-implement` until a human marks this `approved`. It is the only gate.
>
> Approved by the maintainer on 2026-12-29, in the message that asked for it, with every
> recommended answer below taken. Amended the same day at the maintainer's request: the picture
> also follows the scrub slider while it is dragged (R8); no advisor pass was run on the
> amendment.
>
> Closed on 2026-12-29: the maintainer built it, ran the tests and reported the replay working.

## Problem / Motivation

A Historian session stores every byte the device sent. For a device that sends pictures in its
byte stream, those pictures are therefore in the file: the Gamepad Flight Game session recorded on
2026-12-29 holds 50 MB of raw bytes for 26 seconds, almost all of it JPEG. Replay does not use
them. It plays the stored dataset values back through the dashboard, and the Image View, which
only listens to a connected device, stays empty for the whole replay.

The result is a replay that shows every gauge, plot and grid of the run and a blank rectangle
where the camera was. For the flight game, a camera rig or a vision sensor the picture is the
point of the recording.

## Goals

- Replaying a session that recorded a picture stream shows those pictures in the Image View, in
  step with the rest of the dashboard.
- Stopping on a moment (a seek, a step, a jump to a mark) shows the picture of that moment.
- Sessions already on disk gain this without being re-recorded.

## Non-Goals

- No change to what a session records or to the session file format.
- Replay does not parse the raw bytes into datasets again; dataset values still come from the
  stored values.
- No picture in the session explorer, in reports or in CSV export.
- Replay does not write picture files, even when Image View export is switched on.
- The console is not fed during replay.

## Requirements

1. **R1** — While a session plays, every Image View whose source recorded a picture stream shows
   the pictures, each no later than the dashboard frame that follows it in the recording.
2. **R2** — When replay comes to rest on a moment (seek, step, jump to a mark, opening at a
   mark), the Image View shows the last complete picture recorded at or before that moment, if
   one was recorded in the four seconds before it.
3. **R3** — A session with no recorded bytes, or recorded by a version without the raw byte
   table, replays exactly as it does today.
4. **R4** — With several sources, each Image View shows only the pictures of its own source.
5. **R5** — Replay never writes picture files.
6. **R6** — A replay with no Image View on the dashboard reads no raw bytes from the file.
7. **R7** — Live acquisition behaves as it does today: every picture is shown and exported.
8. **R8** — While the scrub slider is dragged, the Image View shows the last complete picture
   recorded at or before the slider's moment, if one was recorded in the second before it.

## Acceptance Criteria

- [x] **AC1** (R1, R4) — Replaying the 2026-12-29 Gamepad Flight Game session shows the cockpit
  picture moving with the instruments. Maintainer observation in the running app.
- [x] **AC2** (R2) — Pausing that replay and dragging the slider to the middle, then releasing
  it, shows a picture; stepping one frame forward and back keeps one on screen. Maintainer
  observation.
- [x] **AC3** (R2, R3) — The raw window read returns the rows after the start time up to and
  including the end time, in recorded order, keeps the newest rows when the byte cap is hit, and
  returns nothing for a file without the table. `ctest -R tst_session_raw_replay`.
- [x] **AC4** (R3) — Replaying a session of a project with no Image View behaves as before; the
  existing replay suites pass (`pytest tests/integration/test_session_export.py`, the session
  `ctest` units).
- [x] **AC5** (R5) — With Image View export on, a replay leaves the image export folder
  untouched. Maintainer observation.
- [x] **AC7** (R8) — Dragging the slider through that replay moves the picture with it, and the
  drag stays smooth. Maintainer observation.
- [x] **AC6** (R7) — A live run of the Gamepad Flight Game shows and exports pictures as before.
  Maintainer observation.

## Constraints & Invariants

- **Deciding constraint:** replay stays off the live device path. No virtual driver, no second
  parse of recorded frames; the picture bytes travel beside the replayed values, not through the
  frame pipeline.
- The 256 kHz acquisition gate is not touched: nothing here runs while a device is connected.
- Replay reads the session file read-only.
- The Historian and the Image View are both Pro; this adds no gating of its own.
- No new dependency, no new API command, no project file change.

## Premise Check

- **Question:** can the pictures be rebuilt from the recorded raw bytes alone, in order and on
  the session's time base, cheaply enough to do during playback?
- **Measured:** on the 2026-12-29 Gamepad Flight Game session (`raw_bytes`: 3,941 rows and
  26.4 MB for source 0, stamped 0 to 26.36 s; dataset blocks stamped 1.41 to 26.52 s, the same
  base), concatenating the rows in order and scanning for JPEG start and end markers yields 597
  pictures over 24.9 s (23.9 per second, 42 KB each), all 597 decodable, in 0.86 s of
  single-threaded Python including the decode. Reading is about 1 MB per second of replay.
- **Verdict:** holds. The stream is complete and ordered, the time bases match, and the read is
  small next to the picture decode the live path already pays.

## Design

### Approach

The session player gains a **raw replay tap**. Each time playback advances to a frame, the
player reads the `raw_bytes` rows stamped after the previous frame up to this one and emits them
per source; the Image View connects to that signal and feeds the bytes to the picture scanner it
already uses for a live driver. When replay comes to rest on a moment, the player tells
listeners to drop their partial state and re-emits the bytes of the four seconds before it
(capped at 8 MB, newest kept), so the scanner finds the last complete picture. A scrub tick does
the same with a smaller window, one second capped at 2 MB, because it runs at up to 30 Hz. During replay the
Image View decodes only the newest picture found per event-loop pass, so a re-seed that contains
a hundred pictures costs one decode. The read is skipped entirely when nothing is connected to
the signal.

Rejected: a virtual device that replays the bytes through the pipeline (every dataset would be
produced twice), and a forward-only tap (no picture at rest).

### Affected files

| File | Change | ± lines |
|------|--------|---------|
| `core/Storage/Sessions/Player/ReplayRawWindow.h` | New, header-only: the bounded window read over `raw_bytes` | +95 |
| `core/Storage/Sessions/Player/SessionDbReader.h/.cpp` | `readRawWindow()` forwarding to it on the player's connection | +25 |
| `core/Storage/Sessions/Player.h/.cpp` | Two signals, the cursor, `replayRawUpTo()` and `reseedRaw()`, called from playback, settle, step and close | +110 |
| `core/Ui/UI/Widgets/ImageView.h/.cpp` | Scanner exists without a driver; replay slots; `reset()` on the scanner; newest-only decode and no export during replay | +85 |
| `app/tests/tst_session_raw_replay.cpp` | New unit for the window read | +150 |
| `app/tests/CMakeLists.txt` | Register it | +12 |
| `doc/help/Historian.md` | Replay shows recorded pictures; what it still does not re-parse | +3 |
| `doc/claude/architecture/dashboard.md` | Image View's second byte source | +8 |
| **Total** | 315 code / 162 tests / 11 docs | **+488** |

### Hotpath & threading impact

- **Touches the hotpath?** No. `FrameReader`, `CircularBuffer`, `FrameBuilder` and the dashboard
  draw path are not edited. The tap runs on the GUI thread inside the player's own playback tick,
  which already runs a query per frame there.
- **New cross-thread signal/slot?** No. The player, the reader connection and the Image View all
  live on the GUI thread; the two new connections are direct, same-thread. The scanner's
  `frameReady` keeps its existing queued connection.
- **New input to a cached hotpath flag?** No.
- **Timestamp ownership** — the replayed chunks carry no meaningful capture time and nothing
  stamps or exports them; the Image View never reads a chunk's timestamp.

### Data model, API and UI

No `Keys::` addition, no schema change, no project JSON change, no API command, no QML change.
`Sessions::Player` gains `rawBytesReplayed(int deviceId, const IO::CapturedDataPtr&)` and
`rawReplayReset()`.

### Tradeoffs

| Decision | Options | Chosen + why |
|----------|---------|--------------|
| Where pictures come from | Recorded raw bytes / a picture table written at record time | Raw bytes: works for sessions already on disk and adds nothing to recording |
| Who scans for pictures | The player / the Image View's scanner | The Image View: it owns the per-widget framing settings (autodetect or manual markers) |
| Picture while dragging the slider | Every scrub tick / at rest only | Every tick, with a one-second, 2 MB window (amended): scrubbing is when the picture is wanted, and the newest-only decode makes a tick one read and one decode |
| Re-seed window | Fixed bytes / fixed time with a byte cap | Four seconds capped at 8 MB: covers a slow serial camera and bounds a fast one |
| Decoding during replay | Every picture / newest per event-loop pass | Newest: catch-up and re-seed deliver many pictures at once and only the last is seen |
| Picture at open | Re-seed on open / wait for play or seek | Wait: the dashboard widgets may not exist yet when the load finishes |
| Export during replay | Export / never | Never: the pictures were exported, if at all, when recorded |

### Risks

- A picture larger than the 8 MB cap, or one that took longer than four seconds to arrive, is not
  shown at rest; it appears once playback runs through it.
- `raw_bytes` stamps and dataset stamps share the session baseline but are taken at different
  points; a picture can lead or lag its instruments by the device's own latency, as it did live.
- The scanner is created even when no driver is connected; `onFrameReady` asserted a scanner
  before and still holds.
- Deleting or rebuilding the dashboard during replay destroys the Image View; the connections
  die with it.
- A picture that took longer than a second to arrive is not shown during the drag; it appears
  when the slider rests.
- The scrub tick's read is untimed in the app. On the premise recording it is about 1 MB.
- Uncompiled at hand-off: no compile database exists on this machine, so the maintainer's build
  is the first compile.

### Tests

- AC3: `app/tests/tst_session_raw_replay.cpp` (`ctest -R tst_session_raw_replay`).
- AC4: existing session `ctest` units and `tests/integration/test_session_export.py`.
- AC1, AC2, AC5, AC6, AC7: maintainer observations in the running app; no API surface exposes an
  Image View's frame count, so these have no automated check.

## Open Questions

- None. Taken as recommended: no picture at open, no export during replay. Pictures during the
  drag were first left out and then added by the amendment above.
