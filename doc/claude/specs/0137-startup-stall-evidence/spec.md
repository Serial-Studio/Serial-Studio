---
spec: 0137-startup-stall-evidence
title: Startup stall evidence and workspace-volume hardening
status: in-progress  # draft -> approved -> in-progress -> done | shelved
created: 2026-12-22
author: Alex Spataru
---

# Spec 0137 — Startup stall evidence and workspace-volume hardening

> **Step 1 of 2 — what, why, and the design.** Everything above **Design** is readable without
> the codebase: no file paths, no class names, no signal wiring. Gate: do not start
> `/ss-implement` until a human marks this `approved`. It is the only gate.

## Problem / Motivation

On 2026-12-22 the maintainer saw one very slow start on macOS. The workspace folder was on an
external drive, a theme extension had just been installed, and the theme had then been switched to
Millennium Dark. A reboot cleared it. It was the first such start in years of development, nobody
sampled the process while it was stuck, and it has not come back, so the cause is unknown.

The application records nothing about where startup time goes. Reading the source afterwards
produced five candidates (the workspace volume, the font system, the machine-fingerprint helper,
device enumeration, the theme itself) and could rule out only the last. The next slow start, on
this machine or a user's, would be exactly as undiagnosable. The same reading found two things that
go wrong today when the workspace volume is missing, both silent: the theme choice is overwritten
with the default, and recordings go to a temporary folder without a word to the user.

## Goals

- A slow start explains itself: afterwards there is a file that says which stage took the time.
- A start that never finishes, or is force-quit, leaves the same evidence.
- On macOS the evidence includes a stack sample, so a cause nobody anticipated is still named.
- A missing workspace volume costs the user neither their theme choice nor the knowledge of where
  their recordings went.
- A normal start behaves exactly as it does today.

## Non-Goals

- **A deadline on the workspace volume** (probe it, fall back to a temporary folder when it does
  not answer). A sleeping external drive needs several seconds to answer and is not broken; the
  fallback would move that session's recordings. Revisit when a report attributes a stall to the
  workspace volume.
- **Moving startup work off the main thread** (theme and extension scans, device enumeration, the
  machine fingerprint). The premise check below shows the scans cost nothing on a healthy volume,
  and the other two are unproven as causes.
- **Changing how the machine fingerprint is read.** It is a licensing surface; its worst case is
  already bounded at 3.5 s.
- **Recording Qt's "populating font family aliases" timing.** On macOS the stack sample shows it.
- **Changing how a force-quit start is counted** by the crash-recovery prompt.

## Requirements

1. **R1** — Every interactive and headless launch measures how long each named startup stage
   takes. On a normal start this adds less than one millisecond in total and writes nothing to
   disk.
2. **R2** — When a launch has not shown its first window frame after 10 seconds, a plain-text
   startup report is saved on the system disk, never in the workspace folder. It lists every stage
   with its start offset and duration, the application version and the operating system. It holds
   no file contents and no device data. The five newest reports are kept.
3. **R3** — The report is written while the start is still stuck, as soon as the 10 second mark
   passes, and names the stage in progress. It is completed with final durations when the start
   finishes. A start that is force-quit still leaves the report.
4. **R4** — On macOS a stuck start also saves a stack sample of the application beside the
   report, without any action from the user. Other systems save the report only.
5. **R5** — After a slow start, the Problem Center shows one informational entry: how long the
   start took, the slowest stage, and where the report is.
6. **R6** — When the saved theme comes from an extension that cannot be found at launch, the
   application starts with the default theme for that session and keeps the saved choice. The
   theme returns on the next launch that can find it.
7. **R7** — When the workspace folder cannot be used and the application falls back to a temporary
   folder, the Problem Center says so: it names both folders and states that this session's
   recordings and exports go to the temporary one.
8. **R8** — A start that takes under 10 seconds is unchanged: same construction order, same
   windows, no new prompt, no new file. The throughput benchmark and one-shot command-line runs
   start no watchdog and write no report.

## Acceptance Criteria

- [ ] **AC1** (R1, R8) — `ctest -R tst_startup_trace`: stages nest and close, sequential stages
  follow each other, the record count is bounded, and a stage opened after the start finished or
  from another thread records nothing.
- [ ] **AC2** (R2, R3) — `ctest -R tst_startup_trace`: with a 50 ms threshold and a test folder, a
  stage held for 200 ms yields a report that names it before the start finishes; after the finish
  the report holds final durations; six slow starts leave five reports.
- [ ] **AC3** (R2, R3, R5) — Maintainer: launch with `SS_STARTUP_STALL_MS=1`. A report exists
  under the application data folder and the Problem Center shows the informational entry.
- [ ] **AC4** (R4) — Maintainer, macOS, on both a local build and a notarized build: the same
  launch leaves a sample file beside the report that contains `com.apple.main-thread`.
- [ ] **AC5** (R6) — `ctest -R tst_theme_catalog`: a saved name the catalog lacks selects the
  default theme and reports "do not persist"; a saved name it has reports "persist"; the legacy
  index migration is unchanged.
- [ ] **AC6** (R7) — `ctest -R tst_workspace_fallback`: a workspace setting that cannot be
  created reports the fallback, names both folders, and leaves the stored setting untouched.
  Maintainer: point the workspace at an unplugged drive and see the Problem Center entry.
- [ ] **AC7** (R8) — CI: `--benchmark-hotpath` passes; `code-verify.py --check`, the singleton and
  TU censuses, `claim-verify.py` and `layer-verify.py` are flat.

## Constraints & Invariants

- **The deciding constraint: the cause is unknown, so nothing here may change what a normal start
  does.** Each change is either behaviour-neutral (R1 to R5) or reached only in a failure case
  that is already broken today (R6, R7).
- The pinned construction order is not edited, and no new function-static singleton is added.
- No licensing file is touched.
- No file at or over the 1500-line cap grows: the composition root is at 1501 lines, the extension
  manager at 1504, the audio driver at 1525.
- Nothing on the acquisition pipeline changes; the benchmark starts no extra thread.
- The report never goes to the workspace volume, which may be the thing that is stuck.
- No network access and no new dependency.

## Premise Check

- **Question:** Is the workspace I/O that runs before the first window expensive enough that
  restructuring it would fix a slow start, and can a single file call block long enough to explain
  one?
- **Measured:** On the maintainer's Windows machine, a script mirroring the startup pattern (root
  check, theme scan, extension manifest read, widget scan) on the real workspace took 0.12 to
  0.32 ms over three runs. One existence check on an unreachable network path took 21,028 ms the
  first time and 0.11 ms the second, because the system caches the failure.
- **Verdict:** The I/O is free when the volume answers and can block for tens of seconds when it
  does not. That kills the lazy and asynchronous scan alternatives and keeps the workspace volume
  as a plausible cause. It does not confirm it: the incident was on macOS with an external drive
  and cannot be reproduced or measured here. The maintainer decides whether to proceed on
  reasoning. R1 to R5 do not depend on the premise; they are the measurement.

## Design

### Approach

A small recorder in the lowest library keeps a fixed table of stage records (name, depth, start,
end) written only by the launching thread, and a watchdog thread that sleeps until the start
finishes or the threshold passes. Past the threshold the watchdog writes the report from the table
and, on macOS, spawns `/usr/bin/sample` on the process itself; it touches no Qt object the GUI
thread owns. Stages are opened by one-line scopes inside the constructors and functions that the
source reading named, and by sequential marks in `main.cpp`. The start is finished at the first
exposed window frame, or at event-loop start when headless. Two Problem Center checkers read the
recorder and the workspace manager on the existing pull model; the slow-start one is evaluated by
one on-demand run requested after a slow finish. This shape was chosen over a deadline or an
asynchronous start because it is the only one that cannot make a normal start worse.

The recorder's state is namespace-scope and constant-initialized (atomics and a fixed array), so
it adds no Meyers guard, no singleton-census entry and no reach from any module constructor
closure. A scope costs one relaxed atomic load once the start has finished, on a foreign thread,
or when the recorder was never started.

### Affected files

| File | Change | ± lines |
|------|--------|---------|
| `core/Core/StartupTrace.h` | New: `begin`, `step`, `Scope`, `finish`, `summary`, test seams for threshold and folder | +90 |
| `core/Core/StartupTrace.cpp` | New: record table, watchdog, report writer, pruning, macOS self-sample | +300 |
| `core/Core/CMakeLists.txt` | List the two files | +2 |
| `app/src/main.cpp` | `begin` (skipped for benchmark and early-exit CLI), sequential steps, first-frame hook, `finish` on every exit, on-demand Problem Center run after a slow finish | +40 |
| `core/Core/WorkspaceManager.h` | `usingFallback()`, `configuredPath()`, one member | +6 |
| `core/Core/WorkspaceManager.cpp` | Scope in the constructor, record the fallback | +14 |
| `core/Ui/Misc/CommonFonts.cpp` | Scope in the constructor | +2 |
| `core/Ui/Misc/ThemeManager.cpp` | Scope in the constructor; take the startup selection from the catalog and apply it without persisting when the saved theme is missing | +4 |
| `core/Ui/Misc/ThemeCatalog.h` | `startupSelection()` declaration and its result type | +10 |
| `core/Ui/Misc/ThemeCatalog.cpp` | `startupSelection()`: the saved-name and legacy-index logic moved out of the manager, plus the persist verdict | +30 |
| `core/Ui/Misc/Extensions/ExtensionInstaller.cpp` | Scope in `reload()` | +2 |
| `core/Ui/UI/WidgetExtensions.cpp` | Scope in `rescan()` | +2 |
| `core/Devices/IO/Drivers/HID.cpp` | Scope in the constructor | +2 |
| `core/Devices/IO/Drivers/USB.cpp` | Scope in the constructor | +2 |
| `core/Devices/IO/Drivers/Audio/AudioDeviceCatalog.cpp` | Scope around the device listing | +2 |
| `core/Pipeline/AppState.cpp` | Scope in `restoreLastProject()` | +2 |
| `core/Ui/Misc/Problems/StartupCheckers.h` | New: `registerAll()` | +30 |
| `core/Ui/Misc/Problems/StartupCheckers.cpp` | New: the slow-start and workspace-fallback checkers | +110 |
| `core/Ui/Misc/ProblemCenter.cpp` | Include and one `registerAll()` call | +2 |
| `core/Ui/CMakeLists.txt` | List the two files | +2 |
| `app/tests/tst_startup_trace.cpp` | New: AC1, AC2 | +190 |
| `app/tests/tst_workspace_fallback.cpp` | New: AC6 | +70 |
| `app/tests/tst_theme_catalog.cpp` | AC5 cases | +40 |
| `app/tests/CMakeLists.txt` | Register the two new units | +16 |
| `doc/claude/architecture/startup.md` | New section "Startup Trace": stages, threshold, report folder, the no-singleton rule | +25 |
| `doc/claude/common-mistakes.md` | "Diagnosing a GUI Stall": point at the report and sample for startup | +3 |
| `doc/help/Troubleshooting.md` | New entry: a slow start, where the report is, what to attach | +15 |
| **Total** | code +654 / tests +316 / docs +43 | **+1013** |

Not in the lane, by constraint: `app/src/Misc/ModuleManager.cpp`, `core/Ui/Misc/ExtensionManager.cpp`,
`core/Devices/IO/Drivers/Audio.cpp`, and everything under `app/src/Licensing/`.

### Hotpath & threading impact

- **Touches the hotpath?** No. No file among `FrameReader`, `CircularBuffer`, `FrameBuilder`,
  `Dashboard` or the span fast lane is edited. The benchmark root never calls `begin`, so it runs
  no watchdog and every scope is one atomic load that returns.
- **New cross-thread signal/slot?** No. The watchdog is a plain thread that reads the record table
  through an atomic count published after each slot is written, and writes a file. It is detached
  and works on by-value copies of its options; the one shared lock is a mutex that is never
  destroyed, and an exit hook ends the recording, so a process that leaves through `exit()`
  cannot hand it a dead static (amended: the approved text said "a shared pointer"). The
  on-demand Problem Center run after a slow finish is called on the GUI thread.
- **New input to a cached hotpath flag?** No.
- **Timestamp ownership** — unaffected. The recorder uses a steady clock for durations only and
  stamps no frame.

### Data model, API and UI

- No project schema change, no `Keys::` addition, no API command, no QML.
- One environment variable, `SS_STARTUP_STALL_MS`, overrides the 10 s threshold for AC3 and AC4.
- Report folder: `Diagnostics/` under the application's local data location, files named
  `startup-<UTC stamp>.txt` and `startup-<UTC stamp>.sample.txt`.
- Two Problem Center checker ids: `startup.slow` (Info) and `startup.workspace-fallback`
  (Warning), triggered on demand and on project change like `extension.catalog`.
- New translatable strings: the two findings' title, explanation and remedy.

### Tradeoffs

| Decision | Options | Chosen + why |
|----------|---------|--------------|
| What to build first | Recorder / deadline on the workspace / asynchronous start / timing line only | Recorder. The premise check shows the healthy-path I/O is free, and the other two change a start that works on the strength of a guess. |
| Watchdog and self-sample | With / without (about a third of the size, drops R3 and R4) | With. The stage list covers only causes found by reading the source, which this repository's own rule distrusts; the sample names the rest. |
| Composition-root stages | Add marks inside the pinned function / scopes inside the callees | Callees. The composition root is at the line cap and the pinned function is anchored; the report prints start offsets, so the time between the last scope and the first frame is still visible. Cost: licensing and QML load are not separate stages on Windows and Linux. |
| Threshold | 5 s / 10 s / configurable in settings | 10 s. A debug or sanitizer build can pass 5 s on a normal start; a setting is more surface than a once-in-years event earns. |
| Where the slow start is announced | A notification pushed at finish / a Problem Center checker | Checker. It is the existing pull model and needs no new UI. |
| Theme with a missing extension | Persist the default (today) / keep the saved name | Keep. Today an unplugged drive permanently resets the theme. A theme deleted by hand leaves a saved name that is never found, which is harmless. |
| Scope of this spec | Evidence only (R1 to R5) / evidence plus the two workspace fixes (R6, R7) | Both. R6 and R7 are small and independent; strike them to get evidence only. |

### Risks

- **Nothing in this change has been compiled.** The machine it was written on has no compile
  database, so `scripts/syntax-check.py` skipped every file. The sampler code is no longer
  platform-guarded at compile time (one `sampleSupported()` switch), so any build checks it. A
  line-by-line read against Qt 6.11 signatures found no error; that is a read, not a compile.
- **`/usr/bin/sample` may refuse a hardened-runtime, notarized build without elevation.**
  Unchecked. If it does, R4 is dropped and the text report stands; AC4 settles it.
- **A watchdog thread exists from launch to first frame.** It must never touch a GUI-owned Qt
  object; a mistake here is a startup crash on every machine. The unit test is where a thread
  sanitizer run would catch it (the test tier already carries `tsan.supp`); whether CI runs that
  tier under the sanitizer is unchecked.
- **`ThemeManager` and the workspace manager construct ahead of the pinned order** (the known
  pre-order exemption in `startup.md`). Their scopes must stay free of any singleton reach; the
  recorder's constant-initialized state is what makes that true.
- **A slow CI or sanitizer start writes a report and raises an Info finding.** An integration
  test that asserts an empty Problem Center on such a machine would fail. Unchecked whether one
  exists.
- **A force-quit during a stall is still counted as a crash**, and three in a row still raise the
  recovery prompt. Unchanged by this spec.

### Tests

- AC1, AC2 — `app/tests/tst_startup_trace.cpp`, run with `ctest`.
- AC5 — new cases in `app/tests/tst_theme_catalog.cpp`.
- AC6 — `app/tests/tst_workspace_fallback.cpp`, plus the maintainer's unplugged-drive check.
- AC3, AC4 — maintainer launches with `SS_STARTUP_STALL_MS=1`.
- AC7 — CI's `--benchmark-hotpath` gate and the linters.

## Amendment after implementation (2026-12-22)

The diff passed 1.5 times the approved size, so the spec went back to `draft`; the maintainer
re-confirmed it at the size below on 2026-12-22. It stays `in-progress` until a build has run
the checks under "Verification status".

### Size

| Part | Approved | Actual |
|------|----------|--------|
| `core/Core/StartupTrace.h/.cpp` | +390 | +810 |
| `core/Ui/Misc/Problems/StartupCheckers.h/.cpp` | +140 | +220 |
| `app/src/main.cpp` | +40 | +72 |
| Other code (workspace, themes, scopes, CMake) | +84 | +82 |
| Tests (three files and their registration) | +316 | +599 |
| Docs | +43 | +47 |
| **Total** | **+1013** | **+1830 (1.81x)** |

Where it went: each new file carries the 20-line licence block and a brief per function, which
the estimates left out; the recorder grew by the review fixes below; the tests cover four cases
the acceptance criteria did not ask for (a fast start writes nothing, a cancelled start is never
reported, the depth bound, the temporary redirect is not a fallback). `app/rcc/ai/search_index.json`
changed by one generated line.

### What differs from the approved design

- **First frame.** The QML root is an item, not a window, so the start ends at the first frame
  of any window that exists when the event loop starts, or on a 2 s timer when none draws (0
  when headless). The timer path ends the start at the moment the wait began, so the grace
  period is never counted.
- **Checker registration.** The family takes the Problem Center by reference and keeps it for
  `startupFinished()`, instead of reaching `instance()`: the singleton census stays flat.
- **Exits.** Command-line exits and the missing-shortcut-project exit cancel the recording;
  every other return finishes it; `exit()` from Qt's parser is covered by an exit hook.
- **Report writes are atomic and each one prunes**, so a failed final write keeps the stuck
  report and force-quit starts do not accumulate.
- **The legacy theme-index constant moved** from the theme manager into the catalog with the
  logic that uses it.

### Review (six blind read-only agents over the C++ diff)

Fixed: the exit path above; the non-atomic report write; pruning on the force-quit path; a stuck
report outliving a start that finished just under the threshold; the grace timer counted as
startup time; the fallback warning staying listed after the user picks a folder; two
timing-sensitive tests; both test registrations sitting outside the parser-only guard.

Left as they are, for the maintainer:

- **A modal prompt during the launch counts as startup time** (a corrupt last project, a missing
  shortcut project, the parser's error box on Windows). Left open past 10 s it produces a report
  and the informational entry. The report and the sample show the dialog, so the evidence is not
  wrong, only unwanted. A one-line `cancel()` in the central prompt function would end it; that
  file is outside this spec's list.
- **The new finding texts are not picked up by `lupdate`**: they go through the same helper
  pattern as the other three checker families, none of which is extracted. One decision for the
  whole "Problems" context.
- **`doc/help/Problem-Center.md` lists every checker id** and does not have the two new ones.
  Outside this spec's list.
- **On the fallback path the legacy-projects migration marks itself done** against the temporary
  folder, so a legacy folder on the absent drive is never migrated. Existing behaviour.
- Two bare `bool` parameters on file-local helpers, and `SS_ASSERT` inside two `noexcept`
  functions: style calls, not defects.

### Verification status

- **Checked:** `code-verify.py --check` clean on every changed file; clang-format 23.1.0 no
  drift; singleton census 802/802 and 409/409; TU census not grown; `claim-verify.py`,
  `layer-verify.py`, `documentation-verify.py` on the help page and `sanitize-commit.py` pass.
- **Unchecked, needs a build:** that it compiles; AC1, AC2, AC5 and AC6 (`ctest -R
  "tst_startup_trace|tst_workspace_fallback|tst_theme_catalog"`); AC3 and AC4 (a launch with
  `SS_STARTUP_STALL_MS=1`); the `--benchmark-hotpath` half of AC7.

## Open Questions

- Does `/usr/bin/sample` work on the notarized build without elevation? If the maintainer already
  knows it does not, R4 should be struck before approval.
- This spec is outside the fixed scope of spec 0136 (the 4.3.0 release). Does it land before or
  after that release?
- Is 10 seconds the right threshold?
- Should R6 and R7 stay, or should this spec be evidence only?
