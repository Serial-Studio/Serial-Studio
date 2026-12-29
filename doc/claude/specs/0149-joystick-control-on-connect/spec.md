---
spec: 0149-joystick-control-on-connect
title: Joystick Control that turns on when a project connects (Pro)
status: in-progress  # draft -> approved -> in-progress -> done | shelved
created: 2026-12-28
author: Alex Spataru
---

# Spec 0149 — Joystick Control that turns on when a project connects (Pro)

> **Step 1 of 2 — what, why, and the design.** Everything above **Design** is readable without
> the codebase: no file paths, no class names, no signal wiring. Gate: do not start
> `/ss-implement` until a human marks this `approved`. It is the only gate.

## Problem / Motivation

Joystick Control (spec 0140) is off every time Serial Studio starts and turns itself off on
every disconnect. To drive anything, the user connects and then opens the Joysticks window or
presses Ctrl+Shift+J. That is the right default for a robot arm. It is tedious for a project
whose whole point is the gamepad: the maintainer's Gamepad Flight Game example needs the same
two steps after every Connect, and he asked for a project setting "so we dont need to set it
up everytime".

Turning control on without a hand on the switch is the thing spec 0140 promised not to do
("reconnecting never resumes control by surprise"). So the request came with its own condition:
when the joystick that would drive the controls is not the one the user last agreed to, do not
turn control on quietly. Warn, open the Joysticks window, and let the user confirm there.

Added 2026-12-28, same request. The game also wants to answer back: the maintainer asked "can
we rumble the joystick when the game ends or we destroy something?", and tested that his 8BitDo
pad rumbles through the joystick library Serial Studio already ships. Nothing in Serial Studio
asks for a rumble today: no command, no button, no script function. Specs 0140 and 0148 both
listed rumble as a non-goal; this spec lifts that for one plain effect.

## Goals

- A project can ask for Joystick Control to turn on when the user connects, and after one
  confirmation on a computer it does so with no further clicks.
- A project that arrives from someone else never drives hardware from a gamepad until the user
  of this computer has turned Joystick Control on once, by hand, with the joystick in front of
  them.
- A joystick in a slot the project uses whose inputs are not known to be the same as the
  confirmed one's is noticed, named, and has to be confirmed before it drives anything.
- Projects without the setting, old project files and free (GPL) builds behave exactly as they
  do today.
- A project's scripts and an API client can shake a joystick for a moment, so a game can pulse
  the pad on an explosion or at game over, and the Joysticks window has a button that tests it.

## Non-Goals

- No change to what a joystick does once control is on: bindings, layouts, pacing, the
  rest-on-loss rules and the emergency-stop rule are those of specs 0140 and 0148.
- Joystick Control still turns off on every disconnect, and still starts off at launch.
- No way for an API client, a script or the assistant to turn Joystick Control on, and no
  command that does. A connect they ask for never turns it on either. The one new command is
  the rumble command of R14, which only works while control is already on.
- No rumble pattern, no separate left and right motors, no trigger motors, no lights, and no
  "rumble when this happens" rule stored in the project file. One strength, one duration.
- No way to tell whether a joystick has a rumble motor. A request to one that has none does
  nothing.
- No global "always on" switch in Preferences. See Tradeoffs.
- No turning control on when a joystick is plugged in after the connect.
- No change for a project that does not have the setting, including the case where a different
  joystick is plugged in while control is on.
- No automatic connect. The setting acts on a connect the user already asked for.

## Requirements

1. **R1** — A project has one setting, **Joystick Control on Connect**, off by default. It is
   saved in the project file, takes part in undo and redo, and is edited with the other project
   settings in the Project Editor. An operator on a runtime deployment cannot change it.
2. **R2** — A project file without the setting reads as off, and a project with the setting off
   saves no trace of it. A free (GPL) build keeps the setting through open and save and never
   acts on it.
3. **R3** — With the setting on, Joystick Control turns on by itself when all of these hold:
   the user started the connection from Serial Studio's own window (the Connect button, its
   shortcut, the command palette, or a connect requested on the command line); the license or
   the trial is valid; the project has at least one control bound to a joystick; at least one
   slot those bindings name holds a joystick that is switched on in the Joysticks window; and
   every such joystick is the one last confirmed for that slot, for this project, on this
   computer.
4. **R4** — It turns on once per connect. If the user turns it off, it stays off until the next
   connect. Changing the setting, loading a project or plugging in a joystick while already
   connected turns nothing on.
5. **R5** — It never turns on for a connect requested by an API client, a project script or the
   assistant, in a headless run, or while a project file is being played back. None of these
   shows a message box either. A link that reconnected by itself follows R12.
6. **R6** — A joystick is confirmed when the user turns Joystick Control on by hand (the switch
   in the Joysticks window, the toolbar or menu command, or Ctrl+Shift+J) while the project has
   the setting on. Every joystick that is switched on and sits in a slot the project's bindings
   name is recorded for that slot. The record is kept per project file and per computer.
7. **R7** — "The same joystick" is decided by the name the joystick reports, together with
   which of spec 0148's two layouts it has. A standard gamepad is the same joystick as the
   confirmed one when it reports the same name, whether it is on Bluetooth, a cable or a
   dongle; a standard gamepad with another name (another model, or the same pad switched to a
   mode that reports another name) is a different joystick and asks once. A joystick that is
   not a standard gamepad (a flight stick, a throttle, a wheel, an unrecognized pad) is the
   same only as another unit of its own model connected the same way. A standard gamepad where
   the other kind was confirmed, or the reverse, is a different joystick. Two units of one
   model cannot be told apart.
8. **R8** — When R3 fails only because a joystick is not the confirmed one, Joystick Control
   stays off, a message box says which joystick and why, and its default button opens the
   Joysticks window. The box is shown once for a given joystick and project; after that the
   Joysticks window says what is being waited for and nothing interrupts the connect.
9. **R9** — When no slot the bindings name holds a joystick, Joystick Control stays off with no
   message box. The Joysticks window says why.
10. **R10** — While control is on in a project with the setting, a newly plugged-in joystick
    that lands in a slot the bindings name and is not the confirmed one turns Joystick Control
    off, which sends the rest values of spec 0140, and raises the message box of R8.
11. **R11** — Each time control turns on by itself the user is told with a notification that
    names the shortcut to turn it off, in addition to the indicator the main window already
    shows.
12. **R12** — When a link drops and comes back by itself in a project with the setting,
    control turns back on only if it was on when the link dropped, the drop was not the user's
    own disconnect, and R3's licence, binding and confirmed-joystick conditions still hold.
    Before it turns on, every control a joystick is bound to is put back to its rest value and
    that value is sent, so the device starts from rest and not from where the stick was when
    the link went. Otherwise control stays off and a notification says so. (A joystick that is
    unplugged while control is on already puts its controls back to rest: spec 0140.)
13. **R13** — The Joysticks window says, next to the switch, that this project turns control on
    when it connects, and when it is waiting for a first confirmation.
14. **R14** — One new command rumbles a joystick. It takes the joystick's number as a binding
    stores it, a strength from 0 to 1 and a duration in milliseconds, and shakes the whole
    joystick at that strength for that long. A project's frame parser, Canvas widget and
    control script can call it the way they call any other command, and so can an API client
    and the assistant. It asks for no consent and shows no prompt, for any caller.
15. **R15** — The command shakes a joystick only while Joystick Control is on and a joystick
    with that number is plugged in and switched on in the Joysticks window. Otherwise nothing
    shakes and the reply says which of the two failed. The command never turns Joystick Control
    on and never opens a window or a message box.
16. **R16** — Limits on the command. A strength below 0 or above 1 is brought to the nearest
    end. A duration above 2 seconds is cut to 2 seconds. A strength of 0 stops the rumble. A
    new request replaces the one still playing. A joystick takes at most one request every
    50 milliseconds: one that arrives sooner is dropped, and the reply says it was not sent.
    The reply to a request that was sent gives the strength and duration used. Both numbers
    are starting values that can be tuned.
17. **R17** — A rumble a command started stops when Joystick Control turns off, which includes
    every disconnect.
18. **R18** — The Joysticks window has a **Test Rumble** button for the joystick it is showing.
    It shakes that joystick at a fixed strength for about a third of a second. It works with
    Joystick Control on or off, connected or not, and for a joystick switched off in the
    window, because a hand is on the joystick and nothing reaches the device.
19. **R19** — Rumble is part of Joystick Control, a Pro feature. With a valid license or trial
    it works as above. Without one the command replies that it needs a license or the trial and
    nothing shakes. A free (GPL) build has neither the command nor the button.
20. **R20** — A joystick with no rumble motor ignores the request. The command still replies
    that the request was sent, and the button does nothing; the tooltip says so.

User-facing text. Words in braces are filled in.

| Where | Text |
|-------|------|
| Project settings, label | **Joystick Control on Connect:** |
| Project settings, tooltip | Turns Joystick Control on each time this project connects, so you do not have to. The first time, and whenever a different joystick is plugged in, you turn it on once yourself. Off by default. |
| Message box, first time, title | Joystick Control is off |
| Message box, first time, body | This project turns Joystick Control on when it connects. You have not used {joystick name} with it on this computer yet.<br><br>Check the joystick in the Joysticks window, then turn on Joystick Control there. From then on it turns on by itself. |
| Message box, different joystick, title | Joystick {N} is a different joystick |
| Message box, different joystick, body | This project last used {old name} as Joystick {N}. Now {new name} has that number, so Joystick Control stays off.<br><br>Check the joystick in the Joysticks window, then turn on Joystick Control there. From then on it turns on by itself. |
| Message box, joystick swapped while driving, title | Joystick Control was turned off |
| Message box, joystick swapped while driving, body | {new name} was plugged in as Joystick {N}. It is not the joystick you last used with this project, so the controls were put back to rest.<br><br>Check the joystick in the Joysticks window, then turn Joystick Control back on. |
| Message box buttons | **Open Joysticks** (default), **Keep Off** |
| Notification, turned on | Joystick Control is on. This project turns it on when it connects. Press Ctrl+Shift+J to turn it off. |
| Notification, link came back, control restored | The device reconnected. Joystick Control is back on and the controls were put back to rest. Press Ctrl+Shift+J to turn it off. |
| Notification, link came back, control left off | Joystick Control is off. The device reconnected by itself. Turn Joystick Control back on when you are ready. |
| Joysticks window, under the switch, confirmed | This project turns control on when it connects. |
| Joysticks window, under the switch, waiting | This project turns control on when it connects. Turn it on once yourself to allow that with this joystick. |
| Joysticks window, under the switch, nothing plugged in | This project turns control on when it connects, once a joystick it uses is plugged in. |
| Joysticks window, button | **Test Rumble** |
| Joysticks window, button tooltip | Shakes this joystick for a moment. Nothing happens on a joystick that has no rumble motor. |
| Command reply, Joystick Control off | Joystick Control is off. Turn it on before rumbling a joystick. |
| Command reply, no joystick | No joystick is plugged in as Joystick {N}, or it is switched off in the Joysticks window. |
| Command reply, no license or trial | Joystick rumble requires an active license or trial |
| Command reply, request dropped | Not sent: too soon after the last rumble on this joystick. |

## Acceptance Criteria

- [ ] **AC1** (R1, R2) — Unit test: the setting round-trips through project save and load; a
  file without the key reads off; a project with the setting off writes no key; toggling it is
  one undo step that redo restores. *Amended 2026-12-28:* the C++ unit tests build no
  `ProjectModel`, so the round trip is `pytest tests/integration/test_joystick_on_connect.py`
  and undo and redo are a hand check with AC7.
- [ ] **AC2** (R3, R8, R9) — Unit test of the decision alone, no joystick and no license
  needed: every row of the table in Design ("What the connect decides") gives the stated
  outcome. `ctest -R tst_joystick_on_connect`.
- [ ] **AC3** (R6, R7) — Unit test: a confirmation is stored per project and slot and read
  back by a second instance on the same settings file; another project path does not see it; a
  project with no file keeps it only in memory; two standard gamepads compare equal only when
  their names match; two other joysticks compare equal only for the same model and connection;
  a standard gamepad and any other joystick never do. `ctest -R tst_joystick_on_connect`.
- [ ] **AC4** (R4, R5, R12) — Unit test: one connect request yields at most one decision; a
  request marked as not the user's own yields none; a connect with no request behind it (a
  link that came back) turns control on only when control was on at the drop, the drop was not
  the user's disconnect and the joysticks are still the confirmed ones, and asks for the rest
  values to be sent first; a request that ended without a connection is forgotten.
  `ctest -R tst_joystick_on_connect`.
- [ ] **AC5** (R8) — Unit test: the message box is asked for once per joystick and project,
  and a second connect with the same unconfirmed joystick asks for none.
  `ctest -R tst_joystick_on_connect`.
- [ ] **AC6** (R10) — Unit test: with control on, an unconfirmed joystick arriving in a bound
  slot asks for control to be turned off; a confirmed one, or one in a slot no binding names,
  does not. `ctest -R tst_joystick_on_connect`.
- [ ] **AC7** (R3, R6, R8, R11, R13) — Maintainer, by hand with the 8BitDo pad and the Gamepad
  Flight Game project: turn the setting on, connect, and the first-time box appears; **Open
  Joysticks** opens the window with the waiting text; flip the switch; disconnect and connect
  again and control is on with the notification, no box.
- [ ] **AC8** (R7, R8, R10) — Maintainer, by hand: with a second gamepad of another model in
  the first pad's number, connect, and the "different joystick" box names both; while driving
  with the confirmed pad, swap the other one in and control turns off with the third box. The
  confirmed pad on a cable instead of Bluetooth connects with control on and no box. If no
  second pad is at hand, the unit tests are the only evidence for the first half.
- [ ] **AC9** (R5) — Maintainer, by hand with the API server on: `io.connect` from a client
  connects with control off and no box on screen. `pytest tests/integration/` stays green,
  which is the check that no modal appears on an API connect.
- [ ] **AC10** (R2) — A GPL build opens a project with the setting, shows no toggle, and keeps
  the key on save. CI (GPL leg) plus `tst_frame_serialization`.
- [ ] **AC11** — `--benchmark-hotpath` stays at or above the 256 kHz gate. CI.
- [ ] **AC12** (R16) — Unit test with a clock the test moves by hand: strengths of -1, 0.4 and
  3 come out as 0, 0.4 and 1; 5,000 ms comes out as 2,000; a second request for the same
  joystick 49 ms after the first is dropped and one 50 ms after is sent; a request for another
  joystick inside those 50 ms is sent. `ctest -R tst_joystick_rumble`.
- [ ] **AC13** (R14, R16) — Unit test: a request the limits let through reaches a scripted
  joystick exactly once, and a request for a number nothing is attached to reaches none.
  `ctest -R tst_joystick_rumble`.
- [ ] **AC14** (R14, R15, R19) — Integration test against a running app with no joystick
  needed: the command is listed; a missing strength or duration, a strength that is not a
  number, a duration of 0 and a joystick number below 0 or above 15 are each refused as a bad
  argument; a well-formed request with Joystick Control off is refused and nothing else
  changes. `pytest tests/integration/test_joystick_rumble.py`.
- [ ] **AC15** (R14) — The command is classified everywhere a command must be: the three
  command-table unit tests and the generated-surface checks stay green.
  `ctest -R "tst_command_capability_registry|tst_sealed_policy_registry|tst_command_safety_table"`
  and CI's schema comparison.
- [ ] **AC16** (R14 to R18, R20) — Maintainer, by hand with the 8BitDo pad: **Test Rumble**
  shakes it with Joystick Control off and nothing connected. From an API client the command is
  refused with control off; with control on it shakes; a 5 second request stops after 2; a
  request with strength 0 stops one that is playing; turning Joystick Control off stops one
  that is playing. Then one call from the Gamepad Flight Game's Canvas script shakes the pad
  with no prompt.
- [ ] **AC17** (R19) — A GPL build has no rumble command and no **Test Rumble** button. CI (GPL
  leg) compiles; the maintainer checks the command list once.

## Constraints & Invariants

- **Deciding constraint: control never turns on by itself for a joystick the user of this
  computer has not turned it on for, by hand, in this project.** The project file can ask; only
  a hand on the switch can agree.
- Spec 0140 R7 is narrowed, not dropped: control is still off at launch and still turned off
  by every disconnect. What changes is that a connect the user asked for can turn it on.
- One way to turn control on. The automatic path ends in the same switch the user flips, with
  the same license check and the same "forget every reading" rule, so a stick that is already
  pushed over does nothing until it moves.
- An emergency stop is only ever engaged (spec 0140). Turning control on by itself presses
  nothing: a button already held is not a press.
- Ask at most once (the maintainer's consent rule): one box per joystick per project, never one
  per connect, and never a box for an API client.
- A message box never opens inside the connect itself. It is shown after the connect has
  finished, so a connection is never left waiting on a click.
- Rumble never reaches the connected device and never changes a control. It is feedback to
  the hand holding the joystick, which is why it asks for no consent (R14) while still needing
  Joystick Control on (R15): a project cannot shake a pad the user has not switched on.
- Rumble is bounded: 2 seconds at most per request and 20 requests a second per joystick,
  whatever a script does.
- Pro only; trial behaves as licensed. No licensing file changes. The project setting is
  dual-licensed with the rest of the project model so GPL builds round-trip it.
- Not on the acquisition pipeline.
- The router stays free of any joystick library and any control class; the new decision logic
  is held to the same rule so it can be unit-tested.
- User-facing text follows the house rule: plain words, no "arm", "armed", "GUID" or "slot
  identity" on screen.

## Premise Check

- **Question:** Can Serial Studio know, at the moment a project connects, which joystick is in
  a slot and whether it is the one it saw last time? Two things would kill the design: a device
  list that is empty for an unknown time after the joystick library starts, or a device
  identity that changes between runs for the same pad.
- **Measured:** Homebrew SDL3 through ctypes on this Mac, with the 8BitDo Ultimate 2 Wireless
  attached, three start and stop cycles: the gamepad subsystem started in 44 to 57 ms; the pad
  was listed right after the start call in all three; its "added" event arrived on the first
  poll, 0.02 to 0.23 ms in; and the identity string was `05006042c82d00001260000001006800` all
  three times while the per-run instance number went 1, 2, 3. The pad was reported
  as a gamepad each time, which is the fact R7 compares for it. **Not measured:** the same pad
  on a cable or its 2.4 GHz dongle (the identity string begins with the bus type, so it is
  expected to differ; R7 does not use it for a standard gamepad, so that no longer matters for
  this pad); a physical unplug and replug; a device that is not a gamepad; Windows and Linux.
- **Verdict:** Holds. The pad is known within one 20 ms poll of the library starting and its
  identity is stable across runs, so a decision a quarter of a second after the connect is
  safe.

## Design

### Approach

Three small pieces.

**A. The setting.** One boolean on the project model, `joystickControlOnConnect`, shaped like
the freeze flag: a member the loader writes directly, a setter that opens an undo scope, a
change signal, a key at the root of the project JSON written only when true.

**B. The decision, as a member sub-object of the joystick module.** A new class,
`UI::JoystickOnConnect`, holds the per-project confirmations and answers two questions with
plain data in and a verdict out: "the user connected, what now?" and "a joystick arrived while
control is on, what now?". It includes no joystick library, no control class, no licence header
and no application singleton, the rule that lets `tst_joystick_router` run on fakes.

**C. The wiring, in `UI::Joysticks`.** It learns that the user asked for a connect from the
`Core::Bus::ConnectionAboutToOpen` message the connection manager already publishes inside
`connectDevice()` in project mode, and samples `Core::License::remoteDispatchActive()` there to
tell the user's request from an API client's or a script's. On the next disconnected-to-
connected edge it starts the joystick library, lets it poll for 250 ms, and asks the decision
object. "Turn on" goes through the existing arming code; "warn" queues a
`Misc::Utilities::showMessageBox` and, on **Open Joysticks**, emits a signal the main window
answers by opening the dialog. Turning control on from QML is the confirmation.

### What the connect decides

Evaluated once, 250 ms after the connected edge, only if the request was the user's own, the
setting is on, the session is still connected and control is still off.

| Licence or trial | Bound controls | Joysticks in bound slots | Each one confirmed | Asked before | Outcome |
|---|---|---|---|---|---|
| not valid | any | any | any | any | Off, silent. No Pro prompt |
| valid | none | any | any | any | Off, silent |
| valid | some | none switched on | n/a | n/a | Off, silent; window text "nothing plugged in" |
| valid | some | one or more | all | n/a | **On**, with the notification |
| valid | some | one or more | one has no record for its slot | no | Off; first-time box for that joystick |
| valid | some | one or more | one differs from its slot's record | no | Off; "different joystick" box |
| valid | some | one or more | not all | yes, for that joystick | Off, silent; window text "waiting" |

A joystick whose checkbox is off in the Joysticks window counts as not plugged in. A slot no
binding names is ignored. A binding whose layout does not match its joystick (spec 0148) still
makes its slot a bound slot: the joystick is present, so it has to be the confirmed one. When
two joysticks fail at once, the lowest slot is the one the box names.

### Rumble

Added 2026-12-28 (R14 to R20). Four small pieces; none of them touches the decision above.

**The command.** `joysticks.rumble`, the first command in a `joysticks.` namespace, named after
the module (`Cpp_Joysticks`, the `joysticks.arm` Pro-feature id at `Joysticks.cpp:431`).

| Parameter | Type | Meaning |
|---|---|---|
| `slot` | integer, optional, default 0 | The joystick, as a binding's `slot` key stores it: 0 is Joystick 1. 0 to `kMaxJoystickSlot` (15, `JoystickBinding.h:107`) |
| `strength` | number, required | 0 to 1, clamped. 0 stops the rumble |
| `durationMs` | integer, required | Above 0; cut to 2,000 |

The reply is `{sent, slot, strength, durationMs}` with the values used, plus `reason` when
`sent` is false. Checks run in this order: arguments (`MISSING_PARAM`, `INVALID_PARAM`), license
or trial, Joystick Control on, a switched-on joystick in the slot (the last three
`OPERATION_FAILED` with the texts in the table above), then the 50 ms interval, which is not an
error: the reply is a success with `sent: false`, so a script that fires on every frame does
not fill its log with failures.

**The layer route.** The handler is a new `API::Handlers::JoysticksHandler` under
`core/Ui/ApiHandlers/`, in the Ui library, registered from the `BUILD_COMMERCIAL` block of
`UI::ApiHandlers::registerAll()` (`UiHandlers.cpp:56-57`). That is the route the API layer
documents for a handler that reaches the user interface (`CommandHandler.cpp:297-299`): the Api
library links only Core, Pipeline, Devices and Storage (`core/Api/CMakeLists.txt:222-233`), so a
handler under `core/Api/API/Handlers/` could not name `UI::Joysticks`. Donor:
`NotificationsHandler`, also commercial-only and registered in the same block, with the same
license check (`NotificationsHandler.cpp:170-174`). The handler calls
`UI::Joysticks::instance()` from inside its own library, as `DashboardHandler.cpp:472` calls
`UI::Dashboard::instance()`. No bus message and no new bound interface.

**The module.** `UI::Joysticks` gains `rumble(slot, strength, milliseconds)`, which returns a
verdict (sent, control off, no joystick, too soon), and a `testRumble()` slot for the window. Both
end in the library's existing `QJoysticks::rumble` (`QJoysticks.cpp:616`), which the SDL backend
sends to both motors (`SDL_Joysticks.cpp:178-190`). The command path needs `armed()`, so the
library is already started. "Switched on in the window" is the module's own `enabled` flag
(`Joysticks.cpp:544-562`), not the library's blacklist, so the module checks it through
`deviceInSlot()` (`Joysticks.cpp:962`). When `setArmed(false)` runs, every slot with a rumble
still due gets a zero-strength request (R17).

**The limits.** A header-only `UI::JoystickRumbleLimiter` (new, `JoystickRumble.h`) holds the
numbers and one last-sent time per slot in a fixed array of 16: `kRumbleMaxMs` 2000,
`kRumbleMinIntervalMs` 50, `kTestRumbleStrength` 0.75, `kTestRumbleMs` 300. It takes the time
as an argument and includes no joystick library, so it is unit-tested like the router. The
interval is a leading-edge drop: the first request goes out at once and the next 50 ms of
requests for that slot are dropped, not queued. **Test Rumble** uses the fixed values and skips
the interval, since a click cannot flood anything.

**Who may call it, and why no consent.**

- *Capability:* `NoCapability`, so the name goes in the plain-command table of
  `CommandCapabilities.cpp` next to `notifications.post` (line 359). `WritesDevice` is the
  class of `io.writeData` and `console.send` (lines 44 to 61) and puts a remote caller behind
  the "Device writes" consent (`ServerAuth.cpp:197-202`). Rumble sends nothing to the connected
  device, and asking that consent for it would make a user grant byte writes to the telemetry
  link to feel a buzz. `DrivesUi` is for clicks and keys. Nothing else fits.
- *API clients (TCP, MCP, gRPC):* allowed with no prompt, because a plain command passes
  `authorizeRemoteCommand` untouched (`ServerAuth.cpp:171-215`). R15 is the limit that matters
  there: the user switched Joystick Control on.
- *Project scripts:* allowed. Scripts dispatch under `ScriptCommandPolicy`, which refuses a
  fixed list and nothing else (`ScriptCommandPolicy.h:39-51`, `CommandHandler.cpp:148-160`);
  the command is not added to that list. No prompt exists on that path at all.
- *Operator deployments:* allowed, in `kAllowed` of `SealedPolicy.cpp` beside
  `notifications.post` (line 227). It serializes nothing outward.
- *The assistant:* tier `confirm` in `app/rcc/ai/command_safety.json`, the tier
  `notifications.post` has.
- *GPL build:* the handler is compiled and registered only under `BUILD_COMMERCIAL`, so the
  command does not exist and a call gets the registry's unknown-command reply, as
  `notifications.post` does there.

**The Test button.** One `Button` in `JoystickDeviceView.qml`, which shows the selected
device, calling `Cpp_Joysticks.testRumble()`, with an `objectName` of `joysticks.testRumble`
in the style of the window's other controls (`Joysticks.qml:187`, `270`). It is not gated on
the license: the window already shows a joystick's live readings without one, and the button
drives nothing. See Open Questions 9.

### Affected files

Paths confirmed by grep on 2026-12-28 in the working tree, which holds spec 0148's uncommitted
work; new paths marked (new). Lines are net. **Dirty** marks a file that session has modified
and not committed: implementation starts only after 0148 lands.

| File | Change | ± lines | 0148 |
|------|--------|---------|------|
| `core/Core/DataModel/FrameKeys.h` | `JoystickControlOnConnect` key | +3 | dirty |
| `core/Pipeline/DataModel/ProjectModel.h/.cpp` | Property, getter, `setJoystickControlOnConnect` with a `ProjectUndoScope`, change signal, reset in `newJsonFile`, emit with the other project-loaded signals | +45 | clean |
| `core/Pipeline/DataModel/Project/ProjectLoader.cpp`, `ProjectPersistence.cpp` | Read the key to the member; write it only when true | +6 | clean |
| `core/Ui/UI/Joysticks/JoystickOnConnect.h/.cpp` (new, commercial) | The decision and the confirmations store | +270 | new |
| `core/Ui/UI/Joysticks/Joysticks.h/.cpp` | Sub-object member; bus subscription; connected-edge and request tracking; user and automatic paths into the one arming function; confirm on a user turn-on; the swap check in `refreshDevices`; the queued message box; `dialogRequested` signal; `onConnectNote` property | +190 | dirty |
| `core/Ui/CMakeLists.txt` | Two source lines beside `JoystickRouter` | +2 | clean |
| `app/qml/ProjectEditor/Views/ProjectView.qml` | Label and toggle below **Fast Lua Execution**, commercial builds only | +22 | clean |
| `app/qml/Dialogs/Joysticks.qml` | Third line of text under the switch, from `onConnectNote` | +14 | dirty |
| `app/qml/main.qml` | `Connections` on `Cpp_Joysticks.dialogRequested` calling `showJoysticks()` | +10 | clean |
| `app/tests/tst_joystick_on_connect.cpp` (new), `app/tests/CMakeLists.txt` | AC2 to AC6 on fakes and a temporary settings file | +350 | new / clean |
| `app/tests/tst_frame_serialization.cpp` | AC1 | +35 | dirty |
| `doc/help/Joysticks.md` | "Turning joystick control on": the setting, the first-time and changed-joystick flow, what never turns it on | +30 | dirty |
| `doc/help/Operator-Deployments.md` | One sentence: the operator confirms once per station | +3 | clean |
| `doc/claude/architecture/dashboard.md` | "Joystick Control": the setting, the one arming door, the queued box, the request rule | +16 | dirty |
| `app/rcc/ai/skills/output_widgets.md` | The setting exists, the assistant cannot make control turn on, the user confirms once | +8 | dirty |
| `doc/claude/specs/0140-joystick-control/spec.md` | One amendment line pointing R7 at this spec | +3 | dirty |
| `doc/claude/TODO.md` | The hand checks owed | +4 | dirty |
| **Rumble (R14 to R20)** | | | |
| `core/Ui/UI/Joysticks/JoystickRumble.h` (new, commercial) | `UI::JoystickRumbleLimiter` and the four constants | +90 | new |
| `core/Ui/UI/Joysticks/Joysticks.h/.cpp` | Limiter member, `rumble()` with its verdict, `testRumble()` slot, the stop in `setArmed(false)` | +75 | clean |
| `core/Ui/ApiHandlers/JoysticksHandler.h/.cpp` (new, commercial) | `joysticks.rumble`: schema, argument checks, license check, the call, the reply | +150 | new |
| `core/Ui/ApiHandlers/UiHandlers.cpp` | Include and one `registerCommands()` line in the commercial block | +2 | clean |
| `core/Ui/CMakeLists.txt` | Three source lines in the commercial block | +3 | clean |
| `core/Api/API/CommandCapabilities.cpp` | One name in the plain table | +1 | clean |
| `core/Api/API/SealedPolicy.cpp` | One name in `kAllowed` | +1 | clean |
| `app/rcc/ai/command_safety.json` | One name in `confirm` | +1 | clean |
| `app/qml/Dialogs/JoystickDeviceView.qml` | The **Test Rumble** button and its tooltip | +22 | clean |
| `app/tests/tst_joystick_rumble.cpp` (new), `app/tests/CMakeLists.txt` | AC12, AC13 | +160 | new / clean |
| `tests/integration/test_joystick_rumble.py` (new) | AC14 | +45 | new |
| `doc/help/API-Reference.md` | A "Joysticks Commands - Pro (1)" section, hand-written like its neighbours | +22 | clean |
| `doc/help/Joysticks.md` | "Rumble": the button, the command, an `apiCall` example, the limits | +16 | clean |
| `app/rcc/ai/skills/output_widgets.md`, `doc/claude/architecture/dashboard.md` | The command, R15 and the limits | +10 | clean |
| `doc/claude/specs/0148-portable-joystick-bindings/spec.md` | One amendment line: its "no rumble" non-goal is lifted here (the 0140 row above carries the same line) | +3 | clean |
| Generated, never typed: `core/Api/API/CommandSafetyTable.cpp`, `app/rcc/api/api-schema.json`, `SerialStudio.js`, `SerialStudio.lua`, `sdk-symbols.json`, `proto-fields.json`, `app/rcc/ai/search_index.json` | One command's worth each. The schema snapshot comes from a built binary (`--dump-api-schema`), so it is the maintainer's step; `sanitize-commit.py` regenerates the rest from it | about +60 | clean |
| **Total** | code about 905 / tests about 590 / docs about 115 / generated about 60 | **about 1,670** | |

The rumble rows add about 660 lines to the 1,010 of the original table.

Specs 0140 and 0148 landed at 2.2 and 1.29 times their tables. This table carries about 1.3
for the C++ and the test file; `Joysticks.cpp` is 993 lines today, grows by about 265 with
both parts of this spec, and stays under the 1,500-line cap.

The 0148 column was true when the table was written. Spec 0148 has since been committed. A
`git status --short` taken on 2026-12-28 while the rumble rows were written shows this spec's
own first part under way (`FrameKeys.h`, `ProjectModel.h/.cpp`, `ProjectLoader.cpp`,
`ProjectPersistence.cpp` and the translation files modified) and no file of a rumble row
touched, which is what "clean" means in those rows. `Joysticks.h/.cpp`, `Joysticks.qml`,
`core/Ui/CMakeLists.txt` and `app/tests/CMakeLists.txt` are shared between the two parts: the
rumble edits go in after the first part's edits to them, in the same session.

Not in this lane: translations; help screenshots; the mirror protocol; and
`examples/Gamepad Flight Game/`, which belongs to the session that made it. Two follow-ups
for its owner once this ships: turn the setting on in that example (one line), and add a
telemetry field for "something exploded" and "game over" that the example's Canvas script
turns into `joysticks.rumble` calls.

### Hotpath & threading impact

- **Touches the hotpath?** No. No file among `FrameReader`, `CircularBuffer`, `FrameBuilder`
  or the dashboard draw path is edited.
- **New cross-thread signal/slot?** No. `connectDevice()` and the bus publish run on the GUI
  thread, as does the joystick module. The subscription is one message per connect request:
  command rate, which is what the bus is for. One new single-shot timer per connect.
- **New input to a cached hotpath flag?** No.
- **Timestamp ownership** — unchanged; joystick input is not data and is never stamped.
- **GUI-thread cost.** Starting the joystick library took 44 to 57 ms in the premise check. It
  happens once per run, only for a project with the setting on and a bound control, and from a
  queued call so it does not sit inside the connection manager's `connectedChanged` emission.
- **Rumble.** Not on the hotpath and no new cross-thread hop. Every command runs on the GUI
  thread, where `UI::Joysticks` and the joystick library live. A Canvas widget's script is
  already there. A control script's `apiCall` is marshalled to it (scripting.md, "Control
  Script"). A frame parser's `apiCall` uses the existing blocking dispatch that parks the
  pipeline for the length of the call (`ScriptApiCall.cpp:326-341`): that cost is per call and
  is the same for every command, and the 50 ms limit does not remove it, because a dropped
  request has already made the trip. The manual therefore says to call the command on the
  event (the frame where the explosion starts), from the Canvas widget or the control script,
  and not on every frame from the parser. The handler itself is argument parsing, a few
  comparisons and one library call.

### Data model, API and UI

- **Project JSON.** Root key `joystickControlOnConnect: true`, absent when off. No migration:
  old files read as off and old builds ignore the key. The setter is not license-gated (the
  flag does nothing by itself; turning control on already is), which is why no licensing file
  is touched. The loader writes the member directly, as it does for `frozen`.
- **Undo.** The setter opens a `ProjectUndoScope` labelled "Toggle Joystick Control on
  Connect". Undoing it while connected changes the stored flag only: control that is on stays
  on, per R4.
- **Per-machine settings.** Group `Joysticks/OnConnect/<project key>/<slot>` with three
  values: `confirmed` (the identity), `name` (for the "different joystick" text) and `asked`
  (the identity the box was last shown for). The project key is the SHA-1 of the cleaned
  project file path, the scheme `API::LaunchConsent::keyFor` uses; a project with no file gets
  an in-memory record that ends with the run.
- **Identity.** Taken from the same gamepad API spec 0148 reads the device through. A device
  the library opens as a gamepad (`isGamepad`, layout `Standard`) has the one identity
  `standard:` followed by the name it reports, so the same model matches on any connection and
  another model does not. Any other device (layout `Device`) has the library's
  GUID as its identity, or its name when the GUID is empty, as slot persistence already falls
  back. Never the ordinal that tells two identical pads apart, and never the per-run instance
  number. For a device that is not a standard gamepad the stored name is kept for the message text only.
- **Why per project and per machine.** Per machine, because the question is "has the person at
  this computer agreed", and a record inside the project file would travel with a downloaded
  project and answer for them. Per project, because agreeing that this pad may fly a game says
  nothing about a project that drives a motor.
- **API.** The setting gets no command: it is reachable through whole-project load and save
  like any root key, and no command sets it alone. One new command, `joysticks.rumble` (see
  Rumble). It reads and writes no project data, keeps no setting, and is not undoable.
- **Rumble UI.** One **Test Rumble** button in the device view of the Joysticks window. No
  project-file key, no per-machine setting, no Preferences row.
- **UI.** The toggle sits in the Project Editor's project settings popup below **Fast Lua
  Execution**, visible only in commercial builds. The Joysticks window gains one line of text.
  The message box uses `Misc::Utilities::showMessageBox` with `QMessageBox::Warning`,
  `Open | Cancel`, default `Open`, and button texts "Open Joysticks" and "Keep Off".
- **Singletons.** None added. `UI::JoystickOnConnect` and `UI::JoystickRumbleLimiter` are
  members of `UI::Joysticks`. The new handler adds one `UI::Joysticks::instance()` call site
  inside the Ui library.

### Tradeoffs

| Decision | Options | Chosen + why |
|----------|---------|--------------|
| Overall shape | **Project asks, hand confirms**: project setting plus a per-machine record of the joystick the user turned control on with. **Ask once per project**: a per-project, per-machine yes or no, never comparing joysticks (the smallest version, about a third of the size: no identity, no swap check; drops R7, R8's "different joystick" and R10). **One-click banner**: no automatic turn-on; the dashboard shows a "Turn on Joystick Control" banner after each connect (keeps spec 0140 R7 word for word; drops the request itself, since it is still a click per connect). **Preferences switch**: one per-machine "turn on when connected" option and no project setting (breaks the assumed "part of project settings"). **Remember last state**: control comes back on if it was on at the last disconnect (breaks spec 0140 R7 outright) | Project asks, hand confirms. Ask-once cannot tell the game pad from the wrong controller left in slot 1, which is the case the maintainer named. The banner does not remove the step. A Preferences switch turns control on for every project with a binding, including a robot project opened only to look at data. Remember-last-state makes a reconnect resume control, the one thing 0140 ruled out |
| What confirms a joystick | Turning Joystick Control on by hand. A **Yes** button in the message box. A new **Confirm** button in the Joysticks window | The switch. The user confirms by doing the thing being automated, with the live view of the joystick in front of them, and no new control is added. A Yes button in the box would let a click-through agree without looking at the joystick, and the box answers Ok by itself on the offscreen platform |
| Confirm only while the setting is on | Record on every manual turn-on. Record only when the project has the setting | Only with the setting. Otherwise a project edited from outside to carry the setting would find a confirmation waiting from a time the user had not seen the setting |
| Which connects count | Any connect. Only one the user asked for in the window | Only the user's. Spec 0140 kept turning control on away from API clients as an undecided consent question; a connect that turns it on would be a side door. It also keeps every box away from API-driven tests |
| A link that comes back by itself | Turn control back on. Leave it off and say so. **Restore it from rest** | Restore from rest (maintainer, 2026-12-28): only when control was on at the drop and the drop was not the user's disconnect, and with every bound control sent to its rest value first, because the device may have restarted into a different state. Leaving it off cost a keypress after every drop on a flaky link |
| A joystick plugged in after the connect | Turn on then. Stay off | Stay off. A wireless pad that wakes in a drawer must not turn control on; the connect is the moment the user is at the computer |
| What counts as the same joystick | **By name** for a standard gamepad, by device for the rest. **Follow the layout**: any standard gamepad equals any other. **By device**: the GUID for every joystick, so the same pad on a cable asks again. **By vendor and product id** | By name (maintainer, 2026-12-28): another person's different pad under the same number must ask, and the name survives a change of connection where the GUID does not. The reasoning for the rejected layout rule follows. Spec 0148 made a standard gamepad's inputs the same on every pad and every operating system, so swapping one for another cannot move a binding to a different physical input, which is the risk this check exists for. Comparing GUIDs would ask again for a swap that 0148 made safe, and would ask twice for one pad on Bluetooth and on a cable. A device with its own numbering keeps the strict comparison, because there a different model does mean different inputs under the same numbers. Cost: the check does not tell the user's own gamepad from somebody else's |
| After **Keep Off** | Ask again next connect. Ask again next launch. Never ask again for that joystick | Never again for that joystick. The window's text says what is waited for, and one switch confirms. The other two break "ask at most once" |
| Where the toggle lives | Project settings in the Project Editor. A checkbox under the switch in the Joysticks window. Both | Project settings: it is what was asked for, it is where the other per-project toggles are, and an operator cannot reach it. The window shows the state as text |
| Setter license gate | Gate enabling, like freeze. No gate | No gate. A commercial build without a license or trial cannot connect at all, so the flag is inert there, and an ungated setter keeps this change out of the licensing surface |
| Where the request is noticed | The `ConnectionAboutToOpen` bus message. A new signal on the connection manager. Sampling at `connectingChanged` | The bus message: already published at exactly the user and API entry point, in project mode only, and never by a driver's own reopen. No edit to the connection manager |
| How a script asks for a rumble | **An API command** reached through `apiCall`. **A script function** `joystickRumble(strength, ms)` installed in every script engine. **A project-file rule**: "rumble Joystick 1 when dataset X goes above Y", edited in the Project Editor | The command (maintainer, 2026-12-28: "we can use API calls for that"). It is one handler, and every script engine, the API server, MCP and the assistant get it at once. A script function needs an install in each engine (parser JS and Lua, transforms, Canvas, control script, macros), a dry-run recorder for each, and still leaves API clients without it. A project-file rule breaks the assumed "nothing about rumble is stored in the project": it adds a key, an editor, undo, and a second evaluator of dataset values, for something three lines of script already say |
| Rumble with Joystick Control off | Refuse a command, allow the button. Allow both. Refuse both | Refuse the command, allow the button. A project or a client must not shake a pad the user has not switched on; the button is pressed by the person holding the pad, who is asking to feel it |
| Capability class | Plain. `WritesDevice`. A new "haptics" capability with its own consent | Plain. `WritesDevice` would tie a buzz to the consent for writing bytes to the telemetry device, which is the wrong question to ask the user. A new consent is a fourth prompt for the most harmless command in the table, against "ask at most once" |
| A request that arrives too soon | **Drop it**, reply `sent: false`. Keep the latest and send it when the 50 ms end. Send it if it is stronger than the one playing | Drop. No timer and no state beyond one time per slot. Cost: an explosion and a game over 10 ms apart yield one pulse; a script that wants both sends the stronger one, and the example does |
| Out-of-range strength and duration | Clamp and report. Refuse as a bad argument | Clamp. A game computing strength from a score should not have to guard 1.02. Missing or non-numeric arguments, and a duration of 0 or less, are still refused |
| Knowing whether a pad can rumble | Do not know (R20). Add a "can rumble" query to the joystick library and hide the button or refuse the command | Do not know, for now. The library's `rumble` returns nothing and discards SDL's result (`SDL_Joysticks.cpp:189`); a query is a change to `lib/QJoysticks` that this spec does not need. The tooltip says what to expect |

### Risks

- **The origin test is the weakest link.** It relies on `remoteDispatchActive()` being true
  while an API client's or a script's `io.connect` runs `connectDevice()`. Read in code for TCP,
  MCP, gRPC and scripts; **not verified** for the in-app assistant, which uses a separate
  policy scope. If the assistant's connect reads as the user's, control could turn on after an
  assistant tool call, for an already confirmed joystick. T1 of the implementation is to
  settle this with a test; the fallback is to also treat an active dispatch-policy scope as
  "not the user".
- **A stale request.** The user connects, the dial fails, and a driver that retries by itself
  connects minutes later. The request mark must die when the attempt ends without a
  connection, or control turns on when nobody is watching. AC4 pins it.
- **A modal at the wrong moment.** `showMessageBox` runs a nested event loop. Called from
  inside `connectedChanged` or the joystick poll it would re-enter both. It is always queued,
  and never shown for a connect that was not the user's. The integration suite is the net: a
  stray modal poisons every later test.
- **The UI driving surface.** A remote client with the interface-driving consent can flip the
  switch by its `objectName`, which confirms. That consent already covers driving the window;
  named here so it is a decision and not a surprise.
- **A remote edit of the bindings.** A client that rebinds controls in a project whose joystick
  is confirmed changes what the next automatic turn-on drives. The same client can already do
  that to a session the user turned on by hand; this spec adds no new reach, and the record
  is keyed by project path, not by the bindings.
- **Two pads of one model pass as one.** Nothing a gamepad reports separates them. A pad whose
  mode switch changes the name it reports asks once per mode. A joystick that is not a standard
  gamepad is compared by GUID: the same device on another connection asks again. **Not
  measured:** the 8BitDo's name on a cable and on its dongle.
- **Telling a dropped link from the user's disconnect (R12).** **Not verified** in code: the
  design needs the user's disconnect and a link loss to be distinguishable where the joystick
  module sees the connection go. An early implementation task settles it by reading the
  connection manager; if they cannot be told apart, R12 falls back to leaving control off.
- **A pad the library stops recognising.** A gamepad confirmed as standard that shows up as
  "this joystick only" on another day (a changed mapping variable, a driver update) is a
  different joystick and asks again. That is the safe direction.
- **Operators.** A runtime deployment shows the first-time box once per station. An operator
  cannot turn the setting off or forget a confirmation. Ctrl+Shift+J is their off switch.
- **The settings file.** Confirmations accumulate one group per project path. Small, and
  never read on a hot path.
- **Spec 0140's wording.** The manual, the dialog text ("Control always starts off") and
  `dashboard.md` all state the old rule; each is in the file table so none is left stale.
- **Rumble: what the library call costs on the GUI thread.** **Not measured.** One
  `SDL_RumbleJoystick` is expected to be a queued or short HID write, and the limiter holds it
  to 20 a second per joystick. The check: time 100 `joysticks.rumble` round trips from an API
  client with the 8BitDo pad on Bluetooth. If one call takes more than a few milliseconds,
  raise `kRumbleMinIntervalMs`.
- **Rumble: "a new request replaces the one playing" and "strength 0 stops it".** Both are
  SDL's documented behaviour for `SDL_RumbleJoystick`, **not verified** here. AC16 checks both
  by hand; if either fails, R16's wording is corrected, not worked around.
- **Rumble from a frame parser.** A parser that calls the command on every frame parks the
  pipeline once per frame. That is true of any `apiCall` from a parser today; the command adds
  an attractive reason to do it. The manual's example calls it from the Canvas widget.
- **Rumble: an API client buzzing the pad.** Any connected client can do it without a prompt
  while Joystick Control is on. Bounded by R16, stopped by turning control off, and it reaches
  nothing but the motor. Named here so it is a decision.
- **Rumble: the schema snapshot.** `api-schema.json` is written only by a built binary and CI
  fails when it differs from what the binary registers (project.md, "Generated API
  Surfaces"). The three command-table tests read that snapshot, so the tables, the safety
  manifest and the snapshot land together, after the maintainer's build.
- **Rumble: the singleton census.** The handler's `UI::Joysticks::instance()` is a new call
  site. **Not verified** whether the census counts it as growth; if it does, it is re-seeded
  with `--accept` and named in the hand-off.

### Tests

- **AC1, AC10** — `tst_frame_serialization.cpp`: round trip, absent key, no key when off, undo
  and redo; built in both editions.
- **AC2 to AC6** — `app/tests/tst_joystick_on_connect.cpp` (new), in the style of
  `tst_joystick_router.cpp`: links `JoystickOnConnect.cpp` and nothing else from the module,
  feeds it slot, identity and name by hand, and points its store at a `QSettings` on a
  temporary ini file.
- **AC9** — `pytest tests/integration/` by the maintainer against a running app.
- **AC11** — `--benchmark-hotpath` in CI; no hotpath file is edited.
- **AC7, AC8** — the maintainer with hardware.
- **AC12, AC13** — `app/tests/tst_joystick_rumble.cpp` (new), Pro configure only, like
  `tst_joystick_router` (`app/tests/CMakeLists.txt:2971-2979`). AC12 drives
  `UI::JoystickRumbleLimiter` with times passed in by hand. AC13 builds a `QJoysticks` over a
  `ScriptedJoysticks` backend (`QJoysticks.h:73`), sends what the limiter let through, and
  reads `rumbleCount()` (`ScriptedJoysticks.cpp:70`, `86-90`). No test in `app/tests/` links
  the joystick library today, so AC13 needs `QJoysticks` in the test's `LIBS`; **not
  verified** that the target links cleanly there. If it does not, AC13 is dropped, AC12 stays,
  and AC16 is the evidence that a request reaches a pad. `UI::Joysticks` itself is not
  unit-tested: it builds its own SDL-backed `QJoysticks` in `start()` (`Joysticks.cpp:790`)
  and has no seam for a scripted backend.
- **AC14** — `tests/integration/test_joystick_rumble.py` (new): the argument refusals and the
  control-off refusal need no joystick. When the running app has no license or trial the last
  case gets the license refusal instead; the test accepts either `OPERATION_FAILED` text and
  asserts only that nothing was sent.
- **AC15** — the three existing table tests, which compare the tables to the schema snapshot
  (`tst_command_capability_registry.cpp:38`, `100-125`), plus CI's `--dump-api-schema`
  comparison (`ci.yml:440-443`).
- **AC16, AC17** — the maintainer with the 8BitDo pad, and the GPL leg.

## Implementation Notes (2026-12-28)

What the code settled or changed against the design above.

- **AC1** is an integration test, not `tst_frame_serialization` (see AC1).
- **R12, telling a drop from a disconnect:** settled. `IO::ConnectionManager::lastCloseRequested()`
  is true for the user's or a client's disconnect and false when the driver lost the link.
- **R12, the rest values:** the router gained one method, `JoystickRouter::restBound()`, which the
  design said it would not need. It re-sends the rest value of every Position axis and switches
  off every Hold control, the two kinds spec 0140 rests when a joystick goes away. A Rate
  control and a toggled control keep their value, and an emergency stop is never released.
- **The origin test, the assistant:** settled by reading. The assistant dispatches under a
  `DispatchPolicyScope` only, which `remoteDispatchActive()` does not see, so the connect
  request also counts an active dispatch-policy scope as "not the user".
- **A run with no screen** (the `offscreen` platform) never turns control on: the message box
  answers itself there.
- **The decision is read 250 ms after the link opens**, so the joystick library, started at that
  moment in a project with the setting, has listed its devices. If a pad takes longer to
  appear the connect is decided with no joystick and control stays off; AC7 is the check.
- **`ProjectLoader.cpp` is 1,502 lines**, 2 over the translation-unit cap, after the two lines
  this spec adds. Left for the maintainer: move a block out, or accept the new count.
- **Not compiled.** `scripts/syntax-check.py` passes on every library source; the three test
  sources have no compile entry and are unchecked. No test has run.

## Open Questions

Each has the answer the design assumes; a different answer changes the named requirement only.

1. **A link that reconnects by itself (R12).** Decided 2026-12-28: control comes back if it
   was on at the drop, after the bound controls are sent to rest.
2. **After Keep Off (R8).** Assumed: never ask again for that joystick in that project.
   Alternative: ask again at the next launch. Recommended: never again, per the ask-once rule.
3. **Another standard gamepad (R7).** Decided 2026-12-28: compared by name, so a different
   model asks once.
4. **A switch to stop this on one computer.** Assumed: none. A user who does not want a
   project turning control on turns the project setting off; an operator uses Ctrl+Shift+J.
   Recommended: none now; a Preferences row is easy to add if an operator asks.
5. **The toggle's home (R1).** Assumed: the Project Editor's project settings only.
   Alternative: also a checkbox in the Joysticks window. Recommended: project settings only.
6. **The example project.** Should `examples/Gamepad Flight Game` have the setting on?
   Recommended: yes, it is the case the feature was asked for, and the first-time box is a
   fair introduction for someone who just downloaded it. Not in this spec's files.
7. **The assistant's connect** (Risks, first item). Recommended: treat it as not the user's.
8. **Rumble for API clients without a prompt (R14).** Assumed: yes, while Joystick Control is
   on. Alternative: scripts only, with the command classed as control-script only so remote
   clients are refused. Recommended: allow; it is bounded and reaches only the motor.
9. **Test Rumble without a license or trial (R18).** Assumed: the button works whenever the
   window shows a joystick, as the live readings do. Alternative: ask for Pro, as the switch
   does. Recommended: let it work; it drives nothing.
