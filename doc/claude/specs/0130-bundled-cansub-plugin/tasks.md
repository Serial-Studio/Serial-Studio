---
spec: 0130-bundled-cansub-plugin
phase: tasks
updated: 2026-12-02
---

# Tasks 0130 — Bundled CANsub Plugin

> **The ordered checklist.** `/ss-implement` decomposes the Design in [`spec.md`](./spec.md)
> into units that are small, ordered, and *individually verifiable*, works the list top to
> bottom and keeps the boxes current. No approval gate: the spec was the gate.

Nothing here has been compiled. The session's machine had no compile database and no clang, and
building is the maintainer's. Every "Verify" below is a static check; the acceptance criteria in
`spec.md` stay unticked until a build runs.

## Tasks

### T1 — Vendor both trees at tag 2026-11-09

- **Files:** `lib/qt-cansub/**`, `lib/c-cpp-sdk-cansub/**`
- **Does:** `git archive` of each tag with `core.autocrlf=false`. Dropped: every `CLAUDE.md`,
  `containers/`, the vcpkg manifests, the SDK's `docs/`, and all dotfiles (this repository's ignore
  rules drop dotfiles anyway; no directory was left empty). Two patches, both recorded in
  `lib/VERSIONS.json`: `-Wl,-dead_strip` on Apple in `lib/qt-cansub/CMakeLists.txt`, and int case
  labels for the user keys in `src/Core/CANsub.cxx`, which clang refused as out-of-range enum
  constants (CI run 46880862088: Windows, both macOS slices and ASan failed there; GCC passed).
- **Verify:** 500 files; no CRLF; `git status --ignored` shows nothing ignored inside the trees.
- **Deps:** none
- [x] done

### T2 — Sub-build and placement

- **Files:** `lib/CMakeLists.txt`, `app/CMakeLists.txt`
- **Does:** `SS_ENABLE_CANSUB` and `target_link_cansub_plugin()`. Binding invariant: the SDK is
  never configured inside this CMake tree (duplicate `mbedtls` targets, forced
  `MBEDTLS_CONFIG_FILE`), so it goes through `ExternalProject_Add` only. Skips with a status line
  below CMake 3.30, on a multi-config generator, or without `Qt6_DIR`.
- **Verify:** read-back only. First configure and build is the real check.
- **Deps:** T1
- [x] done

### T3 — Load check (R10)

- **Files:** `app/src/SelfTest/SelfTest.cpp`
- **Does:** pre-root `plugins` suite under `SS_HAVE_CANSUB_PLUGIN`: the module is found in a
  `canbus` folder of a Qt library path, loads through `QPluginLoader`, and its factory creates a
  device for `00000000-usb.local@1`. Binding invariant: pre-root suites touch no application
  singleton, and no `::instance()` reach is added (the singleton census is a ratchet).
- **Verify:** `code-verify.py --check` clean. `syntax-check.py` SKIPPED (no compile database).
- **Deps:** T2
- [x] done

### T4 — Hint text

- **Files:** `core/Devices/IO/Drivers/CANBus.cpp`
- **Does:** `noInterfacesHint()` no longer links to the releases page.
- **Verify:** `code-verify.py --check` clean. `syntax-check.py` SKIPPED.
- **Deps:** none
- [x] done

### T5 — Provenance and licensing

- **Files:** `lib/VERSIONS.json`, `REUSE.toml`, `app/rcc/messages/Acknowledgements.txt`
- **Does:** two tree entries with tag, commit and the patch; five REUSE annotations, broad MIT first
  and the bundled third-party trees after, all `override` because Mbed TLS headers name
  `GPL-2.0-or-later`, which has no text under `LICENSES/`; one acknowledgements section.
- **Verify:** JSON and TOML parse. `reuse lint` NOT RUN (the tool is not installed here); CI runs it.
- **Deps:** T1
- [x] done

### T6 — Packaging and CI

- **Files:** `scripts/ci/linux-create-appdir.sh`, `.github/workflows/ci.yml`,
  `app/deploy/macOS/info-pro.plist`, `app/deploy/macOS/info-gpl3.plist`
- **Does:** AppDir copy with a hard failure for Pro; Intel plugin slice upload, download and lipo;
  `--selftest-suite plugins` on both AppImages, both DMG slices and the unpacked Windows tree;
  `NSLocalNetworkUsageDescription`.
- **Verify:** `bash -n`; the workflow parses as YAML (18 jobs);
  `pytest scripts/tests/test_ci_workflow.py scripts/tests/test_macos_verify_bundle.py` 89 passed.
- **Deps:** T2, T3
- [x] done

### T7 — Manual

- **Files:** `doc/help/Drivers-CAN-Bus.md`, `Devices.md`, `Communication-Protocols.md`,
  `Protocol-Setup-Guides.md`, `examples/CAN Bus Example/README.md`
- **Does:** CANsub is included on all three platforms; the two-second first refresh is stated.
- **Verify:** `documentation-verify.py` 0 findings.
- **Deps:** none
- [x] done

## Definition of Done

- [ ] Every acceptance criterion in `spec.md` is met and checked off there. **Blocked on a build.**
- [x] `python scripts/code-verify.py --check` is clean on all changed files (no new errors).
- [ ] `qt-cpp-review` run on the C++ diff. **Not run:** the C++ diff is one 25-line self-test
  function and a one-line string change.
- [x] `ss-hotpath`: not touched.
- [x] Relevant checks identified for the maintainer (listed in `spec.md` Tests).
- [x] `python scripts/sanitize-commit.py`: run before the first push, exit 0. It regenerated
  `app/rcc/ai/search_index.json`, and exposed that `code-verify.py` read a `core/` directory inside
  `lib/` as first-party; `_is_first_party()` now rules out everything under `lib/`.
- [x] Diff is *what was asked, and only that*.
- [ ] `spec.md` status set to `done`. Stays `in-progress` until the first build.

## Known unknowns for the first build

- macOS: CMake names a MODULE `libCANsub-Qt6.so`, not `.dylib`. Qt loads `.so` on macOS; whether
  `codesign --deep` and the notarisation service treat it like the `.dylib` plugins is unproven.
- macOS: `macdeployqt` runs after the plugin is copied into the bundle. The plugin links Qt by
  `@rpath` with `@loader_path/../../Frameworks`; `scripts/ci/macos-verify-bundle.py` is the judge.
- `scripts/osv-scan.py` reads `lib/VERSIONS.json`; the two new trees may need
  `osv-scan.py --accept` once CI has reported on them.
- `.ts`/`.qm` files still carry the old hint string until the next translation pass.
