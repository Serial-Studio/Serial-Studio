# TODO

Open work that is known but not done: icons to draw, commands to wire, follow-ups, and the steps
only the maintainer can run. One checkbox per item.

- When you defer something, add it here, and say why if that isn't obvious.
- When you finish something, delete its line in the commit that finishes it, so this file holds
  only open work.

## Icons to draw

Icon ids are `category/name`, drawn once per pack under `app/rcc/iconpacks/<pack>/` (spec 0115):
`fine-line` holds one 48 px vector per id, `basic` its own sizes.

<!-- claim-verify off -->

- [ ] House art in the private `Icons` repository for `editor/add-profile` (24 px; `id-card`
  plus the add badge) and `editor/frequency-markers` (24 px; an Icons8 pick). Until then the
  Office set falls back to Basic's drawings for these two.

- [ ] Spec 0127 placeholder: `commands/lanes` (the Multi-Plot toolbar) borrows
  `commands/poliline` in `MultiPlot.qml` and in the `Plots.md` toolbar table until it has its
  own glyph.

<!-- claim-verify on -->

## Code follow-ups

- [ ] Standards audit of 2026-12-01: 68 open items, by severity, each with a ready prompt, in
  [TODO-standards-audit.md](TODO-standards-audit.md). Its first section verifies the audit's
  uncommitted edits (seven C++ files never compiled) before anything else lands.
- [ ] Spec 0135 (dockable panes), maintainer-only: nothing in it has been seen in the running
  app. Walk AC1, AC2, AC4, AC6, AC7 and AC8 in its `spec.md` on the Project Overview, and run
  `pytest tests/integration/test_ui_automation.py -k overview` with the editor open there.
- [ ] Spec 0127 (bench tools), maintainer-only: AC9, AC13, the visual half of AC14 and AC15
  (`--benchmark-hotpath`) in its `spec.md`. Its eight suites and the three Quick Plot suites
  pass in CI (run of 2026-12-08); nothing in it has been walked by hand.
- [ ] Spec 0127 deferrals: JustFloat auto-detection in Quick Plot (declared framing refuses a
  config without a start sequence), a listen-only Modbus driver that turns sniffed registers into
  datasets, and API commands for the command list, auto-reply and the bus monitor.
- [ ] Spec 0132 follow-up, from the pre-mortem of 2026-12-08 (read from the code, never run): a
  hand-written parser that returns several rows per bus frame gets repeated or rewinding row
  times inside a burst, because `FrameReader::enqueueRecords` gives every record a 1 ns
  `frameStep` and `FrameBuilder` stamps row k at `timestamp + step * k`. DBC-imported parsers
  return one row and cannot hit it. No test covers a multi-row return on a CAN record; the CSV
  row merger and the MDF4 and session exports were not traced for equal stamps.
- [ ] `app/rcc/scripts/native/can_signal_map.md` and `modbus_register_map.md` (and their
  `rcc.qrc` entries) are orphans: their templates were removed on 2026-06-11.

- [ ] Spec 0125 (kiosk launcher control), maintainer-only: AC1 to AC17 in its `spec.md` on two
  screens with the launcher (AC14 to AC17 are the 2026-11-19 amendment: external dashboards as
  windows of their own under a control channel, never walked). `tst_kiosk_session` and
  `tst_kiosk_control` pass in CI, which ticks AC18 and covers only the unit halves of AC3, AC4
  and AC5. Open there, two items: a
  pop-out that already fills another screen
  survives a run-time `screen` command (deviation 14, needs `DashboardCanvas.qml`), and
  stay-on-top pop-outs may cover the launcher (AC8; the fix is gating `anyDashboardFullscreen`
  in `Dashboard.qml` on the application being active).
- [ ] Spec 0126 (launch defines), maintainer-only: re-dump `app/rcc/api/api-schema.json` with
  `--dump-api-schema` to confirm the two hand-added entries, then AC2 (the read from a control
  script), AC3 (a repeated key keeps the last value) and AC5 to AC8 in its `spec.md`. CI ran
  `tst_cli_spec_parsers` and the Linux half of `tests/integration/test_launch_defines.py`
  (AC1, AC4 and AC9 ticked); every CLI case is skipped on Windows, so the error line reaching a
  launcher's pipe on a Windows build without a console is still unverified.
- [ ] MDF4 replay crashes on load for large multi-group recordings: `sizePayloadColumns` in
  `core/Storage/MDF4/PlayerLoaderWorker.cpp` allocates a dense channels × rows grid before the
  merge, so ~900 channels over ~1M rows (two 48 kHz stream sources) asks for ~7 GB and the failed
  allocation ends the process. Needs per-group columns merged at read time, and a size guard that
  refuses with an error instead of crashing.
- [ ] Spec 0111 binary lane: it converts each value to text and back, and has no benchmark row.
- [ ] Spec 0113 T9, deferred 2026-11-10: the `display` surface (black glass behind plots) needs a
  light plot ink (axes, labels, grid) for plot, FFT and multiplot under a glass surface.
- [ ] Spec 0099 deferrals: span-lane writeback (T3, benchmark-gated) and ZMODEM backpressure and
  ZEOF timing (T15, needs a cross-layer HAL drain API). Briefs in its `findings.md`.
- [ ] Spec 0104 consolidation quarter, T3 to T19 in its `tasks.md`. T10 reads on 2026-12-01 and
  T14 on 2027-01-01.
- [ ] `ui.window.showMessageBox`: its `icon` parameter description (`WindowHandler.cpp`, and
  `api-schema.json` after it) still says `none` shows the application logo; since spec 0120 it
  shows no icon, as the help page says. Fixing it regenerates the schema surfaces, which needs a
  built binary, so spec 0120 left it.
- [ ] Spec 0120 R17 is not delivered: `MultiSelectionView.qml` hard-codes the dataset icon, so an
  output-widget batch shows the wrong one. The fix binds the icon to `multiSelectionKind` (outside
  the spec's file list); AC10's scenario (adding a group) never reaches the multi-selection view.
- [ ] Spec 0120 open question: any project script can open another trusted project, change its
  scripts and save it with a bare `project.save` in one `project.batch` call (ops `project.open`,
  `controlScript.set`, `project.save`), because "own file" is read at dispatch time; a JS macro
  can also do it across calls, since it survives `project.open`. Closing it means refusing
  project loads to scripts, or pinning "own file" to the project the script came from.
- [ ] Pin libplctag by commit hash instead of the `v2.6.0` tag in `lib/libplctag/CMakeLists.txt`,
  so a moved tag cannot change the build. A wrong hash breaks every configure, so it needs a
  configure run to prove (spec 0120 non-goal).

## Maintainer steps

CI answers every build, `ctest` and `--benchmark-hotpath` question, and runs the pytest suite
without the GUI tests; a pytest or sanitizer failure reddens the run without holding the release.
This section holds only what CI cannot do.

- [ ] Spec 0132 (CAN burst split): its first CI run is green (AC1 to AC5 ticked). On a real
  adapter (SLCAN, Seeed, gs_usb or SocketCAN) with the CAN Bus example: every signal updates at
  the simulator's rate, and `--verify` on that recording reports reproduced (AC7). Switch a UART
  project to CAN in Setup, connect, and check bursts still decode per frame. Run
  `--dump-api-schema`: the `busType` entry on `project.frameParser.dryRun` was added by hand and
  must show no diff. AC6 asks for `--benchmark-hotpath` on your build (the CI gate passed). Then
  set the spec to `done`.
- [ ] Still skipped in CI, each needing a decision: `test_dual_serial.py` (hard-skipped under `CI`),
  the `test_mqtt_scripting.py` broker-delivery skips (the broker is up, so they hide a timeout),
  `test_reconnect_request` (no API setter
  for Ask Devices for Their Dashboard), the audio capture cases (`snd-aloop` enumerates but does
  not stream) and the `test_new_driver_api.py` dialog case.

Decisions:

- [ ] Spec 0098 T30: accept the proposed replacement for the hostile publisher fixture
  (`tst_publisher_logic_strip` plus a two-instance observation), or decide otherwise.
- [ ] Spec 0107 R8: the macOS proof leg takes 367 s against a five-minute budget. Spec 0107 T3 and
  T6, and spec 0104 T4, wait on this.
- [ ] Spec 0107 R4: the Windows MSI proof step is off (`if: false` in `build-windows`, 2026-11-13).
  Six of sixty runs lost the hosted runner inside it, with no log left. Re-enable it as three
  steps (install, self-test, uninstall) so step status names the phase, or retire R4.

With a current build:

- [ ] Spec 0119 AC4: revert each of the three decisions in the table in its `tasks.md`, rebuild only
  `tst_resync_decisions`, and record the failure. AC5: `--benchmark-hotpath` before and after.
- [ ] The tests marked `gui`, which CI deselects: specs 0109 (T19), 0110 (T22) and 0120 (AC5,
  `tests/integration/test_message_box.py`).
- [ ] Regenerate the `.ts` files with the translation tool now passing `-no-obsolete` (spec 0120
  R16), which drops about 2,050 dead strings per language.
- [ ] Spec 0104 T5: run the released 4.2.1 macOS DMG under `arch -x86_64` with `--headless
  --selftest-suite qml` and record the result. Due the first week of November.

Observations by hand:

- [ ] Second instance: with one app on 7777, `--headless --api-server --api-port 7801` should
  listen on 7801 and leave `API/Enabled` as it was.
- [ ] Connect a project with several devices while one endpoint is down, and check the
  notification and the `sources` list of `io.getStatus`.
- [ ] Screenshots: spec 0113 AC1 and the spec 0114 CAN Bus example before and after (AC4).
- [ ] Spec 0120: a script's message box shows no app icon, and its provenance line stays on
  screen under a long `informativeText` (or decide to cap it); quitting with one open exits at
  once with no "did not stop" warning (AC5); the Tiny5 Mono families list, render, and survive a
  restart, and startup `footprint` drops about 19 MB with another font selected (AC9).
- [ ] Walks and rigs: spec 0097 T22 (audio rig and AC10 side by side), the observations in specs
  0108 (T26), 0109 (AC4), 0110 (AC5, on a board) and 0115 (T22), and spec 0117 AC2 to AC6 (the
  dataset dialogs from the tree, the flow diagram and the palette).
- [ ] Spec 0111 T60, steps 5 and 6: measure `MPU6050.ino` and the declared sketch on an Uno (AC6),
  and send a declaration line to the first 0106 release (AC8). CI compiles only `Minimal`, so the
  two declared example sketches have never been compiled.

Outside this repository:

- [ ] Spec 0111 publishing (T46): PyPI trusted publisher for `serialstudio`, the Arduino mirror
  repository (`ARDUINO_MIRROR_REPO`, `ARDUINO_MIRROR_TOKEN`), then set `FIRMWARE_PUBLISH`, and the
  Arduino registry PR.
- [ ] Spec 0112 T18: the macOS and Linux runs and the recorded portal result.
- [ ] `updates.json`: move `windows-msix` to 4.2.1 once the Store certifies it (pending since
  2026-10-28).
- [ ] Spec 0123 (package resources): the three ctest suites and the marker-package sealed run
  pass in CI (AC1, AC2, AC4, AC7, AC8 and AC11 ticked). Still to do: export
  `tests/fixtures/deploy/helper.ssproj` with Helper Programs on and `helper.py` as a resource,
  and run `tests/integration/test_sealed_session.py` against it (AC3 and AC5, skipped in CI as
  "not the helper package"). Check a plain launch and a double-clicked `.ssdeploy` on macOS (the startup event pass in
  `main.cpp`). The new dialog strings need translation and the help search index a rebuild.

## Specs still in progress

Specs whose `status:` is not `done` or `shelved` and that have no entry above (census of
2026-12-08; the count is unticked acceptance criteria in `spec.md`). Each needs its criteria
checked and ticked, or the spec closed or shelved. The other open specs (0097, 0098, 0099, 0104,
0107 to 0111, 0114, 0115, 0117, 0119, 0120, 0123, 0125, 0126, 0127 draft, 0132) already have
their own entries.

- [ ] 0087 aural alerts: 10 of 12 open.
- [ ] 0094 Pro-content connect gate: 13 of 16 open.
- [ ] 0095 structural invariant enforcement: 6 of 11 open.
- [ ] 0096 deployment packages: 9 of 13 open.
- [ ] 0100 new-user clarity: 11 of 15 open.
- [ ] 0101 drivable UI and one command surface: 14 of 16 open.
- [ ] 0116 Tango public icons: 10 of 15 open, and 3 tasks.
- [ ] 0118 text field styles and sizes: 3 of 7 open.
- [ ] 0122 AI file attachments: 6 of 8 open.
- [ ] 0124 measured harvest: 2 of 7 open.
- [ ] 0128 restore the trial wall: 8 of 8 open.
- [ ] 0129 Polar license activation: 5 of 8 open.
- [ ] 0130 bundled CANsub plugin: 6 of 9 open.
- [ ] 0131 parser fuzz targets: 6 of 8 open; the four fuzz suites pass in CI since `c36637753`,
  and AC2 waits on the weekly fuzzing job.
