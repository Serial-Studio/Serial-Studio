---
spec: 0145-frame-pacing-metric
title: A measured figure for dashboard frame pacing
status: draft     # draft -> approved -> in-progress -> done | shelved
created: 2026-12-28
author: Alex Spataru
---

# Spec 0145 — A measured figure for dashboard frame pacing

> **Step 1 of 2 — what, why, and the design.** Everything above **Design** is readable without
> the codebase: no file paths, no class names, no signal wiring. Gate: do not start
> `/ss-implement` until a human marks this `approved`. It is the only gate.

## Problem / Motivation

"The dashboard feels laggy" has no number behind it. The acquisition benchmark measures how
many frames per second the pipeline processes, and it is built to leave drawing out: it moves
the pipeline onto the interface thread, pumps the event loop every 16 ms so the dialog can
repaint, and subtracts the time spent in that pump from the result. The headless form that CI
runs has no window at all. So a change can keep every throughput gate green and still make the
dashboard miss refreshes.

The one place where pacing was stated as a requirement, spec 0097 ("the interface thread
breathes under pressure"), is checked by attaching a profiler by hand on one machine, and that
check is still open. Nothing in the application counts a late display tick or a frame that was
presented late, so neither a user report nor a regression can be given a figure.

## Goals

- The application reports how often its display tick ran late and how long a changed
  dashboard took to reach the screen.
- The figures are available for the last ten seconds and since the link opened.
- A test can read them through the API and fail a run that misses its target.
- Collecting them is always on and costs nothing measurable.

## Non-Goals

- No on-screen overlay, toolbar readout or new setting.
- No Problem Center finding; thresholds for "too slow" are left for after real numbers exist.
- No change to the acquisition benchmark, in the dialog or headless. Its dashboard phases stay
  informational and stay throughput figures.
- No per-widget cost breakdown and no profiler integration.
- No measurement of external dashboard windows or popped-out widgets in this version (Open
  Questions).
- No gate in CI: the CI benchmark has no window.

## Requirements

1. **R1 — Tick lateness.** The application counts display ticks, counts the ticks that
   arrived more than one and a half tick periods after the previous one, and keeps the longest
   interval between two ticks.
2. **R2 — Presentation latency.** For each display tick that changed what the dashboard
   shows, the application measures the time until the main window next presents a frame. It
   counts those measurements, counts the ones longer than two tick periods, and keeps the
   longest.
3. **R3 — Two windows of time.** Every figure is kept for the last ten seconds and as a total
   since the link opened. A reconnect starts the total again.
4. **R4 — Reading it.** The dashboard status the API returns carries the figures, the tick
   period they were judged against, and whether a window is being measured.
5. **R5 — No window.** A run without a dashboard window (headless) reports that nothing is
   being measured and returns zeros.
6. **R6 — Rate changes.** Changing the display refresh rate takes effect on the next tick;
   the judgement uses the period in force when each tick arrived.
7. **R7 — Idle is not late.** A dashboard that is not changing presents no frames, and that
   is not counted as lateness in R2. R1 still counts ticks, since the tick runs regardless.
8. **R8 — Cost.** Collecting the figures allocates nothing, takes no lock and emits no signal;
   the acquisition throughput gate is unaffected.
9. **R9 — Documented.** The API reference describes the fields, and the timing page of the
   manual tells a user how to read them when the dashboard looks slow.
10. **R10 — Build parity.** Identical in GPL and commercial builds.

## Acceptance Criteria

- [ ] **AC1 (R1, R3, R6)** — A unit test feeds the accumulator a synthetic series of tick
  times at 60 Hz with three long gaps: three late ticks, the right longest interval, the
  ten-second figures forgetting a gap once it is older than ten seconds, and the same series
  judged at 30 Hz giving zero late ticks.
- [ ] **AC2 (R2, R7)** — The same unit, with update and presented-frame times interleaved:
  latencies are measured only for ticks that had an update pending, a presented frame with
  nothing pending is ignored, and two updates before one frame count once from the first.
- [ ] **AC3 (R4)** — Integration: with a 1 kHz network source driving a project of ten plots,
  the dashboard status returns the figures, the tick count grows by about the refresh rate per
  second, and the presentation count is above zero.
- [ ] **AC4 (R5)** — Integration, headless: the status reports that nothing is measured.
- [ ] **AC5 (R1, R2)** — Maintainer observation: dragging the window edge for five seconds
  during AC3 raises the late-tick count; leaving the window alone for ten seconds brings the
  ten-second late share back near zero.
- [ ] **AC6 (R8)** — `--benchmark-hotpath --min-fps 256000` passes, and the unit shows the
  accumulator's recording calls do not allocate.
- [ ] **AC7 (R9)** — The documentation checks pass.
- [ ] **AC8 (motivating case)** — The pressure scenario of spec 0097 (30 time plots, one
  1 kHz source, 10 s range, 60 Hz) is run once on the maintainer's machine and its late-tick
  share and worst presentation latency are recorded in this spec as the first baseline.

## Constraints & Invariants

- **Deciding constraint:** the presented-frame notification arrives on the render thread. The
  code that handles it touches atomics and a monotonic clock only: no Qt object, no lock, no
  allocation, no logging.
- Nothing is added to the frame pipeline, and the display-tick handler itself is not edited;
  the measurement listens beside it.
- Figures are pulled. No signal carries them and nothing is posted when they change.
- The measurement never keeps a window alive or holds a pointer to one past its destruction.
- The composition root wires it; no library reaches for a window through a singleton.

## Premise Check

- **Question:** can the acquisition benchmark's dashboard phase produce a pacing figure? The
  first idea was to add the metric there, where CI could gate it.
- **Measured:** by reading the benchmark and the launch path; nothing was run. During a
  benchmark phase the pipeline objects are moved onto the interface thread and driven by a
  tight loop; the loop pumps the event loop every 16 ms and subtracts the pump time from the
  result, so any drawing done in the pump is discounted by design. The headless form selects
  the offscreen platform and runs the benchmark before the interface is built, so the display
  timer never starts and no window exists. A search of the application for a presented-frame
  or render-time measurement found four near misses and no counter: a single-shot hook that
  ends the startup trace, an HDR headroom sampler, the ring-drain budget timer, and the canvas
  widget's own paint timer.
- **Verdict:** the benchmark placement is dead: it has no honest frame to measure and CI has
  no window. The metric belongs in the live session, read through the API, and that is what
  this spec builds. The cost premise (always-on collection is free) is not measured without a
  build; it rests on the collection being a handful of atomic operations per tick and per
  frame, and AC6 checks it.

## Design

### Approach

A new class, `Misc::FramePacing`, holds the counters as relaxed atomics and a ring of ten
one-second buckets. Three inputs feed it: `noteTick()` from the display timer on the interface
thread, `noteUpdate()` from the dashboard's update notification on the same thread (which
stamps a pending time if none is pending), and `noteFrame()` from the main window's
presented-frame signal on the render thread, through a direct connection, which takes the
pending stamp with an atomic exchange and records the latency. The 1 Hz timer rotates the
bucket ring. The composition root creates the object after the main window exists, wires the
three inputs and hands a reference to the dashboard API handler, which serializes a snapshot
into the status it already returns.

Candidates considered:

- **Live counters read through the API** (chosen): above.
- **In the benchmark**: ruled out by the premise check.
- **Overlay**: a figure drawn in a corner of the window. Useful to a person, invisible to a
  test, and it adds a setting and a surface nobody asked for.
- **Tick lateness only**: R1 without R2. About a third of the size; drops presentation
  latency, so a render thread that falls behind while the interface thread keeps ticking goes
  unseen.

### Affected files

| File | Change | ± lines |
|------|--------|---------|
| `core/Ui/Misc/FramePacing.h` / `.cpp` (new) | counters, bucket ring, the three inputs, `snapshot()`, and `attach()` / `detach()`, which hold all the wiring: the display timer, the dashboard update, the window's presented-frame signal and the link-open edge | +215 |
| `app/src/Misc/ModuleManager.cpp` | one `attach()` call in `initializeQmlInterface()` once the main window exists, one `detach()` on shutdown | +8 |
| `core/Ui/ApiHandlers/DashboardHandler.h` / `.cpp` | a bound pointer to the pacing object; `framePacing` in `getStatus` | +40 |
| `app/tests/tst_frame_pacing.cpp` (new), `app/tests/CMakeLists.txt` | AC1, AC2, the allocation check of AC6 | +180 |
| `tests/performance/test_frame_pacing.py` (new) | AC3, AC4 | +80 |
| `doc/help/API-Reference.md`, `Threading-and-Timing.md` | the fields; how to read them | +25 |
| `doc/claude/architecture/dashboard.md` | the object, its three inputs, the render-thread rule | +14 |
| **Total** | code 263 / tests 260 / docs 39 | **+562** |

`ModuleManager.cpp` is 1,503 lines today, already past the translation-unit cap, so the
wiring body lives in the new class and the root gains two calls.

### Hotpath & threading impact

- **Touches the hotpath?** No frame-pipeline file is touched and the display-tick handler is
  not edited. The pacing object connects to the same display timer and the same update
  notification as existing listeners. Per tick it does one clock read and three atomic
  updates. Benchmark plan: AC6.
- **New cross-thread signal/slot?** Yes, one: the main window's presented-frame signal to
  `noteFrame()`, with `Qt::DirectConnection`, so the handler runs on the render thread. That
  is deliberate: a queued hop would measure the interface thread's backlog, not the frame.
  The handler is restricted as the deciding constraint states. The connection is captured and
  released before the window is destroyed.
- **New input to a cached hotpath flag?** No.
- **Timestamp ownership** — unchanged. The object times intervals with the monotonic clock
  and stamps no sample.

### Data model, API and UI

- `dashboard.getStatus` gains `framePacing`:
  `{ measured, periodMs, total: {ticks, lateTicks, worstTickMs, frames, lateFrames,
  worstFrameMs}, recent: { ...the same six, over the last ten seconds } }`.
- No new command, no setting, no project key, no QML.
- "Late" is fixed: a tick interval above 1.5 periods, a presentation latency above 2 periods.

### Tradeoffs

| Decision | Options | Chosen + why |
|----------|---------|--------------|
| What a late frame is | interval between presented frames / latency from a changed tick to the next frame | Latency: an idle dashboard presents nothing, and an interval rule would call that late. |
| Where the frame is observed | render thread, direct / interface thread, queued | Direct: the queued form measures the wrong thing when the interface thread is the one that is behind. |
| Surface | a field in the status / a new command | A field: the status is already the dashboard's pulled report, and a new command needs classification in three tables for no gain. |
| Reset | on link open / on request / never | On link open: a test connects, runs and reads. A reset command can come later if a need shows. |
| Recent window | ten one-second buckets / exponential average | Buckets: exact, and a spike leaves the window at a known time. |
| Home of the class | the Ui library / the composition root | Ui library, wired by the root: it needs a Quick window type, and the root already owns window wiring. |

### Risks

- **Render-thread discipline.** A later edit that adds a log line or touches a Qt object in
  the frame handler would run on the render thread. The header states the rule; the unit
  cannot enforce it.
- **Render loops differ.** With the basic render loop the presented-frame signal arrives on
  the interface thread; the direct connection still works and the figures mean the same.
  Not checked: the software backend and the remote-desktop case, where frames may be throttled
  by the platform and would read as late.
- **Bucket rotation race.** A frame recorded while the 1 Hz timer rotates the ring can land in
  the neighbouring bucket. The ten-second figures are off by at most one event; the totals are
  exact.
- **Window lifetime.** The main window can be recreated (a rendering backend change needs a
  restart today, so this is believed not to happen at runtime; not checked).
- **Translation-unit census.** The composition root's file is over the cap and still grows by
  eight lines. If the census ratchet refuses that, the two calls move to the launch file that
  already hooks the first presented frame.
- **Tick period rounding.** The display timer runs at whole milliseconds (16 ms at 60 Hz), so
  the period used for judgement is the timer's, not 1000 divided by the rate.

### Tests

- AC1, AC2, AC6 (allocation): `app/tests/tst_frame_pacing.cpp`, through `ctest`.
- AC3, AC4: `tests/performance/test_frame_pacing.py` against a running app.
- AC5, AC8: the maintainer.
- AC6 (gate): `--headless --benchmark-hotpath --min-fps 256000`.
- AC7: `scripts/documentation-verify.py`.

## Open Questions

Decided by the maintainer on 2026-12-28: the first version is the figures only, for the main
window, with no Problem Center finding. Both of these are follow-ups, not part of this spec:

- External dashboard windows, which is where operator deployments show the dashboard. Needs a
  decision on whether the figures are per window or the worst across windows.
- A Problem Center finding for a sustained high late share, with advice (lower the refresh
  rate, close plots), once AC8 gives a baseline to set a threshold from.

## Amendment 1 — found while implementing (2026-12-28), awaits re-confirmation

The code for this spec is in the tree. It was not compiled and not run: this machine has no
compile database and no compiler, and no application was running. The meter's arithmetic was
replayed against the unit test's expectations in a script port, which is not the same thing.
What differs from the approved text, which is why the status is back at `draft`:

- **Size.** About +1,370 net lines against the approved +562 (2.4 times). Code is about 660
  against 263 (the estimate had the meter and the wiring as one 215-line class; they are a
  270-line header and a 300-line class, a third of it license text and comment blocks), tests
  about 600 against 260, docs about 60 against 39.
- **Two classes, not one.** The counters live in `FramePacingMeter.h` (new, header-only, times
  passed in) so the unit test needs no window, no clock and no Quick library. `FramePacing`
  holds the wiring only.
- **Attached from the launch file, not the composition root.** The risk the spec named came
  true in a different way: the translation-unit census was not the obstacle, the singleton
  census was. Three `instance()` reaches from the root grew its total, which the ratchet
  refuses. The object now takes the timer and the bus from the root-bound services and the
  connection manager from the handler context, and is attached in `app/src/main.cpp`, which
  already hooks the first presented frame. `ModuleManager.cpp` is untouched. The census is at
  its baseline (805).
- **The update notification comes from the bus.** The dashboard's update signal is already
  republished as the bus's dashboard-updated tick (the one the mirror wakes on). Subscribing
  there keeps the class free of the dashboard type. Delivery is synchronous on the same thread.
- **A change nothing drew is not a late frame (extends R7).** As designed, a change stamped
  while the window is minimized, or on a view that redraws nothing, would wait for the next
  frame whenever it came and read as one enormous late frame. Two rules were added: a change is
  not timed while the window is unexposed, and a stamp no frame took within one second is
  replaced by the next change. Cost: a real stall of the renderer longer than a second is
  measured from a later change and reads shorter than it was; the tick figures still show it,
  since the interface thread blocks on the renderer.
- **The first tick after a rate change is counted and not judged.** Its interval straddles two
  timer periods, so judging it against either would be wrong. R6 said "takes effect on the next
  tick"; it takes effect on the one after.
- **Lifetime.** The frame handler is a functor that owns the meter through a shared pointer,
  so `detach()` needs no lock and no wait for the render thread.
- **Files outside the table:** `app/src/main.cpp` (+28, in place of `ModuleManager.cpp`),
  `core/Ui/Misc/FramePacingMeter.h` (new), `core/Ui/CMakeLists.txt` (3 lines).

Not checked: AC3 and AC4 against a running application, AC5 and AC8 (the maintainer's), AC6's
benchmark half, and whether the object name `main` is also the name of the window in an
operator deployment.

**Open after the static review (2026-12-28).** Not verified either way: a dashboard that is
receiving data but has nothing to repaint may swap no frame for a tick, and the next frame
would then count as late. Check with constant values on a plot-less dashboard before the
figure is quoted anywhere.
