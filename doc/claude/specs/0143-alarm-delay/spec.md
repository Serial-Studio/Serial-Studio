---
spec: 0143-alarm-delay
title: Alarm delay for alarm bands
status: draft        # draft -> approved -> in-progress -> done | shelved
created: 2026-12-28
author: Alex Spataru
---

# Spec 0143 — Alarm delay for alarm bands

> **Step 1 of 2 — what, why, and the design.** Everything above **Design** is readable without
> the codebase: no file paths, no class names, no signal wiring. Gate: do not start
> `/ss-implement` until a human marks this `approved`. It is the only gate.

## Problem / Motivation

A value that touches a Warning or Critical band for one display tick raises an alarm point,
starts the audible and posts a notification. Electrical noise on a thermocouple, a pressure
transient when a valve opens, or one corrupt reading that passes its checksum all do this. The
operator acknowledges an alarm for a condition that was over before they looked.

The two levers that exist do not address it. The deadband is hysteresis in the value: it stops
an alarm from re-triggering while the value hovers at an edge, and by its own rule it never
delays a step up in severity. The three-second cooldown limits how often a notification is
posted, not whether the point is raised or the sound plays. What is missing is the on-delay
that alarm practice (ISA-18.2) pairs with the deadband: the value has to stay in the band for
a set time before it counts.

## Goals

- A dataset can require its value to stay in an alarm band for a set time before the band
  alarms.
- A spike shorter than that time raises no point, no sound and no notification.
- A value that stays in the band alarms after the delay even if no further data arrives.
- A dataset without the option alarms exactly as it does today.

## Non-Goals

- No delay on the way out: leaving a band clears it at once, as today. The deadband is the
  tool for chatter at an edge.
- No per-band delay. The delay is per dataset, like the deadband.
- No change to what a widget draws: a face takes the band's colour the moment the value enters
  it, delayed or not.
- No change to the cooldown, the deadband rule, the applicability rule or the sequences.
- No record of spikes that the delay filtered out.

## Requirements

1. **R1 — The option.** Every dataset has an *Alarm Delay* in seconds, zero by default, shown
   and stored under the same conditions as the Alarm Deadband.
2. **R2 — The rule.** With a delay above zero, a move into a more severe band takes effect for
   alarm purposes only after the value has been at that severity or above, without
   interruption, for the delay. Until then the dataset keeps the alarm state it had.
3. **R3 — Every step up waits.** The delay applies to each increase in severity: normal to
   Warning, normal to Critical, and Warning to Critical. Time spent at Critical counts toward a
   pending Warning.
4. **R4 — Steps down do not wait.** A move to a less severe band or out of every band takes
   effect at once, subject to the deadband as today, and cancels any pending step up.
5. **R5 — Fires without new data.** If the value enters a band and the source then delivers
   nothing more, the alarm is raised when the delay elapses, within one second.
6. **R6 — Sampling.** The value is judged at the display rate, as band evaluation is today. A
   dip out of the band and back between two display ticks is not seen and does not restart the
   delay.
7. **R7 — First value and reveal.** A value already in a band when the link opens, or when a
   dataset marked *Alarms only while visible* comes on screen, starts the delay at that moment.
8. **R8 — What is delayed.** The alarm point, the audible and the notification are delayed
   together. The notification cooldown applies after the delay, unchanged.
9. **R9 — Editor, file and API.** The dataset form shows *Alarm Delay (s)* beside the Alarm
   Deadband, editable in a multi-selection, one undo step per change. The project file stores
   it only when above zero. The dataset update and per-dataset option commands read and write
   it, and a dataset read returns it. A negative or non-finite value is refused.
10. **R10 — Device declarations.** A device that declares its own dashboard can state the
    delay, in the same way it states the deadband.
11. **R11 — Build parity.** Identical in GPL and commercial builds and in operator deployments.

## Acceptance Criteria

- [ ] **AC1 (R2, R3, R4)** — A unit test tabulates the rule over a sequence of (time, band
  severity) samples: a spike shorter than the delay raises nothing; a stay longer than the
  delay raises once, at the delay; Warning then Critical inside one delay raises Critical one
  delay after the Critical entry and Warning one delay after the Warning entry; leaving the
  band cancels the pending step.
- [ ] **AC2 (R1)** — The same unit shows that a delay of zero reproduces the current behaviour
  sample for sample, and the existing deadband unit suite passes unchanged.
- [ ] **AC3 (R2, R8)** — Integration: a gauge dataset with a 2 s delay is driven into its
  Critical band for 0.5 s and back; the alarm state never lists the point and no notification
  is posted.
- [ ] **AC4 (R5)** — Integration: the same dataset is driven into the band and the sender then
  stops; the point appears between 2 s and 3.5 s after entry.
- [ ] **AC5 (R7)** — Integration: with *Alarms only while visible* on and the value in the
  band, switching to the dataset's workspace raises the point about one delay later, not at
  once.
- [ ] **AC6 (R9)** — Integration: the delay set through the API is present in the saved project
  and survives a reload; a project that never set it saves without the key; a negative value is
  refused with a message naming the field.
- [ ] **AC7 (R9)** — Maintainer observation in the editor: the field sits beside the Alarm
  Deadband, appears only when the dataset's bands are drawn, shows Mixed in a multi-selection
  whose members disagree, and undoes in one step.
- [x] **AC8 (R10)** — The generated declaration vocabulary carries the property and its
  generator check passes.
- [ ] **AC9 (constraint)** — `--benchmark-hotpath --min-fps 256000` passes; band evaluation
  still runs at the display rate.

## Constraints & Invariants

- **Deciding constraint:** whether a dataset alarms keeps one home. The delay is a term of that
  one evaluation; no widget, script hook or API handler applies its own timing.
- The deadband's guarantee is amended, not removed: with a delay of zero an escalation is still
  immediate. With a delay above zero an escalation waits, which is what the option asks for.
- Band evaluation stays at the display rate and off the frame path.
- A rebuilt tracker re-seeds silently, as today; a rebuild does not shorten or restart a
  pending delay in a way that could fire an alarm early.
- The property is declared once, in the dataset property manifest, and every generated surface
  comes from it.
- No project-file schema change and no version bump.

## Premise Check

- **Question:** does a value that sits in a Warning or Critical band for one display tick
  raise the point and the sound today? If the cooldown or the deadband already absorbed it,
  this spec would add nothing.
- **Measured:** by reading the evaluation; the application was not running. A band change
  emits the transition to the annunciator on the same pass that detects it, before the
  cooldown, and the annunciator raises the point for severity 2 or 3 on that call. The cooldown
  that follows gates only the notification post. The deadband function returns false whenever
  the candidate band is more severe than the active one, so it cannot hold back an entry.
- **Verdict:** the premise holds: one tick in the band is a full alarm. Not measured: how
  often real projects see such spikes; the request came from the alarm-practice side, not from
  a recorded incident.

## Design

### Approach

`UI::AlarmMonitor`'s tracker gains a delay, a pending band index and the time that band was
first seen. `resolveBand` keeps its deadband step; a new pure rule beside it,
`UI::AlarmDelay::settles()`, decides whether a more severe candidate may replace the active
band yet. While it may not, `processValue` returns the active band and records the pending
one. Because evaluation only runs when data arrives, the monitor also arms one single-shot
timer for the earliest pending deadline and re-evaluates the pending trackers from their
current values when it fires. The property is a registry row cloned from `AlarmDeadband`.

Candidates considered:

- **Dataset delay in the monitor** (chosen): above.
- **Per-band delay**: a field on every band. Four times the editor surface and a second place
  where the declaration, the API and the manual must agree.
- **Off-delay as well**: a second field for the way out. The deadband already covers a value
  that hovers; a second time constant makes "why is it still alarming" harder to answer.
- **Notification-only delay**: delay the notification post and leave the point and sound.
  About a third of the size; drops R8, so the spike still sounds.

### Affected files

| File | Change | ± lines |
|------|--------|---------|
| `core/Ui/UI/AlarmDelay.h` (new) | the pure rule, beside `AlarmDeadband.h` | +45 |
| `core/Ui/UI/AlarmMonitor.h` / `.cpp` | tracker fields; the pending step in `processValue`; the deadline timer and `evaluatePending()`; reveal and seeding start the delay | +95 |
| `app/rcc/properties/dataset.json` | the `AlarmDelay` property, its validator entry, form row and key list entry | +40 |
| `core/Core/DataModel/Frame.h`, `FrameKeys.h` | `Dataset::alarmDelay`, `Keys::AlarmDelay` | +3 |
| `core/Core/DataModel/PropertyValidators.h` / `.cpp` | `delayNonNegative` | +14 |
| `scripts/generate-property-registry.py` | the validator in the map | +1 |
| Generated, by the script: `DatasetSerialization.cpp`, `DatasetRegistry.h`, `DeclarationVocabulary.h`, `DatasetForm.cpp`, `DatasetApiFields.cpp`, `proto-fields.json`, `serialstudio-typed.proto`, the three firmware vocabularies | regenerated, never hand-edited | about +60 |
| `app/tests/tst_alarm_delay.cpp` (new), `app/tests/CMakeLists.txt` | AC1, AC2 | +170 |
| `app/tests/tst_property_validators.cpp` | the validator | +15 |
| `tests/integration/test_alarm_delay.py` (new) | AC3 to AC6 | +150 |
| `doc/help/Widget-Reference.md`, `Aural-Alerts.md`, `Project-Editor.md`, `API-Reference.md` | the option beside the deadband | +25 |
| `doc/claude/architecture/dashboard.md` | the pending step and the timer | +8 |
| `app/rcc/ai/skills/alarms.md`, `dashboard_layout.md` | the option, for the assistant | +8 |
| **Total** | code 198 + generated 60 / tests 335 / docs 41 | **+634** |

`app/rcc/api/api-schema.json` changes with the property and can only be written by a built
binary. `sanitize-commit.py` runs because a generator input changed.

### Hotpath & threading impact

- **Touches the hotpath?** No. The monitor runs on the GUI thread on the dashboard's update
  notification, once per display tick at most. The added work per tracked dataset is two
  comparisons when no step is pending. Benchmark plan: AC9, expected unchanged.
- **New cross-thread signal/slot?** No. The deadline timer lives on the GUI thread.
- **New input to a cached hotpath flag?** No.
- **Timestamp ownership** — unchanged. The delay is timed with the GUI thread's monotonic
  clock; no sample is stamped.

### Data model, API and UI

- Project file: optional dataset key `alarmDelay` (seconds, double), written only when above
  zero, range 0 to 3600.
- API: field `alarmDelay` on the dataset verbs, generated from the manifest; refused when
  negative or not finite.
- Editor: a float field in the widget section, visible when the dataset's bands are drawn,
  with the same undo coalescing as the deadband.
- Label and description: *Alarm Delay (s)*, "How long the value must stay in a band before
  that band alarms. Stops a short spike from raising an alarm. Use 0 for none."

### Tradeoffs

| Decision | Options | Chosen + why |
|----------|---------|--------------|
| Escalation to Critical | waits / immediate | Waits: a Critical spike is the case the option exists for. A project that wants an instant Critical leaves the delay at zero. |
| Time at a higher severity | counts toward the lower / does not | Counts: a value that went straight to Critical has been "at Warning or above" the whole time. |
| Firing without data | timer / only on the next sample | Timer: otherwise a source that sends one bad value and stops never alarms. |
| Reveal with the option on | delay from the reveal / alarm at once | From the reveal: spec 0105 remembers nothing across a hide, so there is no entry time to count from. |
| Unit and range | seconds 0 to 3600 / milliseconds | Seconds: matches how the cooldown and the sound intervals are stated. |

### Risks

- **Tracker rebuilds.** A layout rebuild clears the trackers. A pending step is lost and
  starts again on the next evaluation, which can only delay an alarm. The rebuild must not
  leave the timer pointing at a tracker that is gone; the timer re-reads the list when it
  fires.
- **Interaction with the deadband.** Both rules run on one candidate. The order is fixed:
  deadband first (may hold the active band), delay second (may hold back a step up). AC1 pins
  it.
- **The annunciator's reap and re-seed.** A point that never got raised has nothing to
  reconcile; a point that was raised and then rebuilt re-seeds silently as today.
- **Generated surfaces.** The gRPC field ledger is append-only; the new field takes the next
  number and nothing is renumbered.
- **Declaration vocabulary.** Firmware that predates the property never sends it; firmware
  that sends it to an older application is refused by name, as any unknown key is.

### Tests

- AC1, AC2: `app/tests/tst_alarm_delay.cpp`; `ctest -R "tst_alarm_delay|tst_alarm_deadband"`.
- AC3 to AC6: `tests/integration/test_alarm_delay.py` against a running app.
- AC7: the maintainer, in the editor.
- AC8: `scripts/generate-property-registry.py --check`.
- AC9: `--headless --benchmark-hotpath --min-fps 256000`.

## Amendment 1 — found while implementing (2026-12-28), awaits re-confirmation

The code for this spec is in the tree. Two things differ from the approved text, which is why
the status is back at `draft`:

- **A rebuild would have re-raised an active alarm.** The Risks section said a tracker rebuild
  "can only delay an alarm". That was wrong for an alarm that is already active: a layout
  rebuild re-seeds every tracker, and with a delay the seed reports "no band" until the delay
  elapses, so the annunciator would clear the point and raise it again one delay later, with
  its sound. The implementation therefore keeps a delayed tracker's state across a rebuild
  whose bands and visibility gate are unchanged (`carryDelayState`), and a hard reset (link
  open, disconnect, player open) goes through a new `resetTrackers()` slot that carries
  nothing. Datasets without a delay re-seed exactly as before.
- **A held-back seed settles silently.** With no delay, a value already in a band when the
  link opens raises the point and posts no notification. With a delay the same case now raises
  the point one delay later and still posts no notification (`quietSeverity`); a reveal under
  *Alarms only while visible* notifies, as it does today. The silence covers the severity held
  at the seed and no more: a step further up that began after the link opened notifies.
- **Size.** Net +1,008 lines against the approved +634 (1.59 times): the monitor is +178
  against 95 (the carry and the timer), the rule header 126 against 45, the unit test 214
  against 170 and the integration test 300 against 150.

Not compiled and not run: this machine has no compile database and no clang, the unit tests
need a build, and the integration tests need a running app. AC8 is the only criterion checked
here. The unit test's expectations were replayed against a line-for-line Python port of the
rule and all hold.

**Open after the static review (2026-12-28).** Fixed there: a Critical entry that began after
a held-back seed was silenced with it. Left for a decision: a delay outside 0 to 3600 is
refused by the API, zeroed by a device declaration, and stored as typed by the form and the
project reader (then clamped while running); and a non-numeric `alarmDelay` over the API reads
as 0, as `alarmDeadband` already does, which is the generator's rule for every number field.

## Open Questions

Decided by the maintainer on 2026-12-28:

- A step up to Critical waits for the delay like any other step up. A project that wants an
  instant Critical leaves the delay at zero.

Still open, with the default this spec takes:

- Should the notification text say how long the value had been in the band when the alarm was
  raised? Recommendation: no; the text stays as it is.
- Is 3600 s the right upper bound? Recommendation: yes; a longer delay is a different feature
  (a rate-of-change or duration rule).
