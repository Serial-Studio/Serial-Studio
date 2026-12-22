---
spec: 0137-startup-stall-evidence
phase: tasks
updated: 2026-12-22
---

# Tasks 0137 — Startup stall evidence and workspace-volume hardening

> **The ordered checklist.** `/ss-implement` decomposes the Design in [`spec.md`](./spec.md)
> into units that are small, ordered, and *individually verifiable*, works the list top to
> bottom and keeps the boxes current. No approval gate: the spec was the gate.

## Conventions

- One task = one focused, reviewable change. If a task touches >3 files or needs a paragraph
  to describe, split it.
- **Verify** is how *this* unit is confirmed before moving on — usually
  `python scripts/code-verify.py --check <files>`, plus a test or a read-back where one fits.
- **Deps** lists task IDs that must land first.
- Order so the tree compiles (conceptually) after each task where practical.

## Tasks

### T1 — Recorder core

- **Files:** `core/Core/StartupTrace.h`, `core/Core/StartupTrace.cpp`, `core/Core/CMakeLists.txt`
- **Does:** The stage table, `begin` / `step` / `Scope` / `finish` / `cancel`, the watchdog, the
  report writer with pruning, and the macOS self-sample. Invariants: all state is file-scope and
  constant-initialized (no function-static singleton, no Meyers guard); only the launching thread
  writes records; the watchdog reads through the published count and owns nothing the GUI thread
  owns; a scope outside a running start costs one atomic load.
- **Verify:** `code-verify.py --check` and `syntax-check.py` on both files; singleton census flat.
- **Deps:** none
- [x] done

### T2 — Recorder unit test

- **Files:** `app/tests/tst_startup_trace.cpp`, `app/tests/CMakeLists.txt`
- **Does:** AC1 and AC2: nesting, sequential steps, the record bound, no-op after finish and off
  thread, a stuck report before finish, final durations after it, five reports kept.
- **Verify:** `code-verify.py --check`; `syntax-check.py` (a SKIP is expected until the maintainer
  reconfigures, since the target is new). `ctest -R tst_startup_trace` is the maintainer's.
- **Deps:** T1
- [x] done

### T3 — Launch wiring

- **Files:** `app/src/main.cpp`
- **Does:** `begin` under the same condition as the crash tracker's startup mark, sequential
  steps, the first-frame hook (event-loop start when headless), `cancel` on every other exit, and
  one on-demand Problem Center run after a slow finish or a workspace fallback. Invariant: no
  change to the order of any existing statement.
- **Verify:** `code-verify.py --check` and `syntax-check.py` on `main.cpp`.
- **Deps:** T1, T6, T8
- [x] done

### T4 — Stage scopes in the callees

- **Files:** `core/Ui/Misc/CommonFonts.cpp`, `core/Ui/Misc/Extensions/ExtensionInstaller.cpp`,
  `core/Ui/UI/WidgetExtensions.cpp`, `core/Pipeline/AppState.cpp`
- **Does:** One scope each (fonts, extension manifest, widget scan, project restore). Invariant:
  a scope reaches no singleton, so no constructor closure gains an edge.
- **Verify:** `code-verify.py --check` and `syntax-check.py` on the four files.
- **Deps:** T1
- [x] done

### T5 — Stage scopes in the device drivers

- **Files:** `core/Devices/IO/Drivers/HID.cpp`, `core/Devices/IO/Drivers/USB.cpp`,
  `core/Devices/IO/Drivers/Audio/AudioDeviceCatalog.cpp`
- **Does:** One scope around each device enumeration. Invariant: these functions also run on
  timers after startup, where the scope must be one atomic load and nothing else.
- **Verify:** `code-verify.py --check` and `syntax-check.py` on the three files.
- **Deps:** T1
- [x] done

### T6 — Workspace fallback is recorded

- **Files:** `core/Core/WorkspaceManager.h`, `core/Core/WorkspaceManager.cpp`,
  `app/tests/tst_workspace_fallback.cpp`, `app/tests/CMakeLists.txt`
- **Does:** `usingFallback()` and `configuredPath()`, set where the constructor already falls
  back, plus the constructor's stage scope and the AC6 unit. Invariant: this constructor runs
  ahead of the pinned order, so it reaches only Qt and the recorder; the stored setting is never
  rewritten by a fallback.
- **Verify:** `code-verify.py --check` and `syntax-check.py`; `ctest -R tst_workspace_fallback`
  is the maintainer's.
- **Deps:** T1
- [x] done

### T7 — Theme choice survives a missing extension

- **Files:** `core/Ui/Misc/ThemeCatalog.h`, `core/Ui/Misc/ThemeCatalog.cpp`,
  `core/Ui/Misc/ThemeManager.cpp`, `app/tests/tst_theme_catalog.cpp`
- **Does:** `startupSelection()` returns the index to apply and whether to persist it; the
  manager applies a missing saved theme without writing the setting, and gains its stage scope.
  Invariant: `ThemeManager` is pre-root code, so no new singleton reach; the legacy index
  migration keeps its exact behaviour, including removing the old key.
- **Verify:** `code-verify.py --check` and `syntax-check.py`; `ctest -R tst_theme_catalog` is the
  maintainer's (the target exists, so it runs once rebuilt).
- **Deps:** T1
- [x] done

### T8 — Problem Center checkers

- **Files:** `core/Ui/Misc/Problems/StartupCheckers.h`, `core/Ui/Misc/Problems/StartupCheckers.cpp`,
  `core/Ui/Misc/ProblemCenter.cpp`, `core/Ui/CMakeLists.txt`
- **Does:** `startup.slow` (Info) and `startup.workspace-fallback` (Warning), registered beside
  the existing checker families. Invariant: checkers are pulled, they read state and push nothing.
- **Verify:** `code-verify.py --check` and `syntax-check.py`.
- **Deps:** T1, T6
- [x] done

### T9 — Documentation

- **Files:** `doc/claude/architecture/startup.md`, `doc/claude/common-mistakes.md`,
  `doc/help/Troubleshooting.md`
- **Does:** The "Startup Trace" section, the pointer from "Diagnosing a GUI Stall", and the
  user-facing troubleshooting entry.
- **Verify:** `claim-verify.py` on the AI-facing files, `documentation-verify.py` on the help page.
- **Deps:** T1 to T8
- [x] done

## Definition of Done

- [ ] Every acceptance criterion in `spec.md` is met and checked off there.
- [x] `python scripts/code-verify.py --check` is clean on all changed files (no new errors).
- [x] `qt-cpp-review` run on the C++ diff; findings addressed or noted.
- [ ] `ss-hotpath` checks pass / `--benchmark-hotpath` not regressed (if hotpath touched).
- [x] Relevant `pytest` tests identified for the maintainer to run (listed in `spec.md`).
- [x] `python scripts/sanitize-commit.py` run, only if a generator input changed.
- [x] Diff is *what was asked, and only that* — no scope creep, no foreign files touched.
- [ ] `spec.md` status set to `done`.
