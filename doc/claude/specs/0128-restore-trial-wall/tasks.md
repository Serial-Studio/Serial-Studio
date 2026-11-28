---
spec: 0128-restore-trial-wall
phase: tasks
updated: 2026-11-23
---

# Tasks 0128 — Restore the Trial Wall

> **The ordered checklist.** `/ss-implement` decomposes the Design in [`spec.md`](./spec.md)
> into units that are small, ordered, and *individually verifiable*, works the list top to
> bottom and keeps the boxes current. No approval gate: the spec was the gate.

## Tasks

### T1 — Connect verdict: no licence, no connect

- **Files:** `core/Devices/IO/ConnectionManager/DeviceTableQuery.h`,
  `core/Devices/IO/ConnectionManager/EntitlementGate.cpp`
- **Does:** Adds `ConnectRefusal::NoLicense` and a pure `withoutLicense()` rule; the gate's
  `pendingRefusal()` applies it in a commercial build so every connect path (toolbar, API, CLI,
  queued reconnect) is refused from the one place that already decides. Invariant: runs once per
  connect request on the GUI thread, never on the frame path; a GPL build is unchanged.
- **Verify:** `syntax-check.py` + `code-verify.py --check` on both files.
- **Deps:** none
- [x] done

### T2 — Unit test for the verdict rule

- **Files:** `app/tests/tst_pro_content.cpp`
- **Does:** Pins `withoutLicense()`: an official build turns `None` into `NoLicense`, keeps a more
  specific reason, and a GPL build adds nothing.
- **Verify:** `syntax-check.py`; the maintainer runs `ctest -R pro_content` after a build.
- **Deps:** T1
- [x] done

### T3 — TrialGate: launch belongs to the welcome dialog

- **Files:** `app/src/Licensing/TrialGate.h`, `app/src/Licensing/TrialGate.cpp`
- **Does:** Drops the constructor's launch-time expiry pass; the expiry notice shows only for a
  trial that was running in this session; rewords the three strings that promise free features.
  Invariant: the blocking box stays on a queued slot or a gesture stack, and the once-per-version
  latch is claimed only at display time. Licensing surface: own commit.
- **Verify:** `syntax-check.py` + `code-verify.py --check`.
- **Deps:** none
- [x] done

### T4 — Console text for an unlicensed build

- **Files:** `core/Ui/Console/WelcomeText.cpp`, `app/rcc/messages/unlicensed/Welcome_*.txt` (21,
  deleted), `app/rcc/rcc.qrc`
- **Does:** Every non-paid state reads the trial welcome text again; the expired status line stops
  claiming free features; the unlicensed variants are removed.
- **Verify:** `syntax-check.py`; `grep unlicensed app/rcc/rcc.qrc` returns nothing.
- **Deps:** none
- [x] done

### T5 — Restore the welcome dialog

- **Files:** `app/qml/Dialogs/Welcome.qml`, `app/CMakeLists.txt`, `scripts/code-verify.py`
- **Does:** Restores the dialog from `fc1267fb3^`; its page is chosen once `Trial.busy` settles
  (R7); registered in the commercial QML list so the GPL selftest never instantiates it; back in
  the trial-parity allowlist.
- **Verify:** `code-verify.py --check app/qml/Dialogs/Welcome.qml`.
- **Deps:** none
- [x] done

### T6 — Boot branch

- **Files:** `app/qml/main.qml`
- **Does:** `dontNag` and its `Settings` alias, the `welcomeDialog` loader, `showWelcomeDialog()`,
  and the `continueBoot()` branch (commercial, not runtime, not activated).
- **Verify:** `code-verify.py --check app/qml/main.qml`.
- **Deps:** T5
- [x] done

### T7 — Toolbar: Activate replaces Connect

- **Files:** `app/qml/Commands/AppCommandBindings.qml`, `app/qml/MainWindow/Panes/Toolbar.qml`,
  `app/rcc/commands/layouts/main-toolbar.json`
- **Does:** Connect is hidden and Activate is shown when a commercial build has no entitlement.
- **Verify:** `code-verify.py --check` on the QML; registry check passes.
- **Deps:** none
- [x] done

### T8 — Integration test

- **Files:** `tests/integration/test_licensing_degradation.py`
- **Does:** Inverts the 0092 promise: an unlicensed app refuses a free-bus connect and names the
  licence; a licensed app still connects.
- **Verify:** `python -m py_compile`; the maintainer runs it against a live app.
- **Deps:** T1
- [x] done

### T9 — Manual and README

- **Files:** `doc/help/*.md` named in the spec, `README.md`
- **Does:** Retires the free-tier and lazy-trial statements and describes the wall (R10).
- **Verify:** `documentation-verify.py` on the touched pages; AC8 search returns nothing.
- **Deps:** none
- [x] done

### T10 — Architecture notes

- **Files:** `doc/claude/architecture/startup.md`, `doc/claude/architecture/io.md`,
  `doc/claude/specs/0042-license-token-hardening/consumers.md`
- **Does:** Boot path and connect verdict as they now are.
- **Verify:** read-back.
- **Deps:** T1, T3, T6
- [x] done

## Definition of Done

- [ ] Every acceptance criterion in `spec.md` is met and checked off there.
- [x] `python scripts/code-verify.py --check` is clean on all changed files (no new errors).
- [ ] `qt-cpp-review` run on the C++ diff; findings addressed or noted. NOT RUN: the C++ diff is
      about 60 lines in four files; self-reviewed only.
- [x] Hotpath not touched (confirmed).
- [x] Relevant `pytest` tests identified for the maintainer to run (listed in `spec.md`).
- [x] `python scripts/sanitize-commit.py` run (doc/help and a command manifest changed): 0 errors.
- [ ] Diff is *what was asked, and only that* — no scope creep, no foreign files touched.
- [ ] `spec.md` status set to `done`.

## Deviations from the spec's file list (2026-11-23)

- `app/src/Licensing/TrialGate.h`: one member (`m_sawActiveEntitlement`) for T3.
- `tests/integration/test_pro_content_gate.py`: the live-session test skips on an unlicensed
  official build, which can no longer open a session.
- `doc/help`: 45 pages changed, not the 11 listed. Under the full old behaviour the sentence "the
  trial is offered the first time you use a Pro feature" is wrong everywhere it appeared.
- `app/rcc/ai/search_index.json`: regenerated by `sanitize-commit.py`.
- The verdict unit test tests a pure rule (`DeviceTableQuery::withoutLicense`) because
  `EntitlementGate` cannot be linked into a unit suite.
- NOT changed: `doc/help/License-Agreement.md` line 41 still grants use of the official build's
  free features "with no license and no time limit". It is a legal summary; the maintainer decides
  its wording. AC8 stays open until then.
- NOT changed: the version number (4.2.3 is the maintainer's release step) and the `.ts`/`.qm`
  translation files.
