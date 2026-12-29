---
spec: 0148-portable-joystick-bindings
title: Portable joystick bindings and a device view for the Joysticks dialog (Pro)
status: in-progress  # draft -> approved -> in-progress -> done | shelved
created: 2026-12-28
author: Alex Spataru
---

# Spec 0148 — Portable joystick bindings and a device view for the Joysticks dialog (Pro)

> **Step 1 of 2 — what, why, and the design.** Everything above **Design** is readable without
> the codebase: no file paths, no class names, no signal wiring. Gate: do not start
> `/ss-implement` until a human marks this `approved`. It is the only gate.

## Problem / Motivation

Joystick control (spec 0140) saves a binding as a slot plus a number: "button 4 of Joystick 1".
For sticks and triggers on a gamepad that number is already the same everywhere, because the
joystick library reports them in a standard order. For buttons and the D-pad it is whatever
the operating system's driver assigns. On the maintainer's Mac an 8BitDo Ultimate 2 Wireless
reports Back as button 4, the left shoulder as button 9 and the D-pad as a hat; a pad on the
Windows XInput driver reports the left shoulder as button 4, Back as button 6. A project is
meant to "open ready to drive on any machine" (0140 goal), so a project that binds an
emergency stop to a button on one computer can fire a different physical button on another.

Devices that are not gamepads have the opposite problem. A flight stick, throttle quadrant or
wheel has no standard layout, yet today it is forced into the gamepad one. Read from the code
and not yet reproduced: a device with more than six axes loses the extra ones, and an axis that
lands in a trigger position is cut to half its travel.

The dialog adds to this. It shows "Axis 0", a row of numbered dots and a hat, so the operator
cannot tell which number is which physical button without pressing each one, and cannot see
whether a stick is centred, drifting or reaching full travel. The maintainer asked for a device
view in the style of hardwaretester.com/gamepad: name and identity on top, one tile per button
with its value, and a round plot per stick.

## Goals

- A binding made on a gamepad drives the same physical button, stick or trigger on Windows,
  macOS and Linux, and on a different gamepad of the standard shape.
- A binding never fires from an input it was not made for: a mismatch does nothing and says so.
- A flight stick, throttle or wheel reports every axis, button and hat it has, unaltered.
- The dialog names inputs the way the device does ("A", "Left Stick X", "D-pad Up") and shows
  each stick as a position in a circle.
- Learn sets a gamepad trigger up correctly without a manual fix.

## Non-Goals

- No remapping editor and no calibration wizard (0140 non-goal, unchanged).
- No bundled community mapping database. The table built into the joystick backend, plus the
  per-platform controller drivers, is what ships; a user with an unknown pad can still supply a
  mapping through the backend's standard environment variable.
- No circularity test (the "Avg Error" figure on the reference page). It grades stick hardware,
  which is not what an operator needs before driving a machine. See Tradeoffs.
- No rumble, battery level or connection type in the device view. *Amended 2026-12-28:*
  [spec 0149](../0149-joystick-control-on-connect/spec.md) adds a **Test Rumble** button and a
  rumble command.
- No change to arming, the send path, pacing, rest-on-loss, slots or per-machine settings.
- No new API command.
- Not a picture of the controller. Tiles and plots only.

## Requirements

1. **R1** — Each connected device has one of two layouts, shown in the dialog. **Standard** for
   a device the joystick backend recognises as a gamepad on its own; **Device-specific** for
   everything else.
2. **R2** — A Standard device reports six axes (left stick X and Y, right stick X and Y, left
   and right trigger) and its buttons by position (the four face buttons, Back, Guide, Start,
   both stick clicks, both shoulders, the four D-pad directions, paddles and extras). The D-pad
   is four buttons, not a hat. The same physical input has the same identity on every operating
   system.
3. **R3** — A Device-specific device reports exactly the axes, buttons and hats the operating
   system gives it, with no reordering, no dropped axis and no rescaling.
4. **R4** — A binding records its layout. A Standard binding is saved in the project by input
   name (for example `leftx`, `dpup`, `a`); a Device-specific binding is saved by number, as
   today.
5. **R5** — A binding acts only when the device in its slot has the binding's layout. Otherwise
   it does nothing, armed or not, and the bindings table says which kind of device it was made
   for.
6. **R6** — Learn records the layout of the device that was used. On a Standard device a
   trigger is learned as resting at one end, so position and rate modes work without editing
   **Rests At**.
7. **R7** — The control's page in the Project Editor shows the layout and, for a Standard
   binding, a list of input names in place of a number.
8. **R8** — The dialog's device view shows, for the selected device: its name; its kind, vendor
   id and product id; its slot and layout; one tile per button with its label and value, lit
   while pressed; a tile with a fill for each trigger; and for each stick a round plot with a
   crosshair, the dead-zone ring and a dot at the stick's position, beside the two axis values.
   A Device-specific device shows one tile per axis, button and hat, numbered.
9. **R9** — On a Standard device the four face buttons carry the label printed on that
   controller (A/B/X/Y, or Cross/Circle/Square/Triangle); every other button carries its
   position name.
10. **R10** — The bindings table and its status text name a Standard input by name and a
    Device-specific input by number.
11. **R11** — A binding saved before this change (number only, no layout) reads back as
    Device-specific. Nothing is guessed.
12. **R12** — Free (GPL) builds keep reading and writing the binding without acting on it,
    including the new fields.

## Acceptance Criteria

- [ ] **AC1** (R2, R4) — Maintainer, by hand: bind a toggle to D-pad Up and a button to the
  left shoulder with Learn on macOS, open the same project on Windows with the same pad, and
  the same physical inputs drive the same controls.
- [ ] **AC2** (R4, R11, R12) — Unit test: a Standard binding round-trips by name and a
  Device-specific one by number; an unknown name reads back unbound; a binding with no layout
  reads as Device-specific. `ctest -R tst_joystick_binding`, `tst_frame_serialization` in both
  editions.
- [ ] **AC3** (R5) — Unit test: a Standard binding on a slot holding a Device-specific device
  (and the reverse) changes nothing while armed, and an emergency stop bound that way is not
  engaged. `ctest -R tst_joystick_router`.
- [ ] **AC4** (R2, R3) — Library test against the scripted backend: a gamepad-layout device
  reports D-pad presses as buttons and no hat; a raw device with eight axes reports all eight
  at full range. `ctest` in the joystick library's own repository.
- [ ] **AC5** (R4) — Test: every Standard input name Serial Studio writes equals the name the
  joystick backend gives for that input. `ctest -R tst_joystick_router` (the one test that
  links the library).
- [ ] **AC6** (R6) — Maintainer, by hand: Learn a slider from the right trigger; the slider
  sits at its minimum at rest and reaches its maximum fully pressed.
- [ ] **AC7** (R1, R8, R9, R10) — Maintainer, by hand with the 8BitDo pad and one non-gamepad
  device: the device view matches R8, the dot follows the stick, face buttons read A/B/X/Y, and
  the non-gamepad shows numbered tiles with every axis moving over its full range.
- [ ] **AC8** — `--benchmark-hotpath` stays at or above the 256 kHz gate. CI.

## Constraints & Invariants

- **Deciding constraint: a binding never acts on an input it was not made for.** A number
  learned on one layout is never reinterpreted on the other. Wrong-button is worse than
  no-button when the button is an emergency stop.
- One send path, the arming rules and rest-on-loss are exactly those of spec 0140.
- The router stays free of any joystick library and of any control class.
- The joystick library is not edited in place: the change is an upstream release that Serial
  Studio then vendors.
- Pro only; trial behaves as licensed. No licensing file changes. The binding type stays
  dual-licensed so GPL builds round-trip it.
- Not on the acquisition pipeline.
- User-facing text follows the house rule: plain words, syntax only at the field. The words are
  "Standard" and "Device-specific", never "mapped" or "raw".
- No new theme keys: the device view uses the colours the dialog already uses.

## Premise Check

- **Question:** Do raw button numbers really differ between operating systems for the same
  pad, often enough to matter? And does the backend recognise a mainstream pad as a gamepad
  without the generic mapping Serial Studio adds today?
- **Measured:** In the mapping table built into the SDL 3.4.22 source this repository fetches
  (838 entries), matching devices by vendor and product id: Windows against Linux, 148 pads in
  both, button numbers differ on 35 (24 %), D-pad on 10, axes on 52; Windows against macOS, 97
  pads, buttons differ on 29 (30 %), axes on 38; Linux against macOS, 98 pads, buttons differ
  on 20 (20 %). Live on this Mac (Homebrew SDL3 through ctypes): the attached 8BitDo Ultimate 2
  Wireless is recognised as a gamepad with no mapping added, with Back on raw button 4, the left
  shoulder on 9 and the D-pad on a hat. The backend's input names were read from the same
  library and are the ones R4 uses. **Not measured:** the same pad on Windows or Linux (no such
  machine in this session), and any non-gamepad device, so the two generic-mapping defects in
  the Problem section are still read from code only.
- **Verdict:** Holds. Between a fifth and a third of pads disagree on button numbers across two
  systems, and the pad at hand needs nothing from us to be recognised.

## Design

### Approach

Two pieces, in order, as in spec 0140.

**A. The joystick library, upstream (`alex-spataru/QJoysticks`, clone at `../../QJoysticks`,
today at v2.0.0).** A device the backend calls a gamepad *before* anything is added is opened
as one and reported entirely in gamepad terms: axes from the gamepad axis events (as today),
buttons from the gamepad button events numbered by `SDL_GamepadButton`, no hats. Every other
device is reported raw; the per-platform generic mapping is deleted. The device record gains
`gamepad`, `type`, `vendor`, `product`, and per-button `present` and `label`. The scripted
backend gains a way to attach a gamepad-layout device. Released as a new tag (2.1.0 or 3.0.0 is
the maintainer's call: what a button number means changes for gamepads).

**B. Serial Studio.** The binding gains a `layout` (Device-specific = 0, Standard = 1). In
memory a Standard binding's `index` is the backend's button or axis number; in the project
file and the API it is written as a name from a table that lives beside the binding type, so
GPL builds validate it without the library. The module tells the router each slot's layout and
the router's match rule adds "layouts agree". Learn copies the device's layout and sets rest to
End for Standard axes 4 and 5. The dialog's Live Input section is replaced by a device view
component.

### Affected files

Paths confirmed by grep on 2026-12-28; new paths marked (new). Lines are net.

| File | Change | ± lines |
|------|--------|---------|
| *Upstream* `src/QJoysticks/SDL_Joysticks.h/.cpp` | Gamepad devices: gamepad button events, no hats, device facts and labels. Delete `kGenericMapping` and its use | +90 |
| *Upstream* `src/QJoysticks/JoysticksCommon.h`, `src/QJoysticks.h/.cpp` | Device record fields; `isGamepad`, `getType`, `getVendor`, `getProduct`, `getButtonLabel`, `getButtonPresent`, static `gamepadButtonName` / `gamepadAxisName` | +110 |
| *Upstream* `src/QJoysticks/ScriptedJoysticks.h/.cpp`, tests, README, changelog | `attachGamepad`; AC4 cases | +160 |
| `lib/QJoysticks/` | Re-vendored at the new tag | vendored |
| `lib/VERSIONS.json` | QJoysticks version | +0 |
| `core/Core/DataModel/JoystickBinding.h/.cpp` | `JoystickLayout`, the `layout` member, the two name tables, name-or-number in `serialize`/`read`, `normalize`, a `joystickInputName` helper | +150 |
| `core/Core/DataModel/FrameKeys.h` | `layout`, `control` keys | +4 |
| `core/Ui/UI/Joysticks/JoystickRouter.h/.cpp` | `setSlotLayout`; layout in the match rule; a slot whose layout changes is treated as lost | +45 |
| `core/Ui/UI/Joysticks/Joysticks.h/.cpp` | Device facts for the view (`device` property), labelled buttons, sticks and triggers; Learn layout and trigger rest; input names and the mismatch status in `bindings()` | +170 |
| `core/Ui/ProjectEditor/EditorForms/OutputJoystickRows.cpp`, `ProjectEditorItemIds.h`, `EditorCommit.cpp` | Layout row; named-input combo for Standard | +80 |
| `app/qml/Dialogs/JoystickDeviceView.qml` (new) | Header, facts row, tile grid, stick plots | +330 |
| `app/qml/Dialogs/Joysticks.qml` | Live Input section replaced by the view; input column shows names | −110 |
| `app/CMakeLists.txt` | Register the new QML file | +1 |
| `app/tests/tst_joystick_binding.cpp`, `tst_joystick_router.cpp`, `tst_frame_serialization.cpp` | AC2, AC3, AC5 | +220 |
| `app/rcc/ai/skills/output_widgets.md` | `layout` and `control` for the assistant | +12 |
| `app/rcc/api/api-schema.json`, `doc/grpc/serialstudio-typed.proto`, `app/rcc/ai/search_index.json` | Regenerated by `sanitize-commit.py` if the binding fields appear there | generated |
| `doc/help/Joysticks.md` | Layouts, the device view, the mismatch status, the environment variable for an unknown pad | +45 |
| `doc/claude/architecture/dashboard.md`, `doc/claude/specs/0140-joystick-control/spec.md` | Layout rule in "Joystick Control"; close 0140's open trigger item | +14 |
| **Total** | Serial Studio code about 670 / tests about 220 / docs about 70; upstream about 360 | **about 960 here, 360 upstream** |

Spec 0140 came in at 2.2 times its estimate, mostly doc comments and the assertion rule. This
table already carries that factor for C++; the QML figure is the least certain.

Not in this lane: translations (`.ts` files are regenerated by the maintainer's tooling), help
screenshots, the API handlers (they pass the binding object through the binding type's own
`serialize`/`read`; grep finds no field-level use there).

### Hotpath & threading impact

- **Touches the hotpath?** No. No file among `FrameReader`, `CircularBuffer`, `FrameBuilder`
  or the dashboard draw path is edited.
- **New cross-thread signal/slot?** No. Everything stays on the GUI thread, polled by the
  timers spec 0140 added. No new timer.
- **New input to a cached hotpath flag?** No.
- **Timestamp ownership** — unchanged; joystick input is not data and is never stamped.

### Data model, API and UI

- **Project JSON.** The `joystick` object gains `layout` (`"standard"` or `"device"`).
  A Standard binding writes `control` (a name) and no `index`; a Device-specific one writes
  `index` as today. Reading: no `layout` means Device-specific (R11); `"standard"` with a
  missing or unknown `control` reads back unbound, the same rule the binding already applies
  to an unknown input kind. A Standard binding never carries input kind `hat`.
- **Names.** Axes: `leftx`, `lefty`, `rightx`, `righty`, `lefttrigger`, `righttrigger`.
  Buttons: `a`, `b`, `x`, `y`, `back`, `guide`, `start`, `leftstick`, `rightstick`,
  `leftshoulder`, `rightshoulder`, `dpup`, `dpdown`, `dpleft`, `dpright`, `misc1`,
  `paddle1`..`paddle4`, `touchpad`, `misc2`..`misc6`. These are the backend's own strings, in
  its enum order; AC5 pins the table to the library. `a`/`b`/`x`/`y` are positions (south,
  east, west, north), whatever is printed on the pad.
- **Migration.** The joystick commits are in no release tag (checked with `git tag
  --contains`), so only development projects hold number-only bindings. They become
  Device-specific; on a gamepad they then show the mismatch status until relearned.
- **API.** No new command. `project.outputWidget.get` / `.update` carry the two new fields
  through the binding object.
- **UI.** The dialog keeps its four parts (arming, device list, device view, controls table).
  The view is one new component fed by one `device` map and the existing readings lists:
  - Header: the device name large; under it, muted, kind · vendor · product
    ("Xbox layout · Vendor 2dc8 · Product 6012").
  - Facts row, small caps labels over values: Slot, Layout.
  - Tiles, in a flow that wraps: a narrow bar on the left that fills with the value, the label
    in small caps, the value in the monospace font ("0.00" to "1.00"). Buttons the device does
    not have are left out. Triggers are two tiles in the same grid.
  - Sticks: "L STICK" and "R STICK", each with its two axis values stacked beside a circle
    with a crosshair, a ring at the default dead zone (10 %) and a dot. Plain QML items, no
    canvas and no effect layer.
  - Device-specific: tiles "Axis 0…", "Button 0…", "Hat 0…" (the hat value as a direction
    word); the first two axes are also drawn as one stick plot, since that pairing holds for
    nearly every stick and wheel.
- **Singletons.** None added.

### Tradeoffs

| Decision | Options | Chosen + why |
|----------|---------|--------------|
| Overall shape | **Two layouts**: Standard for real gamepads, Device-specific for the rest. **Everything is a gamepad**: keep the generic mapping and switch buttons to gamepad events too (about a third of the size: no layout field, no mismatch rule, no editor row). **Project carries the mapping**: the project stores a mapping string per device model and applies it on load (breaks the assumed "slots are per machine, projects name no hardware") | Two layouts. Everything-is-a-gamepad drops R3: a throttle or eight-axis stick stays mangled, and an unknown pad gets a guessed layout presented as a known one. Project-carried mappings make a project depend on one device model and put device data in the file |
| How a Standard binding is saved | Name (`"control": "dpup"`). Number plus a layout flag | Name. It reads in a diff, the assistant and API clients write it without a table, and an input a future backend adds reads back unbound instead of misbound. Cost: one name table outside the library, pinned by AC5 |
| Which names | The backend's strings (`a`, `leftshoulder`). Our own positional words (`south`, `east`) | The backend's. They are what every published mapping uses and AC5 can compare them exactly. Cost: `a` means the south button even on a Nintendo pad; R9's labels cover that on screen |
| Layout mismatch | Inert with a status. Best-effort use of the number. Offer to convert | Inert. The deciding constraint; conversion needs the device that made the binding |
| A gamepad's D-pad | Four buttons. A hat, as raw devices have | Four buttons: it is what the backend's gamepad layer reports on every system, where raw gives a hat on some and buttons on others |
| Community mapping database | Bundle it. Leave it out | Out. The built-in table plus the XInput, GameController and HIDAPI drivers cover mainstream pads; the file is a third-party asset with a licence not yet checked, and the environment variable is the escape hatch |
| Circularity test | Include (about +120 lines: per-angle maximum radius, average error, a toggle and a reset). Leave out | Out. It answers "is this stick worn", not "is this the right input and does it rest where I think". The dead-zone ring on the plot answers the operator's question. Easy to add later on the same plot |
| Where the view lives | In the dialog file. Its own component | Own component: the dialog is 615 lines already and the view has no dealings with arming or bindings |
| Dead-zone ring | Default 10 %. The bound control's own dead zone | Default. A device can drive several controls with different dead zones; the ring is a reference, and the manual says so |

### Risks

- **A pad the backend does not recognise** is Device-specific, so its project is not portable
  and the dialog must say so plainly rather than look broken. Linux is where this is likeliest.
- **The same pad recognised on one system and not on another.** The binding goes inert there
  with the mismatch status. That is the safe outcome, but it is the case AC1 cannot cover with
  one pad; unchecked.
- **Buttons the gamepad layer does not expose.** A pad with more buttons than the standard
  set loses the extras in Standard layout. Accepted; there is no per-device override in this
  spec.
- **Removing the generic mapping changes what an unknown pad reports** between today's
  development builds and this one. Unreleased, so only development projects see it.
- **Field fan-out** (0140's risk): the new fields must reach the struct, keys, editor rows,
  commit, the assistant skill and the generated schema. `tst_frame_serialization` and the
  binding round-trip are the net.
- **Upstream version skew.** Serial Studio must not be built against the old library with the
  new binding code; the name-pin test (AC5) fails loudly if it is.
- **Readings rebuild cost.** The view repaints from lists rebuilt on the read timer; 26 tiles
  instead of a dozen dots. Expected negligible; if the dialog stutters, sample it before
  theorising.

### Tests

- **AC2** — `tst_joystick_binding.cpp`: name and number round-trips, unknown name, missing
  layout, `normalize`; `tst_frame_serialization.cpp`: the same through a project, both
  editions.
- **AC3** — `tst_joystick_router.cpp`: mismatched layouts inert, emergency stop not engaged, a
  slot whose layout changes rests what it held.
- **AC4** — upstream Qt Test cases on the scripted backend.
- **AC5** — `tst_joystick_router.cpp`: the name tables against the library's static accessors.
- **AC8** — `--benchmark-hotpath` in CI; no hotpath file is edited.
- **AC1, AC6, AC7** — the maintainer with hardware.

## Amendments during implementation (2026-12-28)

Listed for re-confirmation at handoff; none changes a requirement.

1. **AC5 is two tests, not one.** No Serial Studio test links the joystick library
   (`tst_joystick_router` runs on fakes by design), so the name table cannot be compared with
   the library in one place. `tst_joystick_binding` holds the list against Serial Studio's
   table and the library's own `tst_qjoysticks` holds the same list against SDL. The table was
   also compared with SDL's strings directly in the scratchpad on 2026-12-28: equal.
2. **A file outside the approved table:** `core/Api/API/Handlers/ProjectUpdateCommands.cpp`,
   the description string of `project.outputWidget.update` only, which spelled out the old
   binding shape. No handler logic changed.
3. **`app/rcc/api/api-schema.json` is not refreshed.** It is dumped by a built application
   (`SerialStudio --dump-api-schema`), so its copy of that description is stale until the
   maintainer builds and dumps. `sanitize-commit.py` was not run: the maintainer's own files
   under `examples/` were modified in the tree.
4. **The library change replaced its 2.0.0 release.** It went upstream as two commits, and the
   `v2.0.0` tag was moved to them on 2026-12-28 at the maintainer's request (2.0.0 was a day
   old). `lib/QJoysticks` is the tree at that tag, so `lib/VERSIONS.json` and the
   `lib/CMakeLists.txt` banner still read 2.0.0 and are right. Upstream CI built and tested it
   on Windows, macOS and Linux.
5. **Rests At is derived for a Standard axis**, in `normalize`, instead of being set by Learn
   alone: every door into the model (project file, API, editor) gets R6, and the row is hidden
   for a Standard binding.
6. **The editor row reads "This Joystick Only"** where the spec said "Device-specific", and
   the dialog says "This joystick only": plainer for an operator.
7. **The view is fed by a new `device` property** with its own `deviceChanged` signal, so the
   30 Hz readings never rebuild a tile.
8. **Size.** 1,236 net lines in Serial Studio against 960 approved (1.29 times), plus 243 for
   the vendored copy of the library and 372 upstream against 360.
9. **From the review of the diff.** A binding object that carries `control` without
   `layout: "standard"`, or a `layout` that is not text, reads back unbound, where it used to
   bind Device input 0. Switching a binding's layout in the editor also resets Rests At. A
   `static_assert` in `Joysticks.cpp` holds Serial Studio's axis and button counts equal to the
   library's, so an SDL update that adds a button stops the build instead of saving the wrong
   one. The SDL backend sets the gamepad flag and the gamepad shape from the one handle the
   open returned.
10. **Approved on 2026-12-28, with the size.** `project.outputWidget.update` used to ignore
    what the binding reader returned, so a `joystick` object it refused cleared the binding and
    the command still answered `updated: true`. It now answers an invalid-parameter error and
    changes nothing. An object that names no `input` still clears the binding.

## Open Questions

1. **Upstream version number**: 2.1.0 or 3.0.0. Does not block the design.
2. **A non-gamepad device to test with.** AC7 and the two generic-mapping defects need one; if
   none is at hand, the scripted backend's eight-axis case (AC4) is the only evidence for R3.
