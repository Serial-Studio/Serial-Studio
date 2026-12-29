---
spec: 0143-alarm-delay
phase: tasks
updated: 2026-12-28
---

# Tasks 0143 — Alarm delay for alarm bands

> **The ordered checklist.** `/ss-implement` decomposes the Design in [`spec.md`](./spec.md)
> into units that are small, ordered, and *individually verifiable*, works the list top to
> bottom and keeps the boxes current. No approval gate: the spec was the gate.

## Tasks

### T1 — The property: field, key, validator, manifest entry

- **Files:** `core/Core/DataModel/Frame.h`, `FrameKeys.h`, `PropertyValidators.h` / `.cpp`,
  `app/rcc/properties/dataset.json`, `scripts/generate-property-registry.py`
- **Does:** Adds `Dataset::alarmDelay`, `Keys::AlarmDelay`, `isValidAlarmDelay` (finite, 0 to
  3600) and the `AlarmDelay` manifest entry cloned from `AlarmDeadband`. The property is
  declared once, in the manifest.
- **Verify:** `python scripts/generate-property-registry.py --check` reports only the drift
  T2 resolves; syntax-check on the two `.cpp`/`.h` pairs.
- **Deps:** none
- [x] done

### T2 — Regenerate the generated surfaces

- **Files:** the generated TUs, `proto-fields.json`, `serialstudio-typed.proto`, the firmware
  vocabularies
- **Does:** Runs the generator. Never hand-edits a generated file; the gRPC ledger is
  append-only.
- **Verify:** `python scripts/generate-property-registry.py --check` clean; AC8.
- **Deps:** T1
- [x] done

### T3 — The pure rule

- **Files:** `core/Ui/UI/AlarmDelay.h` (new), `core/Ui/CMakeLists.txt`
- **Does:** `UI::AlarmDelay::step()`: per-severity "at this severity or above since" times,
  the band a settled step reports, and the next deadline. Deadband first, delay second; a
  delay of zero returns the candidate untouched.
- **Verify:** syntax-check through the monitor TU in T4; AC1/AC2 in T5.
- **Deps:** none
- [x] done

### T4 — The monitor applies the rule and fires without data

- **Files:** `core/Ui/UI/AlarmMonitor.h` / `.cpp`
- **Does:** Tracker gains the delay, its state and the last value; `processValue` runs the
  rule after the deadband; a single-shot timer armed for the earliest deadline re-evaluates
  pending trackers. Invariants: evaluation stays at display rate on the GUI thread; a rebuild
  with unchanged bands keeps a delayed tracker's state so it cannot clear and re-raise; a
  link reset starts over; the timer re-reads the tracker list when it fires.
- **Verify:** `code-verify.py --check` and `syntax-check.py` on both files.
- **Deps:** T1, T3
- [x] done

### T5 — Unit tests

- **Files:** `app/tests/tst_alarm_delay.cpp` (new), `app/tests/CMakeLists.txt`,
  `app/tests/tst_property_validators.cpp`
- **Does:** AC1, AC2 over the pure rule; the validator table.
- **Verify:** syntax-check if the compile database knows the file, otherwise stated as
  unverified; the maintainer runs `ctest -R "tst_alarm_delay|tst_property_validators"`.
- **Deps:** T3, T1
- [x] done

### T6 — Integration test

- **Files:** `tests/integration/test_alarm_delay.py` (new)
- **Does:** AC3 to AC6 against a running app.
- **Verify:** `python -m py_compile`; `pytest --collect-only` on the file.
- **Deps:** T4
- [x] done

### T7 — Documentation

- **Files:** `doc/help/Widget-Reference.md`, `Aural-Alerts.md`, `Project-Editor.md`,
  `API-Reference.md`, `doc/claude/architecture/dashboard.md`, `app/rcc/ai/skills/alarms.md`,
  `dashboard_layout.md`
- **Does:** The option beside the deadband; the deadband's "escalation is never delayed"
  statements gain "unless an Alarm Delay is set".
- **Verify:** `python scripts/documentation-verify.py` on the changed pages.
- **Deps:** T4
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
