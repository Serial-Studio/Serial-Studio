---
spec: 0148-portable-joystick-bindings
phase: tasks
updated: 2026-12-28
---

# Tasks 0148 — Portable joystick bindings and a device view for the Joysticks dialog

> **The ordered checklist.** `/ss-implement` decomposes the Design in [`spec.md`](./spec.md)
> into units that are small, ordered, and *individually verifiable*, works the list top to
> bottom and keeps the boxes current. No approval gate: the spec was the gate.

## Tasks

### T1 — Library: gamepad layout in the SDL backend (upstream clone)

- **Files:** `../../QJoysticks/src/QJoysticks/JoysticksCommon.h`, `SDL_Joysticks.h/.cpp`
- **Does:** Device record gains `gamepad`, `type`, `vendor`, `product`, `buttonsPresent`,
  `buttonLabels`. A device SDL knows as a gamepad reports gamepad axes and gamepad buttons and
  no hats; every other device is raw. `kGenericMapping` is deleted. Invariants: SDL stays
  behind `SDL_Joysticks.cpp`; no public field removed; one event source per input, never both.
- **Verify:** read-back; `clang-format --dry-run`. Not compiled (the maintainer builds).
- **Deps:** none
- [x] done

### T2 — Library: public getters, scripted gamepad, tests, README

- **Files:** `../../QJoysticks/src/QJoysticks.h/.cpp`, `ScriptedJoysticks.h/.cpp`,
  `tests/tst_qjoysticks.cpp`, `README.md`
- **Does:** `isGamepad`, `getType`, `getVendor`, `getProduct`, `hasButton`, `getButtonLabel`,
  static `gamepadAxisName` / `gamepadButtonName`; `attachGamepad`; AC4 cases and the name list.
- **Verify:** read-back; `clang-format --dry-run`.
- **Deps:** T1
- [x] done

### T3 — Vendor the library sources

- **Files:** `lib/QJoysticks/src/**`
- **Does:** Copies the changed upstream sources over the vendored ones, byte for byte. The
  version and `lib/VERSIONS.json` wait for the upstream tag (the maintainer's).
- **Verify:** `diff -r` against the upstream clone shows only the keyboard joystick missing.
- **Deps:** T2
- [x] done

### T4 — Binding: layout, names, JSON

- **Files:** `core/Core/DataModel/JoystickBinding.h/.cpp`, `FrameKeys.h`
- **Does:** `JoystickLayout`, the name tables, name-or-number JSON, `normalize`. Invariant: a
  number is never reinterpreted under the other layout; anything unknown reads back unbound.
- **Verify:** `code-verify.py --check`, `syntax-check.py`; the name table compared with SDL's
  own strings in the scratchpad.
- **Deps:** none
- [x] done

### T5 — Router: layouts must agree

- **Files:** `core/Ui/UI/Joysticks/JoystickRouter.h/.cpp`
- **Does:** `setSlotLayout`; every match and the rate tick require the binding's layout to be
  the slot's. Invariants: no joystick library, no control class, acts only through the port.
- **Verify:** `code-verify.py --check`, `syntax-check.py`.
- **Deps:** T4
- [x] done

### T6 — Editor rows

- **Files:** `core/Ui/ProjectEditor/EditorForms/OutputJoystickRows.h/.cpp`,
  `ProjectEditorItemIds.h`, `EditorCommit.cpp`
- **Does:** Layout row; named inputs for a Standard binding; the input titles both the editor
  and the dialog use.
- **Verify:** `code-verify.py --check`, `syntax-check.py`.
- **Deps:** T4
- [x] done

### T7 — Module: device facts, Learn, status

- **Files:** `core/Ui/UI/Joysticks/Joysticks.h/.cpp`
- **Does:** Each device carries its layout and hands it to the router; the `device` map for
  the view; Learn records the layout; input text and the mismatch status. Invariants: arming
  rules untouched; existing signal wiring unchanged apart from one new notify signal.
- **Verify:** `code-verify.py --check`, `syntax-check.py`.
- **Deps:** T3, T5, T6
- [x] done

### T8 — Dialog: device view

- **Files:** `app/qml/Dialogs/JoystickDeviceView.qml` (new), `app/qml/Dialogs/Joysticks.qml`,
  `app/CMakeLists.txt`
- **Does:** The view of R8; the dialog's Live Input section is replaced by it and the input
  column shows names.
- **Verify:** `code-verify.py --check`; `qmllint` if present.
- **Deps:** T7
- [x] done

### T9 — Tests

- **Files:** `app/tests/tst_joystick_binding.cpp`, `tst_joystick_router.cpp`,
  `tst_frame_serialization.cpp`
- **Does:** AC2, AC3 and the Serial Studio half of AC5.
- **Verify:** `code-verify.py --check`, `syntax-check.py`. Run by the maintainer after a build.
- **Deps:** T4, T5
- [x] done

### T10 — Docs and API text

- **Files:** `doc/help/Joysticks.md`, `app/rcc/ai/skills/output_widgets.md`,
  `doc/claude/architecture/dashboard.md`, `doc/claude/specs/0140-joystick-control/spec.md`,
  `core/Api/API/Handlers/ProjectUpdateCommands.cpp` (description string only)
- **Does:** Layouts, the device view, the mismatch status, the new JSON fields.
- **Verify:** `documentation-verify.py` on the help page; `code-verify.py --check`.
- **Deps:** T7
- [x] done

## Definition of Done

- [ ] Every acceptance criterion in `spec.md` is met and checked off there.
- [ ] `python scripts/code-verify.py --check` is clean on all changed files (no new errors).
- [ ] `qt-cpp-review` run on the C++ diff; findings addressed or noted.
- [ ] `ss-hotpath` checks pass / `--benchmark-hotpath` not regressed (if hotpath touched).
- [ ] Relevant `pytest` tests identified for the maintainer to run (listed in `spec.md`).
- [ ] `python scripts/sanitize-commit.py` run, only if a generator input changed.
- [ ] Diff is *what was asked, and only that* — no scope creep, no foreign files touched.
- [ ] `spec.md` status set to `done`.
