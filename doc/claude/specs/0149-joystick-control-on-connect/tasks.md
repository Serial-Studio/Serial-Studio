---
spec: 0149-joystick-control-on-connect
phase: tasks
updated: 2026-12-28
---

# Tasks 0149 — Joystick Control that turns on when a project connects (Pro)

> **The ordered checklist.** Decomposed from the Design in [`spec.md`](./spec.md). "Verify"
> names what was run; nothing here was built, so every `ctest` and `pytest` is the maintainer's.

## Tasks

### T1 — The project setting

- **Files:** `core/Core/DataModel/FrameKeys.h`, `core/Pipeline/DataModel/ProjectModel.h/.cpp`,
  `core/Pipeline/DataModel/Project/ProjectLoader.cpp`, `ProjectPersistence.cpp`
- **Does:** `joystickControlOnConnect`, one undo step, written only when true.
- **Verify:** `syntax-check.py` ok, `code-verify.py --check` 0 errors.
- **Deps:** none
- [x] done

### T2 — The decision

- **Files:** `core/Ui/UI/Joysticks/JoystickOnConnect.h/.cpp`, `core/Ui/CMakeLists.txt`,
  `app/tests/tst_joystick_on_connect.cpp`, `app/tests/CMakeLists.txt`
- **Does:** Pure logic over plain data and a `QSettings`: request, verdict, confirmation, swap.
- **Verify:** `syntax-check.py` ok on the class; the test source has no compile entry.
- **Deps:** T1
- [x] done

### T3 — Wiring in the joystick module

- **Files:** `core/Ui/UI/Joysticks/Joysticks.h/.cpp`, `JoystickRouter.h/.cpp`,
  `app/tests/tst_joystick_router.cpp`
- **Does:** One arming door (`engage`) with the license check; only a hand's `setArmed` confirms;
  the request is marked inside `ConnectionAboutToOpen` and dies with a failed attempt; the
  verdict is read from a timer and the message box is queued, never inside `connectedChanged`
  or the device refresh; a disconnect still disarms; `restBound()` skips an emergency stop.
- **Verify:** `syntax-check.py` ok, `code-verify.py --check` 0 errors.
- **Deps:** T2
- [x] done

### T4 — The setting, the note and the dialog hook in QML

- **Files:** `app/qml/ProjectEditor/Views/ProjectView.qml`, `app/qml/Dialogs/Joysticks.qml`,
  `app/qml/main.qml`
- **Does:** The toggle (Pro builds), the line under the switch, `dialogRequested` opens the window.
- **Verify:** `code-verify.py --check` 0 errors.
- **Deps:** T3
- [x] done

### T5 — Rumble

- **Files:** `core/Ui/UI/Joysticks/JoystickRumble.h`, `Joysticks.h/.cpp`,
  `core/Ui/ApiHandlers/JoysticksHandler.h/.cpp`, `UiHandlers.cpp`, `core/Ui/CMakeLists.txt`,
  `core/Api/API/CommandCapabilities.cpp`, `SealedPolicy.cpp`, `app/rcc/ai/command_safety.json`,
  `app/qml/Dialogs/JoystickDeviceView.qml`, `app/tests/tst_joystick_rumble.cpp`
- **Does:** `joysticks.rumble`, refused while control is off, limited per joystick; disarming
  stops what a command started; **Test Rumble** skips both rules.
- **Verify:** `syntax-check.py` ok, `code-verify.py --check` 0 errors, tables stay sorted.
- **Deps:** T3
- [x] done

### T6 — Integration tests and documentation

- **Files:** `tests/integration/test_joystick_on_connect.py`, `test_joystick_rumble.py`,
  `doc/help/Joysticks.md`, `Operator-Deployments.md`, `API-Reference.md`,
  `doc/claude/architecture/dashboard.md`, `app/rcc/ai/skills/output_widgets.md`, specs 0140 and
  0148, `doc/claude/TODO.md`
- **Verify:** `documentation-verify.py` 0 findings, `claim-verify.py` 0 errors.
- **Deps:** T1 to T5
- [x] done

## Definition of Done

- [ ] Every acceptance criterion in `spec.md` is met and checked off there. Owed: a build, the
  `ctest` and `pytest` runs in `doc/claude/TODO.md`, and AC7, AC8, AC9, AC16 by hand.
- [x] `python scripts/code-verify.py --check` is clean on all changed files (no new errors).
- [x] C++ diff reviewed by a blind reviewer; findings addressed or noted.
- [x] Hotpath not touched.
- [x] Relevant `pytest` tests identified for the maintainer to run.
- [ ] `python scripts/sanitize-commit.py`: owed (`command_safety.json` and doc/help changed);
  not run while other people's files are dirty. `api-schema.json` needs `--dump-api-schema`.
- [x] Diff is what was asked, and only that.
- [ ] `spec.md` status set to `done`: stays `in-progress` until the owed runs pass.
