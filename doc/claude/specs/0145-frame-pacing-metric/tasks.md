---
spec: 0145-frame-pacing-metric
phase: tasks
updated: 2026-12-28
---

# Tasks 0145 — Frame pacing metric

> **The ordered checklist.** `/ss-implement` decomposes the Design in [`spec.md`](./spec.md)
> into units that are small, ordered, and *individually verifiable*, works the list top to
> bottom and keeps the boxes current. No approval gate: the spec was the gate.

## Tasks

### T1 — The meter

- **Files:** `core/Ui/Misc/FramePacingMeter.h` (new)
- **Does:** Counters, the ten one-second buckets, `noteTick` / `noteUpdate` / `noteFrame`,
  `rotate`, `reset`, `total`, `recent`. Invariant: `noteFrame` runs on the render thread and
  touches atomics only; nothing allocates, locks or signals.
- **Verify:** `code-verify --check`; `tst_frame_pacing` (T4).
- **Deps:** none
- [x] done

### T2 — The wiring class

- **Files:** `core/Ui/Misc/FramePacing.h` / `.cpp` (new), `core/Ui/CMakeLists.txt`
- **Does:** `attach()` / `detach()`: the display timer, the bus's dashboard-updated tick, the
  link-open edge and the window's presented-frame signal. Invariants: the frame connection is
  direct and its functor owns the meter by shared pointer, so a frame in flight during
  `detach()` touches live memory; no window pointer outlives the window; no singleton reach.
- **Verify:** `code-verify --check`, `--singleton-census --check`, `layer-verify.py`.
- **Deps:** T1
- [x] done

### T3 — Status field and attach site

- **Files:** `core/Ui/ApiHandlers/DashboardHandler.h` / `.cpp`, `app/src/main.cpp`
- **Does:** `framePacing` in `dashboard.getStatus`; the launch file builds the object after
  the interface is loaded, attaches it to the main window (none when headless), binds it to
  the handler, and unbinds and detaches after the event loop returns. Invariant: the module
  construction order is untouched and the figures are pulled.
- **Verify:** `code-verify --check`; `tests/performance/test_frame_pacing.py`.
- **Deps:** T2
- [x] done

### T4 — Tests

- **Files:** `app/tests/tst_frame_pacing.cpp` (new), `app/tests/CMakeLists.txt`,
  `tests/performance/test_frame_pacing.py` (new)
- **Does:** AC1, AC2, the allocation half of AC6; AC3 and AC4.
- **Verify:** `ctest -R tst_frame_pacing`; `pytest tests/performance/test_frame_pacing.py -s`.
- **Deps:** T1, T3
- [x] done

### T5 — Docs

- **Files:** `doc/help/API-Reference.md`, `Threading-and-Timing.md`,
  `doc/claude/architecture/dashboard.md`
- **Does:** The fields, how to read them, the render-thread rule.
- **Verify:** `documentation-verify.py`, `claim-verify.py`.
- **Deps:** T3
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
