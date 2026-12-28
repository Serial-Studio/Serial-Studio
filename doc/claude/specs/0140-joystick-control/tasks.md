---
spec: 0140-joystick-control
phase: tasks
updated: 2026-12-27
---

# Tasks 0140 — Joystick control of output controls (Pro)

> **The ordered checklist.** `/ss-implement` decomposes the Design in [`spec.md`](./spec.md)
> into units that are small, ordered, and *individually verifiable*, works the list top to
> bottom and keeps the boxes current. No approval gate: the spec was the gate.

Piece A of the spec (QJoysticks 2.0) is pushed to the QJoysticks repository as `6a3a99f`; its
CI is the first compile of that code. T6 waits for a green run and a tag.

## Tasks

### T1 — Binding value type and shaping rules

- **Files:** `core/Core/DataModel/JoystickBinding.h/.cpp` (new), `core/Core/CMakeLists.txt`,
  `app/tests/tst_joystick_binding.cpp` (new), `app/tests/CMakeLists.txt`
- **Does:** The binding struct, its JSON, `normalize`, and the pure rules: dead zone, centre
  and end rest, position and rate mapping, hat direction, press / flip / hold, rest value.
  Dual-licensed so a GPL build round-trips the field. An emergency stop is only ever engaged.
- **Verify:** `syntax-check.py` and `code-verify.py --check` on both sources; `ctest -R
  tst_joystick_binding` by the maintainer (AC2).
- **Deps:** none
- [x] done

### T2 — Binding field on the output control

- **Files:** `core/Core/DataModel/OutputWidget.h/.cpp`, `core/Core/DataModel/FrameKeys.h`,
  `app/tests/tst_frame_serialization.cpp`
- **Does:** One `joystick` member, one key written only when bound, read and normalized through
  the same two doors as every other field. A binding that does not fit the control type is
  dropped on normalize.
- **Verify:** syntax and lint; `ctest -R tst_frame_serialization` (AC3, AC7).
- **Deps:** T1
- [x] done

### T3 — API get and update carry the binding

- **Files:** `core/Api/API/Handlers/ProjectOutputWidgetCommands.cpp`,
  `core/Api/API/Handlers/ProjectUpdateCommands.cpp`
- **Does:** `joystick` object in `project.outputWidget.get` and `.update`; `null` or an empty
  object unbinds. No new command.
- **Verify:** syntax and lint; read-back of the patch path through `normalize`.
- **Deps:** T2
- [x] done

### T4 — Project Editor rows

- **Files:** `core/Ui/ProjectEditor/EditorForms/OutputJoystickRows.h/.cpp` (new),
  `core/Ui/ProjectEditor/EditorCommit.cpp`, `EditorMultiSelect.cpp`, `core/Ui/CMakeLists.txt`
- **Does:** The binding rows on the control's page, committed through the existing output
  control mutator so undo covers them (the `undo-scope-missing` lint is the check).
- **Verify:** syntax and lint.
- **Deps:** T2
- [x] done

### T5 — Live control registry

- **Files:** `core/Ui/UI/Widgets/Output/ControlRegistry.h/.cpp` (new),
  `core/Ui/UI/Widgets/Output/Panel.cpp`, `core/Ui/CMakeLists.txt`
- **Does:** Panels register their control models after construction and withdraw them in the
  destructor **body**, while the child models are still alive, so a rest value can still be
  sent. GUI thread only; no hotpath file.
- **Verify:** syntax and lint; T8 pins the withdraw order.
- **Deps:** T2
- [x] done

### T6 — Vendor QJoysticks and SDL3

- **Files:** `lib/QJoysticks/` (new), `lib/CMakeLists.txt`, `lib/VERSIONS.json`
- **Does:** The tagged QJoysticks tree and SDL3 by `FetchContent`, static, inside
  `BUILD_COMMERCIAL` only.
- **Verify:** the GPL CI leg has no SDL or QJoysticks target (AC7); the maintainer configures.
- **Deps:** QJoysticks CI green and a tag
- [x] done

### T7 — Joysticks module and router

- **Files:** `core/Ui/UI/Joysticks/Joysticks.h/.cpp`, `JoystickRouter.h/.cpp` (new, commercial)
- **Does:** Device list, slots and the disabled set in `QSettings`, live readings, the arming
  switch, Learn, lazy start; the router resolves bindings against the registry and calls the
  same setters QML calls. It never writes to a device and never runs a transmit script.
- **Verify:** syntax and lint; T8.
- **Deps:** T5, T6
- [x] done

### T8 — Router unit test

- **Files:** `app/tests/tst_joystick_router.cpp` (new), `app/tests/CMakeLists.txt`
- **Does:** AC4 and AC5 against `ScriptedJoysticks` and control models with a capturing
  transmit target. No application singleton.
- **Verify:** `ctest -R tst_joystick_router` by the maintainer.
- **Deps:** T7
- [x] done

### T9 — Composition root and build wiring

- **Files:** `app/src/Misc/ModuleManager.cpp`, `core/Ui/CMakeLists.txt`, `app/CMakeLists.txt`
- **Does:** `Cpp_Joysticks` in `registerCommercialContextProperties`. Not constructed in any
  module ctor closure and not added to `instantiateCoreModules()`; the singleton census grows
  by one and is re-seeded.
- **Verify:** syntax and lint; `code-verify.py --singleton-census`.
- **Deps:** T7
- [x] done

### T10 — Dialog and commands

- **Files:** `app/qml/Dialogs/Joysticks.qml` (new), `app/qml/main.qml`,
  `app/rcc/commands/app.json`, `app/qml/Commands/AppCommandBindings.qml`
- **Does:** The dialog (devices, live view, arming, bindings table) on the `AlarmBandsEditor`
  shape and the popup motion contract; `app.joysticks` and `app.joystickArm`.
- **Verify:** `code-verify.py --check`; the maintainer opens it (AC1, AC6).
- **Deps:** T9
- [x] done

### T11 — Manual, assistant skill, CLAUDE.md row

- **Files:** `doc/help/Joysticks.md` (new), `doc/help/help.json`, `Output-Controls.md`,
  `Pro-vs-Free.md`, `Drivers-HID.md`, `app/rcc/ai/skills/output_widgets.md`, `CLAUDE.md`,
  `doc/claude/architecture/dashboard.md`, `doc/claude/TODO.md`
- **Does:** The user page (with the firmware-timeout warning), cross-links, the trial-parity
  wording, and the subsystem contract row.
- **Verify:** `documentation-verify.py`.
- **Deps:** T10
- **Owed:** the `doc/claude/TODO.md` line (an icon for the two commands). The file was open in
  the maintainer's editor (`.TODO.md.swp`) and carries their own edits, so it was left alone.
- [x] done

### T12 — Regenerate schema surfaces

- **Files:** `app/rcc/api/api-schema.json`, `doc/grpc/serialstudio-typed.proto`,
  `app/rcc/ai/search_index.json`
- **Does:** `sanitize-commit.py`, only while none of the maintainer's own files are dirty.
- **Verify:** the generated diff mentions only `joystick`.
- **Deps:** T3, T11
- **Blocked 2026-12-27:** the maintainer's menu-bar work is dirty in the tree, and
  `CommandStrings.cpp` (also owed, for the two new commands) carries their edits.
- [ ] done

## Definition of Done

- [ ] Every acceptance criterion in `spec.md` is met and checked off there.
- [ ] `python scripts/code-verify.py --check` is clean on all changed files (no new errors).
- [ ] `qt-cpp-review` run on the C++ diff; findings addressed or noted.
- [ ] Hotpath untouched; `--benchmark-hotpath` in CI (AC8).
- [ ] Relevant tests identified for the maintainer to run (listed in `spec.md`).
- [ ] `python scripts/sanitize-commit.py` run, only if a generator input changed.
- [ ] Diff is *what was asked, and only that* — no scope creep, no foreign files touched.
- [ ] `spec.md` status set to `done`.
