---
spec: 0130-bundled-cansub-plugin
title: Bundled CANsub Plugin
status: done         # closed 2026-12-17, open checks in spec 0136
created: 2026-12-02
author: Alex Spataru
---

# Spec 0130 — Bundled CANsub Plugin

> **Closed 2026-12-17.** The work is on master, but AC1, AC2, AC3, AC4, AC9 were never fully
> confirmed. They move to the blocking list of [spec 0136](../0136-release-4-3-0/spec.md). AC8
> waits on CSS Electronics and gates nothing.

> **Step 1 of 2 — what, why, and the design.** Everything above **Design** is readable without
> the codebase: no file paths, no class names, no signal wiring. Gate: do not start
> `/ss-implement` until a human marks this `approved`. It is the only gate.

## Problem / Motivation

PR #394 (merged 2026-12-01) taught the CAN Bus driver about the CSS Electronics CANsub, but the
plugin that talks to the device is not in the app. A user has to find the qt-cansub releases page,
pick the build that matches Qt 6, and place it by hand in a `plugins/canbus` folder next to the
other CAN plugins. Until 2026-12-02 that page had no Qt 6 build for Windows at all, and it still has
none for macOS. A plugin built against a different Qt minor is not guaranteed to load.

CSS Electronics agreed in the PR thread to Serial Studio shipping the plugin in every official
build, commercial ones included, with their third-party notices. Both projects are MIT. They build
with Qt 6.9 and 6.10 on Windows and Linux and have never built for macOS; the maintainer offered to
do that build and send fixes upstream.

## Goals

- A Pro user on Windows, macOS or Linux installs Serial Studio, plugs in a CANsub, and finds it in
  the CAN driver list with nothing else to download.
- The plugin is built from source against the same Qt the package ships.
- The source is pinned in the repository at upstream release `2026-11-09` and builds with no
  network access.
- Every package that carries the plugin carries its third-party notices.
- macOS problems found on the way are small enough to send upstream as patches.

## Non-Goals

- Changing how the CAN Bus driver uses the plugin (the listen-only key, the display name). PR #394
  settled that.
- Exposing the plugin's other options (sample point, manual bit timing, auto reset, connect by IP
  with an expected hostname) in the UI.
- Shipping the plugin in the GPL build. CAN Bus is a Pro driver.
- Hardware verification. Nobody on this side owns a CANsub; CSS Electronics tests the bundled
  builds, as agreed in the PR.
- Tracking upstream automatically. A bump is a manual tree swap.

## Requirements

1. **R1** — In an official Pro package for Windows, macOS (both architectures) and Linux (x64 and
   arm64), the CAN driver list contains "CSS Electronics CANsub" on a clean machine.
2. **R2** — The plugin is compiled during the normal application build from source held in the
   repository; no step downloads CANsub code or binaries.
3. **R3** — The plugin and the OPC UA driver work in the same process. Neither one's TLS library
   replaces the other's.
4. **R4** — A developer build run from the build folder also lists the plugin.
5. **R5** — When the build machine cannot build the plugin (CMake older than the plugin needs, or
   the option switched off), the application still configures, builds and runs; the build log says
   the plugin was skipped and why.
6. **R6** — The third-party notices for the plugin, its SDK, and the code they bundle are visible
   in the app's acknowledgements and ship as a file inside each package.
7. **R7** — The repository records, per vendored tree, the upstream release and commit, and any
   local change to upstream files.
8. **R8** — The "no interfaces" hint and the user manual no longer tell users to download the
   plugin, and the manual lists CANsub for every platform the package covers.
9. **R9** — A package missing the plugin fails CI rather than shipping.
10. **R10** — Added at approval. A package whose plugin is present but cannot be loaded (a missing
    dependency, a Qt or runtime mismatch, a wrong architecture) fails CI too, on every platform, and
    a developer can run the same check on a local build.

## Acceptance Criteria

- [ ] **AC1** (R1, R4) — On the maintainer's Windows build, the CAN driver picker shows "CSS
  Electronics CANsub"; the same on the Mac build. Confirmed in the running app, and through the API
  server's CAN plugin list.
- [ ] **AC2** (R2) — A configure and build with the network disconnected produces the plugin.
- [ ] **AC3** (R3) — With the plugin loaded, an OPC UA connection with a security policy still
  opens (maintainer check against the OPC UA test server), and the plugin's file contains no
  dependency on the application's TLS library.
- [ ] **AC4** (R5) — Configuring with the option off prints the skip line and the build succeeds.
- [x] **AC5** (R6, R7) — `reuse lint` passes; the acknowledgements text names CANsub, QMdnsEngine,
  Mbed TLS 4.2.0, Zephyr and picohttpparser; the provenance file has both trees.
- [x] **AC6** (R9) — Each packaging job asserts the plugin file exists in its package tree; on
  macOS the bundle verifier passes for both slices of the plugin.
- [x] **AC7** (R8) — `documentation-verify.py` passes on the edited pages; the hint text carries no
  link.
- [ ] **AC9** (R10) — `--headless --selftest-suite plugins` exits 0 on the maintainer's build and
  in CI on the Linux AppImages, both slices of the macOS DMG, and the unpacked Windows tree. The
  suite finds the plugin in a `canbus` plugin folder, loads it with `QPluginLoader` and creates a
  device; metadata alone proves only that the file is there. Needs a build configured with `SS_INAPP_TESTS=ON`.
- [ ] **AC8** (R1) — CSS Electronics confirm on hardware, from the CI artifacts, in the PR thread.
  Tracked, not gating the merge.

## Constraints & Invariants

- **The plugin is a separate binary.** Its SDK embeds Mbed TLS 4.2.0; the application links Mbed
  TLS 3.6.7 for OPC UA. They cannot share one link.
- **The plugin's build is isolated from the application's.** The SDK's build defines targets named
  `mbedtls` and `mbedx509` and force-writes the Mbed TLS configuration into the CMake cache; inside
  the application's configure that is a duplicate-target error at best and, at worst, OPC UA's TLS
  silently rebuilt with the CANsub minimal configuration on the second configure.
- Upstream build files stay as shipped, apart from patches recorded under R7.
- No new build requirement for people who do not want the plugin: the repository's CMake floor
  stays 3.20.
- Pro only (`BUILD_COMMERCIAL`).
- CI package jobs, macOS signing and notarisation, and the universal merge keep passing.

## Premise Check

- **Question 1:** Can the plugin be linked into the executable, which would remove all packaging
  work?
- **Measured:** Public function names declared by the two Mbed TLS trees: 293 in the SDK's 4.2.0
  subset, 968 in the vendored 3.6.7, 290 in both.
- **Verdict:** No. Separate binary, isolated build. This shaped the design rather than killing it.
- **Question 2 (the one that could kill it):** Does the plugin compile and link against Qt 6.11
  with MSVC and with Apple clang?
- **Measured:** Not measurable in this session. The machine has no clang and no compile database,
  and building is the maintainer's. Evidence short of a build: upstream builds with Qt 6.9 and 6.10
  under MSVC; the SDK has no socket or OS calls beyond a mutex (`pthread` or Win32); the plugin's
  one platform file already has a macOS branch for the keep-alive option. One certain macOS
  failure: the build passes `--gc-sections` to every non-MSVC linker, which Apple's linker rejects.
- **Verdict:** Open until the first build. Kill test for the maintainer, about ten minutes per
  platform: upstream's own standalone build against the local Qt 6.11
  (`-DUSE_QT6=ON -DCMAKE_PREFIX_PATH=<Qt> -DFETCHCONTENT_SOURCE_DIR_CANSUB=<sdk>`). If macOS needs
  more than a linker-flag patch, macOS moves to a follow-up and R1 ships for Windows and Linux.

## Design

### Approach

**Sidecar sub-build.** Both upstream trees are vendored under `lib/`. `lib/CMakeLists.txt` gains an
`SS_ENABLE_CANSUB` block (default ON, commercial only, auto-off below CMake 3.30 with a status
line) that drives upstream's own CMake project through `ExternalProject_Add`: a separate configure
with its own cache and target namespace, handed the application's compiler, build type, Qt prefix,
macOS architecture and deployment target, plus `USE_QT6=ON` and
`FETCHCONTENT_SOURCE_DIR_CANSUB` pointing at the vendored SDK. That is the build CSS Electronics
described in the PR. A `target_link_cansub_plugin(<app>)` function, shaped like the existing
`target_link_libusb()`, adds the build-order dependency and places the module: next to the
executable under `canbus/` for developer runs, `plugins/canbus` in the Windows install tree,
`Contents/PlugIns/canbus` in the macOS bundle. Linux packaging copies it into the AppDir next to
the Qt CAN plugins it already copies by hand.

Rejected: **in-tree targets** (a Serial Studio-authored build of the plugin, SDK and Mbed TLS 4.2
with a target prefix: applies the app's hardening flags, but about 150 lines of build logic to keep
in step with upstream), **static import** (dead on the premise check), **prebuilt fetch**
(downloads upstream's released binaries by checksum: a third of the work, but no macOS and not
built against our Qt).

### Affected files

| File | Change | ± lines |
|------|--------|---------|
| `lib/qt-cansub/**` | New. Upstream tag `2026-11-09` (commit `ba34dc11`), about 105 files, 0.8 MB. Dropped: `CLAUDE.md`, `containers/`, `vcpkg*.json`. One local patch to its `CMakeLists.txt`: `-dead_strip` instead of `--gc-sections` on Apple | vendored, +4 patch |
| `lib/c-cpp-sdk-cansub/**` | New. Upstream tag `2026-11-09` (commit `f9ba26fd`), about 415 files, 8.0 MB (7.5 MB is its Mbed TLS 4.2.0 subset). Dropped: the `CLAUDE.md` files, `docs/` | vendored |
| `lib/CMakeLists.txt` | `SS_ENABLE_CANSUB` option, the `ExternalProject_Add` block, `target_link_cansub_plugin()` with the per-platform copy and install rules, notices install | +110 |
| `app/CMakeLists.txt` | Call `target_link_cansub_plugin()`; one line in the linked-libraries comment | +3 |
| `lib/VERSIONS.json` | Two tree entries with tag, commit, and the patch note | +24 |
| `REUSE.toml` | Annotations: plugin and SDK (MIT, CSS Electronics), QMdnsEngine (MIT), Mbed TLS and Zephyr (Apache-2.0), picohttpparser (MIT) | +36 |
| `app/rcc/messages/Acknowledgements.txt` | CANsub section: what ships, where, and the notices not already in the file | +70 |
| `core/Devices/IO/Drivers/CANBus.cpp` | `noInterfacesHint()`: drop the releases link | +2 −2 |
| `app/src/SelfTest/SelfTest.cpp` | R10: a `plugins` pre-root suite, compiled only when the plugin is bundled, that discovers the plugin and creates a device through it | +38 |
| `app/deploy/macOS/info-pro.plist`, `info-gpl3.plist` | `NSLocalNetworkUsageDescription` (Open Question 2, approved as recommended) | +4 |
| `scripts/ci/linux-create-appdir.sh` | Copy the built plugin into `AppDir/usr/plugins/canbus`; fail when it is absent | +8 |
| `.github/workflows/ci.yml` | macOS Intel job uploads its plugin slice; merge job lipos `PlugIns/canbus`; the `plugins` suite runs on the AppImages, both DMG slices and the unpacked Windows tree | +65 |
| `doc/help/Drivers-CAN-Bus.md`, `Devices.md`, `Communication-Protocols.md`, `Protocol-Setup-Guides.md`, `examples/CAN Bus Example/README.md` | CANsub is bundled, on all three platforms; remove the separate-plugin wording | +8 −8 |
| **Total** | authored: build 153 / CI 78 / code 42 / legal and docs 142; vendored: 500 files, 9.4 MB on disk | **≈ +415 authored** |

Translation `.ts`/`.qm` files are derived and are not touched; the reworded hint is picked up by
the next translation pass.

### Hotpath & threading impact

- **Touches the hotpath?** No. No file on the frame pipeline changes. The plugin runs behind
  `QCanBusDevice`, exactly as an externally installed copy does today.
- **New cross-thread signal/slot?** No.
- **New input to a cached hotpath flag?** No.
- **Timestamp ownership** — unchanged; the CAN driver stamps at its boundary.

One behavior to know, already true for anyone who installed the plugin by hand: refreshing the
interface list for CANsub blocks the calling thread for 2 s of mDNS discovery (upstream documents
it). With the plugin in every Pro package, more users can hit it. Not changed here; named so it is
a decision and not a surprise.

### Data model, API and UI

None. No project keys, no API commands, no QML. The plugin key stays `CANsub`, so PR #394's code is
untouched apart from the hint string.

### Tradeoffs

| Decision | Options | Chosen + why |
|----------|---------|--------------|
| How the plugin is built | sub-build of upstream's project / our own in-tree targets | Sub-build. Upstream's file is the tested path and a bump stays a tree swap. Cost: the app's hardening, LTO and PGO flags do not reach the plugin |
| Source acquisition | checked-in trees / FetchContent pinned to a commit (as libusb, libplctag) | Checked-in, as promised in the PR and required by R2. Cost: 8.8 MB in the repository |
| Vendored Mbed TLS 4.2 next to `lib/mbedtls` 3.6.7 | keep both / make the SDK use ours | Keep both. 4.x is PSA-only and open62541 stops at 3.x; the SDK is written against 4.2 |
| CMake 3.30 requirement | raise the repo floor / gate only the plugin | Gate only the plugin (R5). CI installs a current CMake, so official packages always carry it |
| Build types | pass through / map to Debug or Release | Map: upstream hard-fails on anything else. `RelWithDebInfo` and `MinSizeRel` become `Release` |
| Trimming the vendored trees | verbatim / drop non-build files | Drop only the upstream `CLAUDE.md` files (they would be read as instructions for this repo), container and vcpkg files, and the SDK's `docs/`. Everything the build reads stays |
| GPL build | ship / skip | Skip. The driver that would load it is Pro only |

### Risks

- **Compiler or runtime mismatch.** The sub-build must use the same compiler, C runtime and build
  type as the app, or the module fails to load with no error beyond an empty driver list. The
  block forwards them explicitly; AC1 is the check.
- **macOS rpaths and the universal merge.** The plugin is built per architecture and must resolve
  Qt from `Contents/Frameworks` in both slices; issue #392 was this exact class. The existing
  bundle verifier walks every Mach-O, so AC6 covers it, but the Intel job has to publish the slice
  and the merge has to lipo it.
- **macOS local-network privacy.** Discovery is mDNS. Neither `Info.plist` declares a local-network
  usage string today, so on recent macOS the permission prompt shows generic text, and a denied
  prompt means an empty interface list. See Open Questions.
- **A patched upstream file.** One patch now; each later one makes a bump less mechanical. Sent
  upstream so the next tag removes it.
- **Notarisation.** A new signed Mach-O inside the bundle. `codesign --deep` covers `PlugIns`, as
  it does for Qt's own plugins.
- **Unhardened third-party code handling TLS and device traffic.** The plugin parses network input
  from the device without the app's hardening flags. Accepted for now; passing the hardening flags
  through the sub-build is a possible follow-up.
- **Developer machines with an older CMake** silently get a build without the plugin. The status
  line is the mitigation.

### Tests

- AC1: maintainer observation on Windows and macOS; API server CAN plugin list on a running app.
- AC2: maintainer, one offline configure and build.
- AC3: maintainer, OPC UA secured connection with the plugin present; `dumpbin /dependents` (or
  `otool -L`) on the plugin.
- AC4: maintainer, one configure with `-DSS_ENABLE_CANSUB=OFF`.
- AC5: `reuse lint` in CI; read of the acknowledgements and `lib/VERSIONS.json`.
- AC6: the new CI assertions and `scripts/ci/macos-verify-bundle.py`.
- AC7: `scripts/documentation-verify.py`.
- No C++ unit test: nothing first-party gains logic.

## Open Questions

All four were approved as recommended on 2026-12-02. Question 1 stays open in practice: the Windows
dev machine's CMake version is still unread.

1. **CMake on the Windows dev machine.** The Qt-bundled CMake under `C:/Developer/Qt/Tools` could
   not be queried here. Below 3.30 the plugin is skipped locally (R5) while CI still ships it.
   Recommendation: accept, and update that CMake if AC1 is to be checked on Windows.
2. **macOS local-network usage string.** Add `NSLocalNetworkUsageDescription` to both plists in
   this change, or after the first macOS test shows what the prompt looks like? Recommendation: add
   it now; it also describes the app's existing UDP and TCP drivers honestly.
3. **Hardening flags for the plugin.** Forward them into the sub-build now, or leave the plugin on
   upstream's flags for the first release? Recommendation: leave, so the first bundled build is the
   configuration CSS Electronics tested.
4. **Order of work.** Run the Question 2 kill test before `/ss-implement`, or let the first
   implemented build be the test? Recommendation: let the implementation be the test on Windows,
   and run the standalone build on the Mac first, since macOS is the unknown.
