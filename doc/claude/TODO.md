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

- [ ] Spec 0127 placeholder: `commands/lanes` (the Multi-Plot toolbar) borrows
  `commands/poliline` in `MultiPlot.qml` and in the `Plots.md` toolbar table until it has its
  own glyph.
- [ ] Spec 0146 placeholder: `session.mark` (the Mark command in the Start menu and the File
  menu) borrows `commands/database-export` in `app/rcc/commands/dashboard.json` until it has
  its own glyph, a flag or a pin.
- [ ] Spec 0147 placeholders: `db.explore` borrows `widgets/plot` and `db.compareSession`
  borrows `widgets/multiplot` in `app/rcc/commands/database.json` until each has its own
  glyph in the `database/` category.

<!-- claim-verify on -->

## The 4.3.0 release

- [ ] [Spec 0136](specs/0136-release-4-3-0/spec.md), draft, waiting for approval. It holds everything
  4.3.0 needs: fixes, features, and the checks moved from the specs closed on 2026-12-17, grouped by
  the equipment they need. Only what is *not* part of that release stays in this file.

## Code follow-ups

- [ ] Found with GHSA-m9wm-gpx8-3rfj, not fixed there because it sits on the pipeline path and
  needs the hotpath review: a project's `fftSamples` reaches `StreamWorker`'s
  `state.fftRing.resize()` through `StreamConfigBuilder::appendProjectChannels` with only a `> 0`
  check, so a stream-lane (Audio) project with `"fftSamples": 2147483647` allocates about 16 GB
  per dataset. The widgets already cap it with `Widgets::normalizedFftSize`; the builder needs the
  same ceiling from a layer it may include.
- [ ] [Spec 0149](specs/0149-joystick-control-on-connect/spec.md) (Joystick Control on connect,
  rumble) is in the tree, compiled by nobody yet. What settles it: a build, then `ctest -R
  "tst_joystick_on_connect|tst_joystick_rumble|tst_joystick_router"` and the three command-table
  suites, `pytest tests/integration/test_joystick_on_connect.py
  tests/integration/test_joystick_rumble.py`, and AC7, AC8, AC9 and AC16 by hand with a gamepad.
  Still owed: `--dump-api-schema` for `joysticks.rumble`, then `sanitize-commit.py`.
  `ProjectLoader.cpp` is 2 lines over the 1500-line cap.
- [ ] [Spec 0148](specs/0148-portable-joystick-bindings/spec.md) (portable joystick bindings) is
  in the tree, compiled by nobody yet. What settles it: a build, then the `ctest` suites
  `tst_joystick_binding`, `tst_joystick_router` and `tst_frame_serialization`, and AC1, AC6 and
  AC7 by hand with a gamepad. Still owed: `sanitize-commit.py`, once the tree holds no one
  else's uncommitted files.
- [ ] Specs [0142](specs/0142-no-data-alarm/spec.md),
  [0143](specs/0143-alarm-delay/spec.md),
  [0144](specs/0144-recording-loss-accounting/spec.md),
  [0145](specs/0145-frame-pacing-metric/spec.md),
  [0146](specs/0146-session-marks/spec.md) and
  [0147](specs/0147-session-explorer/spec.md) were written on 2026-12-28 on a machine with no
  compiler and no compile database: nothing in them has been compiled or run, and each sits
  at `draft` with an Amendment 1 that lists where it left its approved design and size. What
  settles them: a build on every platform; the `ctest` suites `tst_alarm_delay`,
  `tst_property_validators`, `tst_source_silence_watch`, `tst_frame_consumer`,
  `tst_session_losses`, `tst_frame_pacing`, `tst_session_marks`, `tst_session_overview`,
  `tst_sessions_legacy_archive` and `tst_sealed_policy_registry`; the 256 kHz gate; then,
  against a running Pro build, `tests/integration/test_alarm_delay.py`,
  `test_no_data_alarm.py`, `test_session_loss_records.py`, `test_session_marks.py`,
  `test_session_overview.py` and `tests/performance/test_frame_pacing.py -s`. Also owed:
  `--dump-api-schema` for the new commands and response fields, a translation refresh, and
  the by-eye criteria each spec's amendment names. Then tick the boxes and set each `done`.
- [ ] [Spec 0137](specs/0137-startup-stall-evidence/spec.md) (startup stall evidence) was written
  on a machine with no compile database, so CI is its first build. A green run answers all of
  it: the `ctest` suites `tst_startup_trace`, `tst_workspace_fallback` and `tst_theme_catalog`,
  the 256 kHz gate, and the slow-start leg of `test-suite.yml`
  (`tests/integration/test_startup_report.py`: the report, the Problem Center entry, and on
  macOS the `.sample.txt` against the signed bundle). Then tick AC1 to AC7 there and set it
  `done`. Only the first-frame path of a windowed launch stays unobserved.
- [ ] [Spec 0138](specs/0138-session-compact-storage/spec.md) (compact session storage) was
  written on a machine with no compile database, so CI was its first build (it builds on every
  platform as of 2026-12-22). What settles it: the `ctest` suites `tst_block_compactor`,
  `tst_stream_block_codec`, `tst_sessions_export_worker` and `tst_sessions_legacy_archive`,
  then `tests/integration/test_session_compact_storage.py` against a running app with
  `SS_BINARY` set, then by hand the two Project Editor toggles (toggle, undo, save, reload),
  playback of a compact session, and one APU engine test with both options on. Then tick AC1
  to AC13 there and set it `done`. Playback is a manual check only: the integration test
  cannot replay, because no API command closes the session player and the first CI run that
  tried left 39 later tests without live frames. AC5's replay half needs that command or the
  manual check.
- [ ] Spec 0138, found in review and left open: a session recorded or verified under a
  `--session-storage` override that differs in its 32-bit setting can report a divergence that
  is not one (proposed: regeneration follows the archive and ignores the override); a reader
  that refuses a row skips it and still reports success; the long-row fallback of
  `decodeBlockRowAt()` has no test.
- [ ] [Spec 0139](specs/0139-stream-block-loss/spec.md) (stream sources stop losing whole
  blocks) was written on a machine with no compile database, so CI is its first build. What
  settles it: `ctest -R tst_stream_worker`, the 256 kHz gate, then on the APU cell a 60 s
  recording with no hole that is a whole number of blocks and `stream.getSources` reporting
  zero `displayDrops` (AC7), and a transform that sleeps past the hold showing
  `stream-blocks-lost` in the Problem Center (AC8). Then tick AC1 to AC10 there and set it
  `done`. Its two open questions (a lost-block count in the session file, the 32 MB budget)
  are the maintainer's.
- [ ] Spec 0137 left three decisions open, listed in its amendment: a modal prompt during the
  launch counts as startup time, the "Problems" finding texts are not extracted by `lupdate`
  (all four checker families), and `doc/help/Problem-Center.md` lacks the two new checker ids.
- [ ] The parked needle of `Meter.qml` (2026-12-22) has not been seen running: check the rest
  angle (`restOffsetDeg` 4) on a real dashboard. The Warning tint for an invalid sample
  (`faceSeverity()` in `ValueFormat.js`) is unseen on the bar, the gauge, the meter and their
  digital pages.
- [ ] Standards audit of 2026-12-01: 67 open items, by severity, each with a ready prompt, in
  [TODO-standards-audit.md](TODO-standards-audit.md). Five of them are in spec 0136 (R12 to R14).
- [ ] Real Modbus coil writes: `IO::Drivers::Modbus::write` only writes holding registers, so
  `modbusWriteCoil` is an alias for a register write and the importer makes no coil control (spec
  0136 R12). Needs a coil marker in the payload and a device to prove it.
- [ ] Spec 0127 deferrals: JustFloat auto-detection in Quick Plot (declared framing refuses a
  config without a start sequence), a listen-only Modbus driver that turns sniffed registers into
  datasets, and API commands for the command list, auto-reply and the bus monitor.
- [ ] `app/rcc/scripts/native/can_signal_map.md` and `modbus_register_map.md` (and their
  `rcc.qrc` entries) are orphans: their templates were removed on 2026-06-11.
- [ ] MDF4 replay of oversized recordings: spec 0136 R3 refuses them. Playing them needs per-group
  columns merged at read time, instead of the dense channels × rows grid in
  `core/Storage/MDF4/PlayerLoaderWorker.cpp`.
- [ ] Spec 0099 T15: ZMODEM backpressure and ZEOF timing. Needs a HAL call that reports how much a
  driver still has to send. Brief in its `findings.md`.
- [ ] Spec 0125, two known gaps: a pop-out that already fills another screen survives a run-time
  `screen` command (deviation 14, needs `DashboardCanvas.qml`), and stay-on-top pop-outs may cover
  the launcher (the fix is gating `anyDashboardFullscreen` in `Dashboard.qml` on the application
  being active).
- [ ] From spec 0104, kept without a date: an architecture overview of at most 3,000 words, a reason
  on every lint suppression (231 markers on 2026-12-17), fewer skipped tests, and the dead-code
  candidates from the 2026 comment cleanup.
- [ ] Spec 0111 binary lane: it converts each value to text and back, and has no benchmark row.
- [ ] Spec 0113 T9, deferred 2026-11-10: the `display` surface (black glass behind plots) needs a
  light plot ink (axes, labels, grid) for plot, FFT and multiplot under a glass surface.
- [ ] `ui.window.showMessageBox`: its `icon` parameter description (`WindowHandler.cpp`, and
  `api-schema.json` after it) still says `none` shows the application logo; since spec 0120 it
  shows no icon, as the help page says. The fix is the C++ string plus the same edit in the
  snapshot; the schema step of `build-linux` in `ci.yml` proves the two agree.

## Maintainer steps

CI answers every build, `ctest` and `--benchmark-hotpath` question, and runs the pytest suite
without the GUI tests; a pytest or sanitizer failure reddens the run without holding the release.
This section holds only what CI cannot do.

- [ ] Still skipped in CI, each needing a decision: `test_dual_serial.py` (hard-skipped under `CI`),
  the `test_mqtt_scripting.py` broker-delivery skips (the broker is up, so they hide a timeout),
  `test_reconnect_request` (no API setter
  for Ask Devices for Their Dashboard), the audio capture cases (`snd-aloop` enumerates but does
  not stream) and the `test_new_driver_api.py` dialog case.

Observations by hand:

- [ ] Spec 0113 AC1 screenshots.
- [ ] Spec 0132: switch a UART project to CAN in Setup, connect, and check bursts still decode per
  frame.
- [ ] Spec 0123: a plain launch and a double-clicked `.ssdeploy` on macOS (the startup event pass in
  `main.cpp`).
- [ ] Second instance: with one app on 7777, `--headless --api-server --api-port 7801` should
  listen on 7801 and leave `API/Enabled` as it was.
- [ ] Connect a project with several devices while one endpoint is down, and check the
  notification and the `sources` list of `io.getStatus`.

Outside this repository:

- [ ] Reply to the open issues: 21 open on 2026-12-17, 11 with no maintainer reply.
- [ ] Spec 0111 publishing (T46): PyPI trusted publisher for `serialstudio`, the Arduino mirror
  repository (`ARDUINO_MIRROR_REPO`, `ARDUINO_MIRROR_TOKEN`), then set `FIRMWARE_PUBLISH`, and the
  Arduino registry PR.
- [ ] Polar offline certificates: a license held only by Polar cannot get one until the backend
  changes. Needed before the first Lifetime sale on Polar (spec 0129).
- [ ] `updates.json`: move `windows-msix` from 4.2.2 to 4.2.4 once the Store certifies it.
- [ ] Spec 0112 T18: the macOS and Linux runs and the recorded portal result.
