---
spec: 0136-release-4-3-0
title: The 4.3.0 release
status: draft        # draft -> approved -> in-progress -> done | shelved
created: 2026-12-17
author: Alex Spataru
supersedes: 0104     # the consolidation quarter; what it still owed is in "Carried from spec 0104"
---

# Spec 0136 — The 4.3.0 release

> **Step 1 of 2 — what, why, and the design.** Everything above **Design** is readable without
> the codebase: no file paths, no class names, no signal wiring. Gate: do not start
> `/ss-implement` until a human marks this `approved`. It is the only gate.

## Problem / Motivation

Four fixes landed on master after 4.2.4 was published, and one of them stops the autosave from
overwriting an edit another program made to the project file. They need a release. The maintainer
decided on 2026-12-17 that it is 4.3.0 and that there is no 4.2.5.

Until now 4.3.0 belonged to spec 0104, which tied it to fifteen targets and a review at the end of
January. Two of those targets cannot be met on the evidence: files over the size limit hold 2,554
excess lines against a target of zero, and the first-party code grew 11% since October against a
target of 5%. Meanwhile 35 specs were open. Nearly all of their code is written and most of it has
shipped. What is missing is a person confirming it in the running app, on a board or on a second
machine, and no single list said which of those checks matter for a release.

This spec replaces both. It names what 4.3.0 contains, which checks block it, and nothing else.

## Goals

- Users get the four fixes already on master, plus the defects below that are known and unfixed.
- Three requests from users ship: a filter's effect is visible before it is applied, text data has
  a ready-made panel, and curves of very different sizes can share one plot.
- Every check that blocks the release is in one list, grouped so that one sitting with one piece of
  equipment covers several specs.
- The code base is no harder to maintain than it was on 2026-12-17.

## Non-Goals

- A date. 4.3.0 ships when its blocking list is done; the scope is fixed.
- New data sources or protocols, including I2C (#382) and Protobuf (#371).
- Zero files over the size limit, and the 5% cap on code growth. Both are dropped, not deferred.
- File-transfer pacing for slow links (spec 0099 T15). It needs a way to ask a driver how much is
  still unsent, across every driver, and goes to the TODO list.
- Turning the Windows installer proof back on, or shortening the macOS one (spec 0107). Both stay
  as they are.
- The rest of the standards audit, which keeps its own list. R12 to R14 are the items that reach a
  user. Real coil writes over Modbus are a feature, and go to the TODO list.
- Replaying oversized recordings. 4.3.0 refuses them with a message instead of crashing.

## Requirements

**Fixes**

1. **R1** — After a dashboard refresh that no new frame caused, every dataset shows the value from
   the last received frame, or its transform of that value. This holds for the built-in parsers as
   it already does for script parsers.
2. **R2** — When a burst of CAN frames is decoded and one frame yields several rows, each row's
   time is later than the row before it, in the dashboard and in every recording.
3. **R3** — Opening a recording that needs more memory than the player allows shows an error that
   names the recording's size and the limit. The application keeps running, and whatever was open
   before stays usable.
4. **R4** — A multi-selection in the Project Editor shows the icon of what is selected.

**Features**

5. **R5** — The filter dialog draws how strongly the filter passes each frequency, and redraws as
   a parameter changes. The user can set the sample rate the drawing assumes. A filter whose effect
   depends on the signal or on time says so instead of drawing a curve. (#365)
6. **R6** — The Canvas widget offers a **Text panel** template: one card per dataset with its title
   and its latest text, wrapped inside the card, readable in light and dark themes. (#380)
7. **R7** — A Multi-Plot can draw its curves over each other with every curve on its own Y scale,
   and shows each scale in the curve's colour. The choice is saved with the widget. The shared axis
   and Lanes work as before. (#347)

**Maintainability**

8. **R8** — Duplicated code windows are at most 865 (894 today) and singleton reaches at most 756
   (802 today).
9. **R9** — No other maintenance figure is worse at the release than on 2026-12-17: the excess in
   files over the size limit, the largest file, calls across library boundaries, open rows in the
   mistakes ledger, and the length of the AI-facing documents.

**Checks and release**

10. **R10** — Every check in the blocking list below has a recorded result. A failed check is fixed
    and repeated, or the maintainer records why the release goes ahead without it.
11. **R11** — The release is published only from a commit whose complete automated run, tests
    included, is green. 4.2.4 was published while one Linux test had failed, because publishing
    does not wait for the tests.

**Fixes found in the standards audit**

12. **R12** — Importing a Modbus register map creates no control for a coil or a read-only input.
    Today a writable coil row gets a switch that writes a holding register at the same address, so
    it changes the wrong thing on the device. The import summary says how many rows were left out.
13. **R13** — MQTT security choices keep their meaning when the application's language changes. Today
    the TLS version and the certificate check are stored as positions in an alphabetical list of
    translated names: position 0 checks the certificate in English and does not in German. Projects
    and settings saved by 4.2.4 open with the choice that machine shows today.
14. **R14** — The bundled libraries with published security fixes are updated: libplctag
    (CVE-2025-1399 and CVE-2025-1400), Mbed TLS and Expat.

## Acceptance Criteria

- [ ] **AC1** (R1) — Integration test: with a built-in parser and a transform, send one frame, ask
      for a dashboard refresh, and read the dataset back. It holds the frame's value. The test is
      shown to fail on `5db1fe938` first.
- [ ] **AC2** (R1) — `--benchmark-hotpath --min-fps 256000` passes in CI, and the native tiers on
      the maintainer's build stay within run-to-run noise of a run from before the change.
- [ ] **AC3** (R2) — Unit test: a burst of eight CAN frames that arrived in the same instant, each
      yielding three rows, gives 24 strictly increasing times, and so do two such bursts in a row.
- [ ] **AC4** (R3) — Unit test on the size rule at, below and above the limit, plus a maintainer
      check with a recording over the limit: the message appears and the application stays up.
- [ ] **AC5** (R4) — Maintainer observation: select two output controls, then two groups, then two
      datasets; the icon follows.
- [ ] **AC6** (R5) — Unit test: for every filter that draws a curve, the drawn gain matches the gain
      measured by running sine waves through the filter, within 0.1 dB where the gain is above
      -60 dB. Every other filter reports that it has no curve.
- [ ] **AC7** (R5) — Maintainer observation in a light and a dark theme: the curve follows the
      cutoff while it is dragged, changing the assumed rate moves it, and the rate is not written to
      the project.
- [ ] **AC8** (R6) — JavaScript test: the template draws without an error for zero, one and nine
      datasets, an empty text and a 500-character text. Maintainer observation of the look.
- [ ] **AC9** (R7) — Unit test: the per-curve ranges follow each curve in the new mode. Maintainer
      observation: an accelerometer at ±40 and a gyroscope at ±150 both fill the plot, each scale
      shows in its curve's colour, and the mode returns after reopening the project.
- [ ] **AC10** (R8) — The duplicate and singleton gates pass with baselines of at most 865 and 756.
- [ ] **AC11** (R9) — Read at the release commit: size excess at most 2,554 lines, largest file at
      most 2,946 lines, cross-library reaches 0, open ledger rows at most 44, always-loaded
      instructions at most 2,985 words, documents one link away at most 65,455 words.
- [ ] **AC12** (R10) — Every line of the blocking list is ticked or carries a dated reason.
- [ ] **AC13** (R11) — The 4.3.0 tag points at a commit whose CI run finished with every test job
      green before the release was published.
- [ ] **AC14** (R12) — Unit test: a register map with one writable coil and one writable holding
      register yields one control, for the holding register, and reports one row left out.
- [ ] **AC15** (R13) — Unit test: with a German translation installed, every certificate check and
      TLS version survives saving and loading, and a value saved in English loads unchanged.
- [ ] **AC16** (R14) — The vendored-library check reports the new versions with no new finding, and
      the OPC UA, EtherNet/IP and MDF4 tests pass in CI.

## Verification checklist

Criteria moved here when their specs closed on 2026-12-17. The wording lives in each spec; this
list says what to have on the desk. Tick a line when every criterion on it is confirmed, and tick
the criterion in its own spec at the same time.

Where a criterion names a test that does not exist yet, the test is written as part of this spec.

### Blocking

**Licence bench** — a clean user profile or virtual machine and a commercial build, taken from
never-tried, to trial, to expired, to activated; a GPL build for two of them.

- [ ] 0128 AC1, AC2, AC3, AC4, AC5, AC6, AC7, AC8 — welcome dialog, trial and expiry
- [ ] 0094 AC2, AC3, AC4, AC5, AC6, AC7, AC8, AC9, AC10, AC11, AC12, AC15, AC16 — Pro content at
  connect
- [ ] 0129 AC1, AC2, AC3, AC5, AC6 — Polar keys, old Lemon Squeezy keys, seats
- [ ] The C++ review of 0128 and 0129, which shipped in 4.2.3 without one (read-only, no equipment)
- [ ] 0096 AC9; 0133 AC9 — a package and a filter without a licence

**Editor desk** — the running app and the example projects, no hardware.

- [ ] 0134 AC1, AC2, AC6, AC9, AC10, AC11, AC12 — building a project from the overview (AC6 and
  AC12 lack a test for a locked and for a sealed project)
- [ ] 0135 AC1, AC2, AC4, AC6, AC7, AC8, AC9 — dockable panes
- [ ] 0133 AC2, AC5, AC8, AC11 — filters (AC2 compares the two processing paths for the low-pass
  only, and needs all seventeen filters)

**CAN bench** — one real adapter; Windows and macOS builds; the OPC UA test server.

- [ ] 0132 AC6, AC7 — bursts at the real rate, and a recording that verifies
- [ ] 0130 AC1, AC2, AC3, AC4, AC9 — the bundled CANsub plugin (AC9 already passes on every CI
  platform; the maintainer's own build remains)

**Package bench** — Windows, macOS and Linux, a second machine, and the helper package exported
from the test fixture.

- [ ] 0096 AC1, AC2, AC5, AC7, AC8, AC10, AC11, AC13 — sealed packages
- [ ] 0123 AC3, AC5, AC6, AC9, AC10 — packages that carry files
- [ ] 0126 AC2, AC3, AC5, AC6, AC7, AC8 — values given at launch. Also on Windows: a
  malformed value prints its error where a launcher can read it

**Kiosk bench** — two screens and the launcher.

- [ ] 0125 AC1, AC2, AC3, AC4, AC5, AC6, AC7, AC8, AC9, AC10, AC11, AC12, AC13, AC14, AC15, AC16,
  AC17 — placement, control channel and external dashboards. The spec's design changes
  of 2026-11-18 and 2026-11-19 still need the maintainer's confirmation

**Board bench** — an Arduino Uno with an MPU6050, and any board for the acknowledged-command sketch.

- [ ] 0110 AC1, AC3, AC5, AC7 — acknowledged commands
- [ ] 0111 AC4, AC5, AC6, AC8 — dashboards a device declares

**Serial bench** — a USB-RS485 adapter on a live Modbus master and slave, and a loopback plug.

- [ ] 0127 AC4, AC9, AC13, AC14, AC15 — bus monitor, line indicators, lanes

**Audio bench** — an audio loopback, a USB output device, HDR on and off.

- [ ] 0087 AC1, AC2, AC5, AC6, AC7, AC8, AC11, AC12 — alarm sounds
- [ ] 0097 AC5, AC6, AC7, AC9, AC10, AC11, AC12 — plot memory and cost

### Not blocking

Done when there is time. An unticked line here never holds the release.

- [ ] 0130 AC8 — CSS Electronics confirms on its hardware; the spec already says it gates nothing
- [ ] 0131 AC2, AC3, AC4, AC5, AC6, AC7 — the weekly fuzzing run. It has never run a target: its
  first attempt (2026-12-14) failed to configure. `2056ff0d8` fixed the cause later that day and
  the next run is due 2026-12-21
- [ ] 0098 AC1, AC2, AC3, AC4, AC5, AC6, AC8 — script trust, including two instances where one
  publishes a hostile Canvas
- [ ] 0099 AC1, AC2, AC3, AC4, AC5, AC6, AC7, AC8, AC9 — tests for the October review's fixes
- [ ] 0095 AC1, AC2, AC3, AC5, AC6, AC8 — invariant checks proven to fail when they should
- [ ] 0119 AC4, AC5 — each resync decision reverted once to see its test fail
- [ ] 0100 AC1, AC2, AC3, AC4, AC5, AC7, AC10, AC12, AC13, AC14, AC15 — first-run guidance
- [ ] 0101 AC1, AC2, AC3, AC4, AC5, AC7, AC8, AC9, AC10, AC11, AC12, AC13, AC14, AC15 — driving
  the app by script
- [ ] 0109 AC1, AC4; 0120 AC1, AC5, AC6, AC9, AC10 — `pytest tests/ -m gui` with the app
  on a desk, and message boxes (including a long text that must not push the provenance line off
  screen). AC5 of this spec replaces 0120 AC10, whose own steps never reach that view
- [ ] 0108 AC4, AC5, AC6, AC7; 0118 AC5, AC7 — dataset formats and text fields
- [ ] 0117 AC2, AC3, AC4, AC5, AC6; 0114 AC1, AC2, AC4, AC5, AC6 — dataset dialogs and the LED panel
- [ ] 0115 AC3, AC4, AC5, AC6, AC10, AC12; 0116 AC2, AC6, AC7, AC8, AC9, AC10, AC11, AC12, AC13,
  AC15; 0124 AC2, AC3 — icons and instrument looks
- [ ] 0122 AC1, AC2, AC3, AC4, AC5, AC6 — files attached to an assistant chat

## Carried from spec 0104

| Item in 0104 | Read on 2026-12-17 | What happens |
|---|---|---|
| Duplicated windows ≤ 865 | 894 | R8, blocks the release |
| Singleton reaches ≤ 756 | 802 | R8, blocks the release |
| Open ledger rows ≤ 44 | 44 | Met; held by R9 |
| Every package proven by its own self-test | 3 of 4, Windows installer off | Left as is, maintainer decision |
| 4.2.1 checked by hand on an Intel Mac | never run | Dropped: CI has run the self-test on both halves of every macOS installer since November |
| Files over 1,500 lines to zero | 2,554 lines over | Dropped as a target; R9 keeps it from growing |
| Code growth ≤ 5% | 11% (518,421 to 576,686 lines, counted the same way at both commits) | Dropped |
| Two thirds, then half, of commits on consolidation | not met | Dropped with the quarter |
| AI-facing documents shorter | 65,455 words | R9 keeps them from growing |
| Architecture overview of ≤ 3,000 words | not written | TODO list |
| Lint suppressions ≤ 86, each with a reason | 231 markers | TODO list |
| Skipped tests ≤ 10 | not re-counted | TODO list |
| Dead-code candidates resolved | not re-counted | TODO list |
| Every open issue answered | 21 open, 11 with no maintainer reply | TODO list |
| A single quality score | not written | Dropped: each gate already reports its own figure |

## Constraints & Invariants

- The 256 kHz gate and its tiers are not lowered, and the built-in parser lane still allocates
  nothing per frame. R1 may not add work per frame.
- The four existing fixes ship as they are.
- Nothing here changes licensing, machine identity or API authorization. If a licence check fails,
  its fix is named in chat with its failure modes before it lands.
- Project files written by 4.2.4 load unchanged. A project that uses none of the new options saves
  the same bytes, except that an MQTT publisher block gains its security choices by name.
- The filter preview is Pro, like the filters. The text panel follows the Canvas widget's tier and
  own scales follows Lanes'.
- Each numbered item lands as its own commit. The duplicate and singleton work never shares a commit
  with a fix or a feature.

## Premise Check

- **Question:** Is this small enough to be a release, and are the two unproven defects real?
- **Measured:** CI run 49861747619 on `5db1fe938` is green on every job, so the release starts from
  a working tree. The ordinary work is about 1,750 lines. These findings changed the plan:
  - *R1.* Read in the code, not yet reproduced in the app: the built-in lane writes values only
    into its pooled frame, and the refresh reads the template, which that lane never updates. A fix that
    costs nothing per frame exists (Design), so the October note "no option off the hotpath" is
    wrong.
  - *R2.* Computed: with frames 1 ns apart, two rows per frame gives equal times and three rows
    gives times that go backwards. Values and their order survive, and the CSV and MDF4 writers
    already push equal times forward. The Historian stores them raw and replays sorted by time, so
    it is the one recording that can swap rows.
  - *R7.* Most of this request shipped in 4.2.3 as Lanes, which already computes a range per curve.
    Only the overlaid drawing and its scales are missing, so it does not need its own spec.
  - *R12, R13.* Confirmed in the code, not run: every Modbus write targets holding registers, and
    the German, French and Chinese lists put "None" first where English puts "Auto Verify Peer".
  - *R14.* Both libplctag advisories are in the public OSV database. The Mbed TLS and Expat versions
    to move to come from the audit and are checked when each update is made.
- **Verdict:** Proceed. The code is the small part; the eight benches decide when it ships. If AC1's
  test does not fail on `5db1fe938`, R1 is dropped rather than fixed.

## Design

### Approach

Each item is a local change with its own commit, in this order: fixes, features, reductions,
checks, release.

**R1, stale values.** The frame pool already remembers the last slot each source used, and the slot
keeps that source's values after they are copied into the outgoing block. The refresh will use that
slot's frame for a source whose last frame took the built-in lane, and the template otherwise. The
slot counts only if it belongs to that source and to the current structure generation. The lookup
runs once per source per refresh.

**R2, CAN row times.** Frames with the same arrival time are spaced 1 ns apart, and so are the rows
of one frame. Raising the spacing between frames to 1 µs leaves room for 1,000 rows. The same
constant replaces the 1 ns gap between consecutive bursts. A burst of 64 frames then ends 64 µs
after its arrival, far below the plot's resolution.

**R3, MDF4 size.** Count the merged rows first with the existing merge walk, writing nothing, then
compute the bytes the columns need. Above 4 GiB the loader returns its normal error. A failed
allocation below the limit is caught and reported the same way.

**R5, filter response.** The filter interface gains one query: the gain at a frequency for a sample
rate, or "none". The ten linear filters answer from their coefficients. The dialog's model samples
it at 128 log-spaced points from 1/1000 of the rate up to half of it.

**R6, text panel.** A nineteenth Canvas template, laid out like the status grid, reading the text
form of each dataset.

**R7, own scales.** A second toolbar button next to Lanes, exclusive with it. Each curve is drawn at
full height with the range Lanes already computes. Up to four coloured scales stand at the left;
beyond four, the rest show as the label chips Lanes uses. Log Y, trigger editing and Y cursors are
unavailable, as in Lanes.

**R12, coil rows.** The importer skips coil and discrete-input rows when it builds the controls. The
script helper that writes a coil as a register is documented as an alias and stays.

**R13, MQTT choices.** Both option tables become fixed lists, and the saved value becomes a stable
name under a new key. An old position is read once in the current language's order, which is what
4.2.4 does, so no one's choice changes. The old key is still written, for 4.2.4.

**R14, libraries.** One commit per library, the version pinned by commit hash where it is fetched.

**R8.** One shared table dialog for the Modbus, S7 and EtherNet/IP editors, which share 143 windows
between them, is enough for the duplicate target. The singletons are the 45 handler sites spec 0124
confirmed, plus at least one more.

**Release.** Push the version bump, wait for its CI run to finish green, and only then push the tag.
A tag publishes without waiting for the tests, so the order is the safeguard (R11).

### Affected files

| File | Change | ± lines |
|------|--------|---------|
| `core/Pipeline/DataModel/FramePoolPolicy.{h,cpp}` | R1: last slot of a source | +25 |
| `core/Pipeline/DataModel/FrameBuilder.{h,cpp}` | R1: refresh reads the live frame; `.cpp` must not grow | ±30 |
| `core/Devices/IO/Drivers/CANBus.cpp`, `core/Pipeline/IO/FrameReader.cpp` | R2: shared minimum spacing | +10 |
| `core/Storage/MDF4/PlayerLoaderWorker.cpp`, new size-rule header beside it | R3 | +80 |
| `app/qml/ProjectEditor/Views/MultiSelectionView.qml` | R4: icon follows the selected kind | +10 |
| `core/Pipeline/DataModel/Filters/*.{h,cpp}` | R5: gain query | +190 |
| `core/Ui/ProjectEditor/Editors/DatasetFilterModel.{h,cpp}` | R5: curve and assumed rate | +70 |
| `app/qml/ProjectEditor/Dialogs/DatasetFilterEditor.qml`, new preview component | R5 | +180 |
| `app/rcc/scripts/painter/text_panel.js`, `templates.json`, `app/rcc/rcc.qrc` | R6 | +130 |
| `app/qml/Widgets/Dashboard/MultiPlot.qml`, new scale component in `PlotWidget/` | R7 | +190 |
| `core/Ui/UI/Widgets/MultiPlot.{h,cpp}` | R7: ranges also kept for the new mode | +10 |
| `app/qml/MainWindow/Panes/SetupPanes/Drivers/{ModbusGroups,S7Variables,EipTags}Dialog.qml`, new shared component | R8 | −150 |
| 46 API handler call sites, listed in `tasks.md` | R8 | ±100 |
| `app/tests/`, `tests/integration/`, `tests/scripts/` | AC1, AC3, AC4, AC6, AC8, AC9 and the missing tests named in the checklist | +650 |
| `doc/help/{Dataset-Filters,Canvas-Widget,Plots,MDF4}.md`, search index, version files | docs and version bump | +90 |
| `core/Pipeline/DataModel/Importers/ModbusMapImporter.cpp` | R12 | +15 |
| `core/Devices/IO/Drivers/MQTT.{h,cpp}`, `core/Storage/MQTT/{BrokerOptions,Publisher}.{h,cpp}` | R13 | +140 |
| `app/tests/` | AC14, AC15 | +120 |
| `lib/mbedtls/`, `lib/CMakeLists.txt`, `lib/libplctag/CMakeLists.txt`, `lib/VERSIONS.json` | R14: third-party, not counted | — |
| **Total** | code about 900 / tests about 770 / docs about 90 | **≈ +1,750** |

### Hotpath & threading impact

- **Touches the hotpath?** Yes, two files. R1 changes only the refresh path, which runs at tick rate
  on the pipeline thread; the per-frame lane is not edited. It takes no lock, makes no copy and
  allocates nothing. R2 changes a constant in the CAN record walk. Plan: CI's benchmark, plus the
  maintainer's run before and after R1 (AC2).
- **New cross-thread signal/slot?** No.
- **New input to a cached hotpath flag?** No. The two refresh lanes keep separate marks.
- **Timestamp ownership** — unchanged. The CAN driver stamps the burst; only its minimum spacing
  grows. No recorder re-stamps.

### Data model, API and UI

- One new per-widget setting, `ownScales`, stored like `lanes` and absent unless switched on. No
  schema change and no migration.
- No new API commands.
- One new toolbar icon. It borrows an existing glyph until drawn, like the Lanes icon.

### Tradeoffs

| Decision | Options | Chosen + why |
|----------|---------|--------------|
| Shape of this spec | One spec; an umbrella with a child spec per feature; fixes and blocking checks only | One spec. The features turned out small, and 0104 showed what an umbrella costs. The smallest version is about a third of the code and drops R5, R6 and R7 |
| R1 | Read the pooled slot at refresh; write values into the template per frame; keep a last-values buffer per source | The slot. The other two add work to the gated lane for every frame |
| R2 | Wider spacing at the driver; make the Historian re-stamp | The driver. Recorders must not re-stamp |
| R3 limit | Fixed 4 GiB; a share of physical memory | Fixed. The same file then behaves the same on every machine |
| R5 rate | An editable assumed rate; the rate measured on the live link | Assumed, 1 kHz by default. The dialog is mostly used with nothing connected |
| R7 control | A second button; turning Lanes into a three-way choice | A second button. Saved projects and the documented Lanes button stay as they are |
| R12 | Create no control; add real coil writes | No control. Coil writes are a feature and need a device to prove |
| Windows installer proof | Re-enable; leave off | Left off (maintainer, 2026-12-17) |

### Risks

- **R1 can trade one stale source for another.** A source whose frames alternate between the two
  lanes (a frame with more than 128 fields leaves the built-in lane) could read an older slot. The
  refresh has to know which lane wrote last, and a test covers the alternation.
- **R1 with several sources.** A slot taken over by another source must be rejected by the owner
  check, or one device's values appear under another.
- **R7 can mislead.** Curves on different scales look comparable and are not. The coloured scales
  are always visible in this mode.
- **R8 touches three working driver dialogs.** No test names any of them; the maintainer
  opens each once.
- **R13 touches how connections are secured.** If an old value is misread, a broker's certificate
  goes unchecked or a working connection is refused. AC15 covers both directions.
- **R14 can break a connection type CI does not reach.** EtherNet/IP has no real device in CI.
- **The blocking list is long.** Some checks will fail, and each failure adds work not counted here.

### Tests

- AC1: a new integration test in `tests/integration/`, run by CI.
- AC2, AC13: CI. The maintainer runs the before-and-after benchmark.
- AC3: `app/tests/tst_frame_reader_modes.cpp`.
- AC4: a new unit test on the size rule.
- AC6: `app/tests/tst_dataset_filters.cpp`.
- AC8: a new test in `tests/scripts/`, with no app needed.
- AC9: `app/tests/tst_multiplot_lanes.cpp`.
- AC10, AC11: the census gates in `scripts/code-verify.py` and `scripts/ledger-verify.py`.
- AC5, AC7, AC12: the maintainer.

## Open Questions

None. The audit's other high-rated items (checksums for a CI download, thread-sanitizer
suppressions) do not reach a user and stay on its list. So does open62541: the function its advisory
names is not called by this application.
