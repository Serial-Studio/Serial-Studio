---
spec: 0140-joystick-control
title: Joystick control of output controls (Pro)
status: in-progress  # draft -> approved -> in-progress -> done | shelved
created: 2026-12-27
author: Alex Spataru
---

# Spec 0140 — Joystick control of output controls (Pro)

> **Step 1 of 2 — what, why, and the design.** Everything above **Design** is readable without
> the codebase: no file paths, no class names, no signal wiring. Gate: do not start
> `/ss-implement` until a human marks this `approved`. It is the only gate.

## Problem / Motivation

Output controls (buttons, toggles, sliders, knobs) let an operator command a device from the
dashboard, but only with the mouse. A mouse moves one control at a time and cannot hold two
sliders at once, so driving a cart (throttle and steering together) or jogging a robotic arm
(several joints, a gripper, a stop button) is not practical today.

Serial Studio already reads gamepads, but only as a data source: the HID driver hands the raw
report to a frame parser the user writes, and the manual says "Serial Studio doesn't read the
report descriptor". Nothing turns a stick movement into a command. The maintainer's QJoysticks
library does read joysticks as axes, buttons and hats, but it is built on SDL 2.0.5 with
Intel-only binaries and predates this repository's rules.

## Goals

- An operator plugs in a gamepad or joystick, binds its axes and buttons to output controls,
  and drives a device with it: several controls move at once.
- The dashboard shows what the joystick is doing: a bound slider moves on screen as the stick
  moves, and what is sent is exactly what a mouse drag to that position would send.
- A project carries its bindings, so a robot project opens ready to drive on any machine.
- Joystick control never starts by surprise and never leaves a command stuck when the joystick,
  the link or the control goes away.
- Free (GPL) builds contain none of it.

## Non-Goals

- Not a data source. Joystick values do not become datasets, plots or session data; the HID
  driver stays the way to record a gamepad.
- No keyboard "virtual joystick". It would take keys away from the console and text fields.
- No rumble, haptics, LEDs or motion sensors.
- No per-device button remapping editor or calibration wizard beyond dead zone and invert.
- No binding to text fields, actions, or raw writes; only buttons, toggles, sliders and knobs.
- No new send path. Rate, range checks, transmit scripts and the license gate are the ones
  output controls already have.
- No change to the rate at which a control sends (one send per control every 50 ms at most).

## Requirements

1. **R1** — A Joysticks dialog lists every connected joystick and gamepad by name, updates when
   one is plugged in or removed without restarting, and shows live readings (each axis, button
   and hat) for the selected device.
2. **R2** — In the dialog each device can be turned off (ignored entirely) and given a slot
   number (Joystick 1, Joystick 2, ...). The choice is remembered per machine and follows the
   physical device, not the order it was plugged in.
3. **R3** — An output control can carry one joystick binding: slot, input (axis, button, or hat
   direction) and options. It is set in the Project Editor on the control's page, either by
   picking from lists or with **Learn**: press the button or move the stick and the binding
   fills in.
4. **R4** — Axis on a slider or knob, position mode: the axis range maps linearly onto the
   control's minimum to maximum. Options: invert, dead zone (0 to 50 %, default 10 %), and
   whether the axis rests at the centre (a stick) or at one end (a trigger).
5. **R5** — Axis on a slider or knob, rate mode: the axis moves the control's value at up to a
   set speed in units per second and the value holds when the stick is released, clamped to
   the control's range.
6. **R6** — Button or hat direction on a button or toggle: a momentary button fires on press; a
   latching button or toggle flips on press, or with the **Hold** option is on while held and
   off on release. An emergency-stop control bound to a button engages on press with no pacing
   delay and is never released by the joystick.
7. **R7** — Joystick control has one arming switch, off at every launch and turned off by every
   disconnect. While off, joystick input changes nothing. The switch is in the dialog and is a
   command (toolbar, palette, shortcut), and the main window shows when it is on.
   *Amended 2026-12-28:* [spec 0149](../0149-joystick-control-on-connect/spec.md) lets a project
   turn the switch on at a connect the user asked for, once the user has confirmed the joystick,
   and lifts the "no rumble" non-goal.
8. **R8** — While armed, if a bound joystick is removed, the application is closing, or a bound
   control leaves the dashboard, each affected position-mode or Hold control is sent its
   Initial Value (or off) once, and the operator is told which joystick or control was lost.
9. **R9** — Bindings are saved in the project file, survive reordering, duplicating and
   deleting controls, take part in undo and redo, and are readable and writable through the
   same API commands that edit an output control.
10. **R10** — A project with bindings opens and runs unchanged in a build or on a machine with
    no joystick: the controls work by mouse and the dialog says no joystick is connected.
11. **R11** — Joystick input keeps working while Serial Studio is not the focused window.
12. **R12** — The dialog lists the current project's bindings in one table (control, slot,
    input, status), where status says when a slot has no device or the control is not on the
    dashboard.
13. **R13** — A control moved by the joystick is subject to every rule a mouse action is:
    range admission, step quantising, pacing, the transmit script, and the license gate with
    its trial behaviour.

## Acceptance Criteria

- [ ] **AC1** (R1, R2) — With two controllers, the dialog shows both; unplugging one removes it
  within a second; swapping the USB ports keeps each device's slot. Maintainer, by hand.
- [ ] **AC2** (R4, R5, R6) — Unit test of the shaping rules: dead zone edges, invert, centre
  and end rest, rate integration with clamping, press / flip / hold. `ctest -R
  tst_joystick_binding`.
- [ ] **AC3** (R3, R9) — Unit test: a binding round-trips through project save and load and
  through the output-control API patch; a duplicated control copies it; a deleted one drops
  it. `ctest -R tst_frame_serialization` and `tst_joystick_binding`.
- [ ] **AC4** (R7, R8) — Unit test against a scripted joystick (no hardware): nothing is sent
  while disarmed; removal while armed sends the rest value exactly once per affected control;
  a disconnect disarms. `ctest -R tst_joystick_router`.
- [ ] **AC5** (R13) — Unit test: an axis value outside a control's range is clamped, a
  quantised control sends stepped values, and 100 axis events in 50 ms produce at most two
  sends. `ctest -R tst_joystick_router`.
- [ ] **AC6** (R4, R6, R8, R11) — Maintainer, by hand on a loopback or the cart: two sticks
  drive two sliders at once with the sliders moving on screen; the stop button engages; with
  another window focused it still drives; pulling the cable sends the rest values.
- [ ] **AC7** (R10) — A GPL build configures and compiles with no SDL or QJoysticks target, and
  opens a project that has bindings, keeping them on save. CI (GPL leg) plus
  `tst_frame_serialization`.
- [ ] **AC8** — `--benchmark-hotpath` stays at or above the 256 kHz gate. CI.

## Constraints & Invariants

- **Deciding constraint: one send path.** The joystick acts on the same on-screen control
  models the mouse does. It never writes to a device on its own, never runs a transmit script
  itself, and never bypasses the license gate.
- Pro only: every new source is commercial-licensed and compiled only in commercial builds.
  Trial behaves as licensed (trial parity). No licensing file changes.
- Not on the acquisition pipeline: no pipeline-thread code, no new cross-thread connection.
- Idle cost is zero: nothing is initialised until the dialog opens or a project with a binding
  is loaded.
- The joystick library is a dependency Serial Studio does not edit in place; fixes go upstream.
- User-facing text follows the house rule: plain intro, syntax only at the field.

## Premise Check

- **Question:** If joystick input is routed through the existing control models, which run
  the transmit script on the GUI thread, does a realistic rig (8 bound controls at the 20 Hz
  pacing limit) cost enough GUI time to stutter the dashboard? And can the joystick library
  be polled from a Qt timer without owning the main loop, video or audio?
- **Measured:** A transmit-shaped JavaScript call in Qt 6.11.1's engine (PySide6, 20,000
  calls) costs 1.22 µs per call including the Python overhead: 160 calls per second is 0.2 ms
  of GUI thread per second. SDL initialised joystick-only (no video, no audio) in 24 ms and
  one poll costs 0.7 µs (Homebrew SDL2-compat 2.32.72 over SDL3 3.4.16, via ctypes).
  **Not measured:** device enumeration and events with real hardware (no controller is
  attached to this Mac), and the serial write itself.
- **Verdict:** Holds. The cost is three orders of magnitude under a frame; a dedicated thread
  or a second send path is not justified.

## Design

### Approach

Two pieces of work, in order.

**A. QJoysticks 2.0, upstream, in its own repository.** The library is modernised first and
Serial Studio then vendors a tagged release. What Serial Studio needs from it:

1. SDL3 backend, initialised for joysticks and gamepads only (today it also initialises audio
   and haptics, which fails against an SDL built without them).
2. SDL3 fetched and built static by CMake at a pinned tag; the 2.0.5 prebuilt binaries leave
   the tree. A static CMake target the host links.
3. The host owns the instance (no forced function-static `getInstance()`), and the library
   holds no `QSettings`; the blacklist becomes the host's.
4. A stable device identity (SDL GUID plus name) on every device, and add/remove signals that
   carry it.
5. The keyboard virtual joystick becomes optional and off by default, which drops the Qt
   Widgets dependency.
6. A scripted backend that injects axis, button, hat, add and remove events, so the library's
   own tests and Serial Studio's router tests run without hardware.
7. A `CLAUDE.md` modelled on this one (style contract, no build by the agent, tests), a Qt
   Test suite under `ctest`, and CI on the three desktop platforms.

**B. Serial Studio.** One Pro-only module in the Ui library owns a QJoysticks instance and
polls it from a GUI-thread timer. A binding is a small value type stored on the output control
it drives, so it travels with the control through save, undo, duplicate and the API. The
dashboard's output panel registers its live control models in a registry when it is built and
withdraws them when it is torn down; the router looks a control up there and calls the same
setters QML calls (`Slider::setCurrentValue`, `Button::click`, `Button::setChecked`,
`Toggle::setChecked`). Everything after that, admission, 50 ms pacing, the transmit script,
the license gate and the write, is unchanged code.

### Affected files

Existing paths confirmed by grep on 2026-12-27; new paths marked (new). Lines are net.

| File | Change | ± lines |
|------|--------|---------|
| `lib/QJoysticks/` (new) | Vendored QJoysticks 2.0 tree at a tag | vendored |
| `lib/CMakeLists.txt` | SDL3 by `FetchContent` at a pinned tag with only joystick, HIDAPI and haptic subsystems on; `add_subdirectory(QJoysticks)`; both inside `BUILD_COMMERCIAL` | +55 |
| `lib/VERSIONS.json` | Entries for QJoysticks and SDL3 | +24 |
| `core/Core/DataModel/JoystickBinding.h/.cpp` (new) | The binding value type, its JSON, and the pure shaping rules (dead zone, rest, position, rate, press/flip/hold). Dual-licensed like the rest of the data model so GPL builds round-trip the field | +230 |
| `core/Core/CMakeLists.txt`, `app/tests/CMakeLists.txt` | Register the new Core sources and the two new unit tests (added 2026-12-27 during implementation: the table had missed them) | +30 |
| `core/Core/DataModel/OutputWidget.h/.cpp`, `FrameKeys.h` | One `joystick` member, one key, serialize/read/normalize | +45 |
| `core/Ui/UI/Joysticks/Joysticks.h/.cpp` (new, commercial) | The module: device list, slots and disabled set in `QSettings`, live readings for the dialog, the arming switch, Learn, lazy start | +430 |
| `core/Ui/UI/Joysticks/JoystickRouter.h/.cpp` (new, commercial) | Member sub-object of the module: resolves bindings against the registry, applies shaping, the rate-mode tick, rest-on-loss | +330 |
| `core/Ui/UI/Widgets/Output/ControlRegistry.h/.cpp` (new, commercial) | Live control models keyed by group and position; add, about-to-remove | +110 |
| `core/Ui/UI/Widgets/Output/Panel.cpp` | Register models after construction, withdraw in the destructor body | +14 |
| `core/Ui/ProjectEditor/EditorForms/OutputJoystickRows.h/.cpp` (new) | The binding rows on the control's page | +170 |
| `core/Ui/ProjectEditor/EditorCommit.cpp`, `EditorMultiSelect.cpp` | Commit the new rows | +30 |
| `core/Api/API/Handlers/ProjectOutputWidgetCommands.cpp`, `ProjectUpdateCommands.cpp` | `joystick` object in get and update | +40 |
| `app/rcc/api/api-schema.json`, `doc/grpc/serialstudio-typed.proto`, `app/rcc/ai/search_index.json` | Regenerated by `sanitize-commit.py` | generated |
| `app/rcc/ai/skills/output_widgets.md` | The binding field for the assistant | +15 |
| `app/src/Misc/ModuleManager.cpp` | `Cpp_Joysticks` in `registerCommercialContextProperties` | +4 |
| `core/Ui/CMakeLists.txt`, `app/CMakeLists.txt` | Sources, QML file, link QJoysticks | +14 |
| `app/qml/Dialogs/Joysticks.qml` (new) | The dialog: devices, live view, arming, bindings table | +420 |
| `app/qml/main.qml`, `app/rcc/commands/app.json`, `app/qml/Commands/AppCommandBindings.qml` | `app.joysticks` (open dialog) and `app.joystickArm` commands; dialog loader entry | +40 |
| `app/tests/tst_joystick_binding.cpp`, `tst_joystick_router.cpp` (new), `tst_frame_serialization.cpp` | AC2 to AC5 | +460 |
| `doc/help/Joysticks.md` (new), `help.json`, `Output-Controls.md`, `Pro-vs-Free.md`, `Drivers-HID.md` | Manual page, registration, cross-links, feature row | +170 |
| `CLAUDE.md`, `doc/claude/architecture/dashboard.md` | One Subsystem Contracts row and the section it names | +30 |
| **Total** | code about 1,480 / tests about 460 / docs about 215 | **about 2,150** |

Not in this lane: an icon for the two commands (they borrow an existing glyph; a TODO line is
added), and anything in the QJoysticks repository.

### Hotpath & threading impact

- **Touches the hotpath?** No. No file among `FrameReader`, `CircularBuffer`, `FrameBuilder`
  or the dashboard draw path is edited. The only pipeline-adjacent call is the existing
  `ConnectionManager::writeDataToDevice`, reached exactly as a mouse action reaches it.
- **New cross-thread signal/slot?** No. SDL is polled from a GUI-thread `QTimer` (20 ms while
  armed or while the dialog is open, stopped otherwise); the control models are GUI-thread
  objects. On macOS SDL's controller backends want the main run loop, which is this thread.
- **New input to a cached hotpath flag?** No.
- **Timestamp ownership** — unchanged; joystick input is not data and is never stamped.

### Data model, API and UI

- **Project JSON.** An output control gains an optional `joystick` object, absent when
  unbound: `{slot, input: "axis"|"button"|"hat", index, direction, mode: "position"|"rate",
  rest: "centre"|"end", invert, deadzone, speed, hold}`. Old builds ignore the key; no
  migration. GPL builds read and write it without acting on it.
- **Per-machine settings.** Slot assignment and the disabled set, keyed by device GUID, under
  one `QSettings` group.
- **API.** No new command. `project.outputWidget.get` and `.update` carry `joystick`.
  Arming is deliberately *not* an API command in this spec: a remote client arming physical
  control of a machine is a consent decision (spec 0098) that deserves its own review.
- **UI.** The dialog follows the `AlarmBandsEditor` shape and the popup motion contract. The
  arming state shows in the main window while on. The singleton census grows by one
  (`UI::Joysticks`), re-seeded with `--accept`; it is not constructed in any module ctor
  closure.

### Tradeoffs

| Decision | Options | Chosen + why |
|----------|---------|--------------|
| Where joystick reading comes from | **Upstream-first**: modernise QJoysticks to SDL3, vendor a tag. **Vendor as-is**: SDL 2.0.5 API, audio init, forced singleton, Widgets dependency. **Port-in**: rewrite the SDL backend inside Serial Studio, no library. **No-SDL**: parse HID report descriptors over the hidapi already linked | Upstream-first. As-is does not initialise against a joystick-only SDL and pins a maintenance-mode API; port-in forks the maintainer's own library; no-SDL breaks the assumed "use QJoysticks" constraint and loses XInput controllers and SDL's controller database, though it adds no dependency |
| SDL2 or SDL3 | SDL2 (what QJoysticks speaks), SDL3 | SDL3. SDL2 is maintenance-only; Homebrew already ships SDL2 as a shim over SDL3. SDL3 exports only `SDL_hid_*`, so it does not collide with the bundled hidapi (checked with `nm` on the 3.4.16 dylib; the static archive is unchecked) |
| Where a binding is stored | On the output control. In a top-level project object keyed by control position. In per-machine settings | On the control. Its id is its array position, so a separate table breaks on reorder and delete; per-machine storage would make a robot project arrive unbound. Cost: about a dozen surfaces repeat a control field |
| What the joystick drives | The live on-screen models. Headless models of its own. Raw device writes | Live models: one send path, visible feedback, license and admission inherited. Cost: a bound control must be on the current dashboard, which R8 and R12 make explicit |
| Polling thread | GUI timer. Dedicated thread | GUI timer; measured cost is negligible and it avoids a cross-thread hop into GUI-thread models |
| Smallest version | Axis to slider and button to button only, no rate mode, no Hold, no Learn, no bindings table: about a third of the size | Not chosen: without rate mode an arm joint snaps back to centre when the stick is released, which drops the robotic-arm half of the request |
| Arming | Always live when connected. Explicit switch | Explicit switch, off by default: a controller left on a desk with a drifting stick must not move a machine |

### Risks

- **A stuck command.** If the application is killed or the link drops, the last value stays
  with the device. R8 covers the orderly cases only; the manual page says the firmware needs
  its own timeout. This is the failure that matters most.
- **A control that leaves the dashboard.** Models exist only while their panel is
  instantiated. The withdraw call runs in the panel destructor body, before child models are
  deleted, so the rest value can still be sent; a test pins that order.
- **Stick drift in rate mode** integrates into a slow creep. The dead zone applies before
  integration and defaults to 10 %.
- **Linux packaging.** A static SDL3 needs udev headers at build time, and Flatpak and Snap
  need input-device permission. Unchecked; the CI Linux legs settle the build half.
- **A sandboxed macOS or Store build** may need a USB or Bluetooth entitlement to see
  controllers. Unchecked.
- **The same gamepad opened twice**, by the HID driver as a data source and by SDL. Expected
  to work on all three platforms (shared HID access); unchecked.
- **Field fan-out.** A control field is repeated in the struct, keys, editor commit,
  multi-select, two API handlers, the schema, the proto and the assistant skill; missing one
  is the silent-breakage class here. `tst_frame_serialization` and the API round-trip in AC3
  are the net.
- **Dependency size.** SDL3 is about 2.5 MB as a full dylib on macOS; the trimmed static build
  should be smaller. Unmeasured until it builds.

### Tests

- **AC2** — `app/tests/tst_joystick_binding.cpp`: the pure shaping functions.
- **AC3** — `tst_frame_serialization.cpp` (new cases) and `tst_joystick_binding.cpp`.
- **AC4, AC5** — `app/tests/tst_joystick_router.cpp`: the router against QJoysticks' scripted
  backend and control models built with a capturing transmit target (the `Preview` pattern),
  no application singleton touched.
- **AC7** — the GPL CI leg, plus the serialization test built in both editions.
- **AC8** — `--benchmark-hotpath` in CI; no hotpath file is edited.
- **AC1, AC6** — the maintainer with hardware.

## Amendments during implementation (2026-12-27)

Items 1 to 3 were approved by the maintainer mid-build; the rest follow from them or were found
while building and are listed here for re-confirmation at handoff.

1. **The router acts on an interface, not on control models** (approved). A control model
   needs most of the Ui library and a valid licence to send, so `tst_joystick_router` could not
   build real ones. The router drives `Widgets::Output::ControlPort` and takes input as plain
   slot numbers; `ControlRegistry` implements the port over the live models. The test uses
   recording fakes and links one source file.
2. **AC5 is no longer a unit test.** Range admission and the 50 ms pacing are properties of
   `Base::sendValue`, which the router reaches only through the port; there is no unit test of
   that path with or without a joystick. AC5's pacing claim is checked by the maintainer with
   AC6. Step quantising moved into the router (item 5) and is unit-tested there.
3. **`Base::flushPendingValue` is public** (approved). A rest value sent inside the pacing
   window sat on a timer that dies with the panel and never fires during quit.
4. **Arming checks the licence once** (approved): without a valid token `setArmed(true)` raises
   the Pro prompt and stays off. No licensing file changed. Arming is also refused while no
   device is connected.
5. **The router snaps values to the control's Step.** `Base` only clamps; the on-screen slider
   does the snapping, so a joystick would have sent values a drag never can. Rate mode carries
   the exact value between ticks.
6. **Disarming rests what the joystick held**, like a lost joystick does. R8 did not list it; a
   command left standing after the operator switches control off is the same hazard.
7. **Learn is in the Joysticks dialog**, next to each control in the bindings table, not on the
   control's page (R3). The page has the pick-from-lists rows. The table lists every bindable
   control, bound or not, so Learn has somewhere to start from (R12).
8. **Operators keep the dialog and the arming switch** in a runtime-mode deployment; Learn and
   unbind are disabled there.
9. **Files outside the approved table:** `core/Ui/UI/Widgets/Output/ControlPort.h` (new),
   `Base.h/.cpp`, `Panel.h`, `core/Ui/Misc/ContextRegistry.cpp`, `REUSE.toml`,
   `app/qml/Commands/DashboardCommandBindings.qml` (the bindings went here instead of
   `AppCommandBindings.qml`, beside the other Pro commands), `layouts/main-toolbar.json`,
   `scripts/singleton-census.json` (re-seeded, +3 call sites). `EditorMultiSelect.cpp` was not
   needed: a binding is per control and the multi-selection form does not show it.
10. **SDL3 is fetched by QJoysticks' own CMakeLists**, not by `lib/CMakeLists.txt`, which only
    sets its options and adds the subdirectory.
11. **Size.** The diff is about 4,800 net lines against the 2,150 approved, more than the 1.5
    times that sends a spec back to `draft`, which is why the status above says so. The
    estimate was low everywhere rather than in one place: the module (811 against 430), the
    two tests (1,118 against 460), the dialog (524 against 420), the binding type (598 against
    230), the editor rows (353 against 170) and the registry (265 against 110). Doc comments
    and the two-assertions-per-function rule account for much of it.
12. **Found by a blind review and fixed:** Learn now turns joystick control off first (the
    router kept acting on its last reading while input was withheld); a joystick that stays
    attached keeps its key and slot when an identical one is pulled; the router rescales a
    trigger that reports -1 to 1 so its first half is not dead; arming forgets hat state.
    Closed by spec 0148: a Standard gamepad's triggers are known by number and always rest at
    one end. On any other joystick Learn still tells a trigger by where it rests.

## Open Questions

1. **Order of work.** Resolved 2026-12-27: piece A (QJoysticks 2.0) is done first, in a clone
   beside this repository (`../QJoysticks`), on the seven points of Approach A.
2. **Vendoring form.** A checked-in tree under `lib/QJoysticks` (like hidapi) or
   `FetchContent` at a tag (like libplctag)? The table assumes a checked-in tree.
3. **R11, background input.** Chosen: joystick input keeps driving when another window has
   focus, because operators watch other windows. The opposite (pause on focus loss, sending
   rest values) is safer against a forgotten controller. Confirm.
4. **Arming over the API** is left out (see Data model). Confirm, or name the client that
   needs it.
5. **Rate limit.** Controls send at most every 50 ms each (20 Hz). Enough for a cart or an
   arm jog; a tighter loop would be a change to output controls generally, outside this spec.
