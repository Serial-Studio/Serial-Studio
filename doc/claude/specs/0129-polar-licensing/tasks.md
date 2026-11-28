---
spec: 0129-polar-licensing
phase: tasks
updated: 2026-11-28
---

# Tasks 0129 — Polar License Activation

- [x] **T1** — `app/src/Licensing/PolarLicense.h/.cpp`: request bodies, reply verdicts, normalized
      documents. Verify: `syntax-check.py`, `code-verify.py --check`.
- [x] **T2** — `app/src/Licensing/Polar.h/.cpp`: Polar-first activate, validate and
      deactivate; Lemon Squeezy requests kept as fallbacks; store check per provider; key length.
      Invariant: an unknown key or an outage never clears a stored license. Own commit.
- [x] **T3** — `app/tests/tst_polar_license.cpp` and its registration (Pro configure only).
- [x] **T4** — `CMakeLists.txt` configure check, `app/CMakeLists.txt` sources.
- [x] **T5** — `LicenseManagement.qml` seat label, `LicensingHandler.cpp` text,
      `tests/integration/test_licensing.py`.
- [x] **T6** — Privacy policy and directory map.

## Definition of Done

- [ ] AC1-AC6 observed by the maintainer (build, store import).
- [x] `code-verify.py --check` clean on changed files; `syntax-check.py` ok on the C++ sources.
      The unit suite's own syntax check stops at its `.moc` include, which only a build generates.
- [ ] `qt-cpp-review` on the C++ diff. NOT RUN.
- [x] Hotpath not touched.
- [ ] `spec.md` status set to `done`.
