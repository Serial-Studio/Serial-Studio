---
spec: 0128-restore-trial-wall
title: Restore the Trial Wall
status: done         # closed 2026-12-17, open checks in spec 0136
created: 2026-11-22
author: Alex Spataru
---

# Spec 0128 — Restore the Trial Wall

> **Closed 2026-12-17.** The work is on master, but AC1, AC2, AC3, AC4, AC5, AC6, AC7, AC8 were
> never fully confirmed. They move to the blocking list of
> [spec 0136](../0136-release-4-3-0/spec.md).

> **Step 1 of 2 — what, why, and the design.** Everything above **Design** is readable without
> the codebase: no file paths, no class names, no signal wiring. Gate: do not start
> `/ss-implement` until a human marks this `approved`. It is the only gate.

## Problem / Motivation

Version 4.2.0 (2026-10-16, spec 0092) removed the first-run licensing wall. The official build
now opens straight into a free tier that connects to serial, network and Bluetooth devices with
no time limit; the 14-day Pro trial starts only if the user tries a Pro feature and answers Yes;
the days-remaining dialog, the expired-trial dialog at launch and the toolbar Activate button are
gone. The reasoning was that the wall alienated users at the top of the funnel.

Sales say otherwise. Lemon Squeezy, read on 2026-11-22: one paid order in the 37 days since
4.2.0 shipped (a $19.95 Monthly on 2026-11-10, since cancelled). The 30 days before that had 8
orders and $421 of new-order revenue; the 180 days before the September price change averaged
8.8 orders per 30 days, and the longest gap in 145 earlier gaps was 17.2 days. Renewals kept
processing, so checkout is not broken. Trial starts fell from about 258 a week to about 112.
The maintainer's decision (2026-11-22): the change was wrong, cancel it, and go back to the full
previous behaviour, including the connect lockout for an unlicensed official build.

## Goals

- A new install of the official build meets the trial at first launch again: start the trial,
  activate a license, or quit.
- A machine on trial sees how many days remain when the app opens.
- A machine whose trial ended sees the buy and activate choices at every launch, has an Activate
  button where Connect was, and cannot connect to a device until it has a license.
- Everything a paying or trialling user does is unchanged.

## Non-Goals

- **No change to prices, plans, the 14-day term or the per-version trial reset.**
- **No change to what is Pro and what is free in the GPL source build.** The GPL build keeps
  its feature set and has no licensing flow.
- **No removal of the 4.2 plumbing that users never see**: Pro features still unlock in the
  same session when a trial or license lands, and a refused Pro gesture still explains itself
  through one central prompt.
- **No new analytics or telemetry.**
- **No website edit in this spec.** The site and the new brochure describe the 4.2 behaviour and
  must be corrected when this ships; that is a separate change in the Website repository.

## Requirements

1. **R1 — First-run wall.** On an official build with no license and no registered trial, the
   first thing the user sees is the welcome dialog offering Start Trial, Activate and Upgrade.
   Closing it without choosing quits the application. The main window does not open first.
2. **R2 — Starting the trial from the wall.** Start Trial registers the 14-day trial with the
   server, shows progress while it does, and opens the main window with every Pro feature
   unlocked when it succeeds. A failed registration says so and leaves the dialog up.
3. **R3 — Days remaining at launch.** While a trial is running, each launch shows the
   days-remaining page with the upgrade and activate buttons and a Continue button. A "don't
   remind me" switch silences it until the last day, when it shows regardless.
4. **R4 — Expired wall at launch.** Once the trial has ended and no license is active, every
   launch shows the expired page with Upgrade Now, Activate and Open in Limited Mode.
5. **R5 — Limited mode cannot connect.** Without a license or a running trial, the official
   build refuses to connect to any device on any bus, from the toolbar, a shortcut, the command
   line or the API, and says that a license is needed. Playback of recorded files and the
   Project Editor stay available.
6. **R6 — Activate replaces Connect.** In limited mode the toolbar shows an Activate button in
   place of Connect; it opens the license dialog.
7. **R7 — No false expiry on a new version.** A machine that opens a new version, where the
   server is about to grant a fresh trial, is not shown the expired page first: the launch
   dialog waits for the server's answer before choosing its page.
8. **R8 — Mid-session expiry.** A trial that ends while the app is open tells the user once, in
   a message that offers Upgrade and Activate and does not claim any free feature remains. A
   session that is already connected keeps running; the next connect is refused per R5.
9. **R9 — Licensed and operator machines see nothing.** An activated machine and an operator
   deployment never see the welcome dialog.
10. **R10 — Words match behaviour.** No dialog, console line or manual page says the official
    build has a free tier with no time limit. The manual says: the GPL build you compile is
    free, the official build is a 14-day trial and then needs a license.

## Acceptance Criteria

- [ ] **AC1** (R1, R2) — Fresh profile, official build: the welcome dialog appears before the
      main window; closing it quits; Start Trial opens the main window with a Pro driver
      selectable. Maintainer observation.
- [ ] **AC2** (R3) — With a trial running, relaunch shows "N days remaining"; with the switch
      on and more than one day left, relaunch goes straight to the main window. Maintainer
      observation across two launches.
- [ ] **AC3** (R4, R6) — With an expired trial, two launches in a row both show the expired
      page; Open in Limited Mode shows the main window with Activate where Connect was.
      Maintainer observation.
- [ ] **AC4** (R5) — With no entitlement, a connect on a serial port is refused with the
      license message, and the API connect command returns an error naming the license. A unit
      test on the connect verdict, plus `pytest` against a running unlicensed app.
- [ ] **AC5** (R7) — On a registered machine with an expired stored trial and a reachable
      server that grants a new one, launch shows the days-remaining page and never the expired
      page. Maintainer observation on a version bump; a unit check on the page choice.
- [ ] **AC6** (R8) — Rolling the trial's end date into the past mid-session produces one
      message with Upgrade and Activate, leaves a connected session running, and refuses the
      next connect. Maintainer observation.
- [ ] **AC7** (R9) — An activated machine and a `--runtime` launch reach their window with no
      welcome dialog. CI already runs activated; maintainer observation for the operator launch.
- [ ] **AC8** (R10) — The documentation linter passes and the manual and README no longer promise
      the official build a free tier or an on-demand trial. Linter: passes. One sentence remains,
      in `License-Agreement.md` ("with no license and no time limit"), left for the maintainer
      because it is a legal summary.

## Constraints & Invariants

- **The deciding constraint: this cannot be a mechanical revert.** Five later changes build on
  the code 4.2.0 introduced (the Pro-content connect gate of spec 0094 among them); undoing the
  commit does not compile. The old behaviour is rebuilt on today's code.
- **Trial parity holds.** A running trial is a full Pro license; nothing here gates on
  paid-only state.
- **A paying customer is never locked out.** The lockout keys on the same entitlement fact
  every other gate reads, which is true for an activated license (online, offline, and within
  the 30-day offline grace) and for a running trial.
- **License-gated state is still derived after the licensing block exists** and re-derived on
  activation; the composition-root order is untouched.
- **The GPL build is untouched**: no welcome dialog, no lockout, its own Pro notice stays.
- **Licensing files change in their own commit**, apart from QML, docs and tests.

## Premise Check

- **Question:** two things could kill this. (a) Is the sales stop real and tied to the 4.2.0
  funnel change? (b) Can the old welcome dialog run against today's licensing objects, or does
  restoring it mean rewriting it?
- **Measured:** (a) 1 paid order in 37 days after 4.2.0 against 8 in the 30 days before and a
  17.2-day longest prior gap; renewals unaffected (Lemon Squeezy dashboard, 2026-11-22). The
  September price doubling lowered the rate from 8.8 to 5.8 per 30 days but did not stop it.
  (b) The dialog as it stood before 4.2.0 references 17 distinct application bindings: the
  trial's busy, first-run, days-remaining, enabled and expired properties and its start-trial
  action; the license's activated property and buy action; three window functions; three
  shared widgets; fonts and theme colours. All 17 exist unchanged today except the
  "don't nag" setting and the dialog loader entry, which 4.2.0 deleted and this spec restores.
- **Verdict:** proceed. (a) cannot separate the forced trial from the expired lockout from the
  removed buy prompts, which is why the maintainer chose to restore all three together.

## Design

Read for this section: `app/src/Licensing/TrialGate.{h,cpp}` in full, `Trial.cpp` expiry and
rollover paths, `core/Devices/IO/ConnectionManager/EntitlementGate.cpp` and
`DeviceTableQuery.cpp` connect verdicts, `core/Core/License.h`, `app/qml/main.qml` boot path,
`Toolbar.qml` connect section, the pre-4.2.0 `Welcome.qml`, `main.qml` and
`ConnectionManager::connectDevice` via `git show fc1267fb3^:`, and
`doc/claude/architecture/startup.md` licensing paragraph.

Candidates considered:

- **Mechanical revert** — `git revert fc1267fb3`. Breaks the assumed constraint that master
  builds: about 24 conflicting files, 24 modify/delete conflicts, and spec 0094's connect gate
  loses the seam it calls.
- **Welcome restore** (chosen) — bring back the old dialog and its boot branch on the current
  machinery, and add the lockout as one more connect verdict.
- **Message-box wall** (the small one, about a third) — no QML dialog; three message boxes at
  launch from the trial gate plus the lockout. Drops R3's branded days-remaining page with its
  upsell bullets and the "don't remind me" switch, and needs new strings in 21 languages where
  the restored dialog reuses strings that were already translated.

### Approach

Restore `Welcome.qml` from the commit before 4.2.0, almost verbatim, and restore the boot branch
that shows it instead of the main window whenever the build is commercial, not in runtime mode
and not activated. One addition to the boot branch covers R7: when the trial object is busy
(the silent per-version fetch that runs at start on a registered machine), the dialog opens on
its busy state and picks its page when the fetch settles. The connect lockout becomes a fourth
connect verdict, `NoLicense`, returned first by the entitlement gate in a commercial build when
no entitlement is active; it reuses the refusal path spec 0094 built, so the toolbar, the API,
the CLI and reconnects all get it from one place. The toolbar's Connect binding and Activate
button return as they were. `TrialGate` stays: it still answers refused Pro gestures and the
mid-session expiry notice, with its launch-time pass removed (the welcome dialog owns launch)
and its "free features remain" wording corrected.

### Affected files

| File | Change | ± lines |
|------|--------|---------|
| `app/qml/Dialogs/Welcome.qml` | Restored from `fc1267fb3^`; page choice waits on `Trial.busy`; current icon and dialog idioms | +505 |
| `app/CMakeLists.txt` | Add `Welcome.qml` to the commercial QML list (keeps it out of the GPL selftest) | +1 |
| `app/qml/main.qml` | `dontNag` + its `Settings` alias, `welcomeDialog` loader, `showWelcomeDialog()`, the `continueBoot()` branch | +45 |
| `app/qml/Commands/AppCommandBindings.qml` | `io.toggleConnection` hidden when unlicensed in a commercial build | +3 |
| `app/qml/MainWindow/Panes/Toolbar.qml` | Activate button in the right-pinned section, visible when unlicensed | +16 |
| `app/rcc/commands/layouts/main-toolbar.json` | `license.activate` back in `pinnedEnd` | +1 |
| `core/Devices/IO/ConnectionManager/DeviceTableQuery.h` | `ConnectRefusal::NoLicense` | +1 |
| `core/Devices/IO/ConnectionManager/EntitlementGate.cpp` | `pendingRefusal()` returns `NoLicense` first under `BUILD_COMMERCIAL`; `refusalReason()` text; intent id for it | +14 |
| `app/src/Licensing/TrialGate.cpp` | Drop the constructor's launch pass; reword the two "free features remain" strings; `NoLicense` intent maps to the activation choice | +8 / −8 |
| `core/Ui/Console/WelcomeText.cpp` | Unlicensed state reads the trial text again; expired status line reworded | +4 / −8 |
| `app/rcc/messages/unlicensed/Welcome_*.txt` (21) + `app/rcc/rcc.qrc` | Deleted: they describe a free tier that no longer exists | −390 |
| `scripts/code-verify.py` | `Welcome.qml` back in `_TRIAL_PARITY_ALLOWED` | +1 |
| `app/tests/tst_pro_content.cpp` | Verdict case: unlicensed commercial build refuses a free bus with `NoLicense` | +25 |
| `tests/integration/test_licensing_degradation.py` | Inverted: an unlicensed app refuses the free-bus connect and names the license | +20 / −30 |
| `doc/help/*.md` (Pro-vs-Free, Troubleshooting, Toolbar-Reference, Earn-Pro-License, Historian, InfluxDB, Operator-Deployments, Command-Line-Interface, Dataset-Transforms, FAQ, About), `README.md` | Retire the free-tier and lazy-trial statements; describe the wall | +60 / −60 |
| `doc/claude/architecture/startup.md`, `doc/claude/architecture/io.md`, `doc/claude/specs/0042-license-token-hardening/consumers.md` | Boot path and connect verdict as they now are | +20 / −20 |
| **Total** | code +600 / −410 (505 of the additions are the restored dialog), tests +45 / −30, docs +80 / −80 | |

Translations: every restored string keeps its pre-4.2.0 source text so its 21 translations can
be recovered from `fc1267fb3^`; the three reworded strings need new translations. The `.ts`
and `.qm` files are the maintainer's step and are not in this lane.

### Hotpath & threading impact

- **Touches the hotpath?** No. `EntitlementGate::pendingRefusal()` runs once per connect
  request, on the GUI thread, before any session exists.
- **New cross-thread signal/slot?** No. The welcome dialog binds to GUI-thread properties.
- **New input to a cached hotpath flag?** No.
- **Timestamp ownership** — unchanged.

### Data model, API and UI

- One restored setting: `App/hideWelcomeDialog` (the "don't remind me" switch).
- `io.connect` and every other API connect path return the existing refusal error with a new
  reason text when unlicensed; no new command, no schema change.
- The `trial/notified-<version>` latch stays and now only limits the mid-session notice.

### Tradeoffs

| Decision | Options | Chosen + why |
|----------|---------|--------------|
| How far back | Full old behaviour / old dialogs with a free tier / a launch nudge only | Full old behaviour. Maintainer's pick on 2026-11-22: it is the funnel that sold. |
| Where the lockout lives | A guard at the top of `connectDevice()` as before / a verdict in the entitlement gate | The gate. One place already decides every connect, recovery and API refusal; a second guard would be bypassed by the reconnect path spec 0094 added. |
| Lockout condition | `trialExpired && !activated` (old) / `!activated` | `!activated`. With the wall back, "never started a trial" cannot reach the main window except by Activate, so the simpler rule has the same reach and no gap. |
| Launch dialog vs expiry notice | Both at launch / dialog at launch, notice mid-session only | Dialog at launch only. Two boxes saying the same thing at start is the double prompt 4710d0c75 avoided. |
| False "expired" on a new version | Accept as before 4.2 / wait for the server reply | Wait. The old dialog chose its page from stored dates and could show "expired" seconds before the per-version renewal. |
| Unlicensed console text | Rewrite 21 files / delete and reuse the trial text | Delete. Fewer files, and the trial text was what every non-paid state read before 4.2. |
| Offline first run | Add a "continue without a trial" exit / keep quit-or-activate | Keep. It is the old behaviour; an exit that leads to an app that cannot connect helps nobody. |

### Risks

- **Retracts a public promise.** Since 2026-10-16 the manual, README and website have said the
  official build's free features have no time limit. Users who updated into that free tier get
  the wall on the next update: 14 days of trial (they have not used theirs), then no device
  connections without a license or a GPL build. Expect complaints; the release note should say
  it plainly.
- **Locking out a paying customer.** The lockout reads `Core::License::activated()`. If a valid
  license ever reads false at boot (a token that arrives late), that customer sees the welcome
  dialog and cannot connect until it lands. The boot branch already waits for the licensing
  block; the dialog closes itself on `activatedChanged` as it did before.
- **Unlicensed automation.** `--headless` and API-driven runs on a machine with no license stop
  connecting. CI activates a license first; any other unlicensed test machine gets a launch
  modal in GUI mode, as it did before 4.2.
- **Offline first run** can only activate or quit, as before 4.2.
- **`common-mistakes.md` exposure:** license-gated state baked at load time (the dialog must
  react to late activation), a blocking box under a reply handler (the mid-session notice stays
  queued), and the GPL QML selftest instantiating a commercial-only dialog (hence the
  commercial QML list).
- **Brochure and site copy** written today say the free features keep working after the trial;
  they become false when this ships.

### Tests

- AC1, AC2, AC3, AC6, AC7 operator half: maintainer observation in a built app.
- AC4: new verdict case in `app/tests/tst_pro_content.cpp` (ctest, existing build dir after the
  maintainer rebuilds); `tests/integration/test_licensing_degradation.py` against a running
  unlicensed app.
- AC5: the page choice is a QML binding; maintainer observation on the version bump.
- AC7 activated half: the existing CI suite, which runs activated and must see no dialog.
- AC8: `scripts/documentation-verify.py` and the `trial-parity` rule in `scripts/code-verify.py`.

## Open Questions

Resolved by the maintainer on 2026-11-23:

- **Version:** ships in 4.2.3.
- **Existing free-tier users:** no answer given, so the design's default stands: a machine that
  never started a trial gets the standard 14 days at the wall.
