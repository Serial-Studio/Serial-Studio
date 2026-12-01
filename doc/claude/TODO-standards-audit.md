# Standards audit: open work (2026-12-01)

An external review of the tree against published standards (CERT C/C++, CWE, OWASP ASVS 4.0.3,
the OpenSSF Compiler Options Hardening Guide, GitHub's Actions hardening guide, SLSA, REUSE, the
Modbus, CAN, BLE, MQTT and ZMODEM specifications, IEEE 754 and ISO 80000). Each item is one
checkbox. The text after the ID is a self-contained prompt for a Claude Code session in this repo.
Delete an item in the commit that resolves it, as in [TODO.md](TODO.md).

Coverage was sampled by risk, not exhaustive: about a quarter to a half of each area was read.
No finding in an unread file means "not assessed", not "clean". Nothing here was built, and no
app was running, so C++ items rest on reading the code, and numeric items on NumPy, SciPy or SQLite
transcriptions of it.

Items marked **protected surface** touch licensing or API auth and consent. Per CLAUDE.md's Trust
Contract they go through `/ss-spec`, with their failure modes named in chat before they land,
never inside a bulk package.

<!-- claim-verify off -->

## 1. Verify the uncommitted audit edits

The working tree holds 45 changed files (44 modified, 1 new) from this audit, uncommitted. The
C++ edits were not compiled, because there was no compile database under `build/`. Before
committing:

- [ ] Run `scripts/syntax-check.py` on `core/Api/API/PathPolicy.cpp`,
  `core/Devices/IO/Drivers/BluetoothLE.cpp`, `core/Devices/IO/Drivers/CANBus/SlcanBackend.cpp`,
  `core/Storage/Sessions/ReportData.cpp`, `core/Ui/UI/Widgets/FFTPlot.cpp`, `core/Core/Checksum.cpp`
  and `app/tests/tst_serial_can_backend.cpp`, then the pinned clang-format and `code-verify.py
  --check` on the same files.
- [ ] Build, then `ctest -R "tst_serial_can_backend|tst_checksums|tst_checksum_api"` (PROTO-03 adds
  `slcanRejectsANonHexPayload`) and `--benchmark-hotpath`. None of the edited files is on the
  hotpath.
- [ ] API-01 changes behaviour on a security surface (`PathPolicy.cpp`). `isPathAllowed()` now
  judges a `file:` URL by its `QUrl::toLocalFile()` path, the same conversion
  `OpcUaCertificateStore::localPath` applies, instead of resolving the URL text against the working
  directory. Failure modes: a `file:` URL inside an allowed root is still accepted; one outside is
  now refused with `PATH_NOT_ALLOWED`; a malformed `file:` URL whose local path is empty is refused;
  non-URL paths are unchanged. Run `pytest tests/security/test_path_policy_all_commands.py -v`
  against a running app, which includes the new `test_outside_file_urls_are_refused`.
- [ ] DSP-05: `pytest tests/scripts/test_report_stddev_sql.py` (new; passes on the edited SQL, fails
  on the old). The readings-table query now takes two bound session ids, and block-backed sessions
  are unchanged.
- [ ] PROTO-04: on a BLE device with an indicate-only characteristic, check that data arrives. A
  characteristic with both Notify and Indicate still gets the notification CCCD.
- [ ] Workflows (BS-10..13): a CI run on master, then a firmware publish dry run. The changes are
  top-level `permissions: contents: read`, `persist-credentials: false` on every checkout,
  `SERIAL_STUDIO_LICENSE_KEY` mapped explicitly instead of `secrets: inherit`, and
  `ARDUINO_MIRROR_TOKEN` scoped to the two steps that use it.
- [ ] Firmware (FW-03/04/09): the golden tests pass for Python, C and Arduino (C and Arduino host
  builds under ASan/UBSan). `SS_INPUT_BYTES` defaults to 72 instead of 48, which adds 24 bytes of
  RAM on AVR. Compile `examples/MPU6050/*.ino`, `MPU6050_Declared.ino` and
  `AcknowledgedCommands.ino` for an Uno (CI compiles only `Minimal`).
- [ ] Examples (FW-05/06/07): MPU6050 gyro values are now converted rad/s to deg/s (`RAD_TO_DEG`).
  The RC Plane Simulator sends attitude angles in columns 1-3; it used to send rates. Open the
  `.ssproj` and run the simulator once to confirm the gyroscope widget follows the attitude.
- [ ] Docs: run `documentation-verify.py`, `term-verify.py` and `claim-verify.py`. The help search
  index needs a rebuild for the edited `doc/help` pages (DOC-01..04, 06, 07, 10..12, 16; DSP-06;
  PROTO-09).

## 2. High

- [ ] **BS-01** (Build & supply, confidence high). Replace lib/mbedtls with the upstream
  mbedtls-3.6.8 release tree, keeping the repo's existing CMake integration in lib/CMakeLists.txt
  (the _ss_mbed_target -w loop) unchanged, then set lib/VERSIONS.json mbedtls version/ref to
  3.6.8/v3.6.8. Verify that lib/mbedtls/CMakeLists.txt reports VERSION 3.6.8 and that the OPC UA
  tests pass (pytest tests -m 'requires_opcua_sim' and ctest --test-dir build -R -i opcua).
  Mbed TLS 3.6 LTS support ends in March 2027, so also open a spec for the 4.x migration (the
  OPC UA security policies are the only consumer).
  Standard: OWASP ASVS v4 V14.2.1 (components up to date); OpenSSF Scorecard 'Vulnerabilities'; Mbed
  TLS 3.6 LTS security advisories (2026-11-16)

- [ ] **BS-03** (Build & supply, confidence medium). In lib/CMakeLists.txt update the expat
  FetchContent_Declare GIT_TAG (line 296) to the full commit SHA of tag R_2_11_0 with a '# R_2_11_0'
  comment, and add target_compile_options(expat PRIVATE -fno-strict-aliasing) for non-MSVC
  compilers. Configure a macOS or Windows build with USE_SYSTEM_EXPAT=OFF and confirm that the expat
  version printed by the mdflib test or a small XML_ExpatVersion() check is 2.11.0; run the MDF4
  export/import pytest markers (pytest tests -k mdf).
  Standard: OWASP ASVS v4 V14.2.1; CWE-125/CWE-190/CWE-400 (per OSV records); OpenSSF Scorecard
  'Vulnerabilities'

- [ ] **BS-04** (Build & supply, confidence high). Add a required `sha256` input to
  .github/actions/download-grpc/action.yml and pass it as GRPC_SHA256 to
  scripts/ci/download-grpc.sh, which must run `echo "${GRPC_SHA256} ${GRPC_ASSET}" | sha256sum -c -`
  (use `shasum -a 256 -c` on macOS) before tar. Then add GRPC_SHA256_LINUX_X64/ARM64/MACOS/WINDOWS
  env values in .github/workflows/ci.yml beside GRPC_VERSION and pass the right one at each
  download-grpc call site. Verify with actionlint and by running the script locally against a
  deliberately wrong hash, which must fail.
  Standard: SLSA v1.0 Build L2/L3 (verified dependencies); OpenSSF Scorecard 'Pinned-Dependencies';
  GitHub 'Security hardening for GitHub Actions' (untrusted inputs)

- [ ] **DOC-02** (Documentation, confidence high). In
  core/Pipeline/DataModel/Importers/ModbusMapImporter.cpp buildOutputGroup(), skip entries whose
  block.registerType is 2 (Coils) or 3 (Discrete Inputs). Report the skipped count in the import
  summary, and add a unit test in app/tests asserting that a CSV with a writable coil row produces
  no output widget. Run ctest -R Modbus and pytest tests/scripts/test_modbus_lua_parser.py. If a
  native coil write is preferred instead, extend decodeModbusWritePayload with a coil marker and
  route it to QModbusDataUnit::Coils in IO::Drivers::Modbus::write().
  Standard: Modbus Application Protocol Specification V1.1b3 §6.5 (FC05 Write Single Coil,
  0xFF00/0x0000) vs §6.6 (FC06 Write Single Register) ; IEC 82079-1:2019 §5.11

- [ ] **PROTO-01** (Protocols, confidence medium). In core/Devices/IO/Drivers/MQTT.cpp (and MQTT.h)
  and core/Storage/MQTT/BrokerOptions.cpp/.h, replace the QMap<QString,
  PeerVerifyMode/SslProtocol/ProtocolVersion> tables keyed by tr() labels with fixed-order lists.
  Keep the combo index as position in that fixed list, so index N always means the same enum
  regardless of language. Add a load-time migration that reads old indices through the
  English-sorted order (Auto Verify Peer, None, Query Peer, Verify Peer / Any Protocol, DTLS 1.2 or
  Later, Secure Protocols Only, TLS 1.2, TLS 1.3, TLS 1.3 or Later). Verify with a new QtTest that
  installs a de_DE QTranslator, round-trips setPeerVerifyMode(peerVerifyMode()) and asserts
  QSslSocket::AutoVerifyPeer survives, then run ctest -R mqtt and pytest
  tests/integration/test_mqtt_publisher_config.py.
  Standard: CWE-295 (Improper Certificate Validation); OWASP ASVS v4 V9.2.1; MQTT 3.1.1 sec 5.4.5 /
  MQTT 5.0 sec 5.4.5 (TLS recommended for authenticity)

- [ ] **TT-01** (Tests & tooling, confidence medium). In app/tests/tsan.supp, anchor the allocator
  suppressions (race_top:^free$, ^malloc$, ^calloc$, ^realloc$, ^operator new, ^operator delete) and
  change `race:QtPrivate::QCallableObject` to a race_top entry. Correct the comments that claim
  first-party races still report. Push and read the '🧫 Sanitizers (TSan, Pro)' job with TSAN_OPTIONS
  extended by :print_suppressions=1 (ci.yml:2522) to see which suppressions match. Add back only
  entries whose matched stacks are Qt-internal, and record each one's justification in the file.
  Standard: Clang ThreadSanitizer docs, Suppressions (race: matches any frame in the report stacks;
  race_top: top frame; patterns are substring-wildcarded); CWE-362

## 3. Medium

- [ ] **API-02** (**protected surface**, API security, confidence high). In
  app/src/API/Handlers/LicensingHandler.cpp getStatus(), replace the raw `license` value with a
  masked form (e.g. '****' + last 4) plus `hasLicense`, and remove or mask `customerEmail` and
  `machineId`; update tests/integration/test_licensing_tiers.py and add a tests/security case
  asserting the response never contains the configured key. Run `pytest
  tests/integration/test_licensing_tiers.py tests/security -k licens` against a live build (this
  file is decision-visible per CLAUDE.md; write a /ss-spec first).
  Standard: CWE-200, CWE-359; OWASP API Security Top 10 2023 API3 (excessive data exposure); OWASP
  ASVS 4.0.3 V8.3.1/V8.3.4

- [ ] **API-03** (**protected surface**, API security, confidence high). Write a /ss-spec for TLS on
  the external API: add an optional QSslServer path in core/Api/API/Server.cpp startListening() when
  externalConnections is on, and grpc::SslServerCredentials in app/src/API/GRPC/GRPCServer.cpp
  startServer(), reusing one generated certificate; update the setExternalConnections() dialog text
  to list both ports. Verify with tests/security (add a test that a non-TLS connection is refused in
  external mode) and `openssl s_client -connect host:7777`.
  Standard: CWE-319; OWASP ASVS 4.0.3 V9.1.1, V9.2.2; OWASP API Top 10 2023 API8

- [ ] **API-04** (**protected surface**, API security, confidence medium). Add a persisted
  API/RequireLocalToken setting to core/Api/API/Server.cpp and make acceptConnection() set
  state.authenticated=false for loopback peers when it is on (mirror the change in GRPCServer
  authorize()); expose it next to the token in the API settings UI and update
  tests/security/test_access_control.py with a case that a loopback client without the token is
  refused when the setting is on. ServerAuth is decision-visible: spec it first.
  Standard: CWE-306; OWASP ASVS 4.0.3 V1.4.1, V4.1.1; MCP Security Best Practices (local servers:
  authenticate, do not rely on localhost binding alone)

- [ ] **API-05** (**protected surface**, API security, confidence medium). Spec (decision-visible)
  and add a fourth ConsentGate in core/Api/API/Server/ServerAuth.cpp for an 'InstallsExtension'
  capability used by extensions.addRepository/extensions.install in
  core/Api/API/CommandCapabilities.cpp, with prompt text naming the repository URL; pass the
  requesting peer address into the detail string. Update ctest tst_command_capability_registry and
  tests/security/test_project_load_consent.py with a case that a script-change grant does not
  authorise extensions.install.
  Standard: CWE-451; OWASP ASVS 4.0.3 V4.1.3 (least privilege); MCP Security Best Practices
  (explicit, scoped user consent)

- [ ] **BS-02** (Build & supply, confidence high). In scripts/osv-scan.py change the finding key at
  line 393 to include the version detail (e.g. f"{path}::{kind}::{declared}->{latest}"), add an OSV
  leg calling https://api.osv.dev/v1/query with ecosystem 'GIT' and the tree's ref (falling back to
  'v'+version), and add an optional 'track' regex field read from lib/VERSIONS.json for filtering
  upstream tags (use /repos/{upstream}/tags when 'track' is set). Regenerate the baseline with
  `python3 scripts/osv-scan.py --accept` and add unit tests under scripts/tests/ (mock http_json)
  proving that a new 3.6.x tag and an OSV hit both produce blocking findings; run `pytest
  scripts/tests -k osv`.
  Standard: NIST SSDF RV.1.1 / PW.4.4; OpenSSF Scorecard 'Vulnerabilities'; SLSA v1.0 dependency
  tracking

- [ ] **BS-05** (Build & supply, confidence high). In scripts/ci/linux-create-appdir.sh add
  LINUXDEPLOY_SHA256 and LINUXDEPLOY_QT_SHA256 env inputs (passed from
  .github/actions/package-linux/action.yml like sharun-sha256) and `sha256sum -c` each AppImage
  before chmod. In .github/workflows/ci.yml change line 1805 to `dotnet tool install --global wix
  --version <current WiX 5/6 version>`, and in scripts/ci/linux-native-packages.sh pin `pip install
  pip==<version>`. Verify with actionlint and a Linux x64 CI run.
  Standard: OpenSSF Scorecard 'Pinned-Dependencies'; SLSA v1.0 Build L3

- [ ] **BS-06** (Build & supply, confidence high). In .github/workflows/ci.yml add a step after each
  package upload that runs actions/attest-build-provenance (pinned to a full commit SHA) with
  subject-path set to the produced artifacts, and add `attestations: write` and `id-token: write` to
  those jobs' permissions. In the upload job, generate `sha256sum artifacts/* > SHA256SUMS` and
  include SHA256SUMS in the release artifacts list. Verify with `gh attestation verify <file> -R
  Serial-Studio/Serial-Studio` on a continuous build. Windows Authenticode signing needs a
  certificate decision from the maintainer; leave a TODO in the build-windows job.
  Standard: SLSA v1.0 Build L2 (provenance); OpenSSF Scorecard 'Signed-Releases'; Microsoft
  Authenticode guidance

- [ ] **BS-07** (Build & supply, confidence high). In lib/libplctag/CMakeLists.txt set
  SS_LIBPLCTAG_GIT_TAG to the full 40-hex commit SHA of the chosen libplctag release (minimum
  v2.6.4, preferably latest 2.7.x) with a trailing '# vX.Y.Z' comment, and update
  SS_LIBPLCTAG_VERSION and the lib/VERSIONS.json libplctag version/ref. Reconfigure with
  SS_ENABLE_EIP=ON and run the EtherNet/IP tests (pytest tests -k eip and ctest -R -i plctag).
  Standard: OWASP ASVS v4 V14.2.1; CWE-125; CVE-2025-1399/CVE-2025-1400 (Nozomi advisories); OpenSSF
  Scorecard 'Pinned-Dependencies'

- [ ] **BS-08** (Build & supply, confidence medium). Replace lib/open62541/open62541.c/.h with the
  single-file distribution of the newest 1.5.x release (>=1.5.10, preferably one containing upstream
  commit ad6f0f2) and re-apply both patches documented in lib/open62541/PATCHES.md. Update
  lib/VERSIONS.json. Grep core/ for UA_RelativePath_parse to confirm client exposure, then run the
  OPC UA integration tests (pytest tests -m requires_opcua_sim).
  Standard: OWASP ASVS v4 V14.2.1; CWE-416 (CVE-2026-135472)

- [ ] **BS-09** (Build & supply, confidence high). In .github/workflows/ci.yml set
  QT_VERSION_LINUX/MACOS/WINDOWS to 6.11.3 (cache keys derive from these, so the Qt caches rebuild),
  and update any docs or scripts that hard-code 6.11.2 (`grep -rn 6.11.2 --include=*.md
  --include=*.yml --include=*.sh --include=*.ps1 .`). Verify with a full CI run, including the QML
  selftest and the hotpath benchmark gates.
  Standard: OWASP ASVS v4 V14.2.1; Qt release policy (6.11 series EOL)

- [ ] **DSP-01** (DSP numerics, confidence high). In core/Ui/UI/Widgets/FFTPlot.cpp
  computeBinSpectrum() and core/Ui/UI/Widgets/Waterfall.cpp computeSmoothedRow(), compute the 3-tap
  smoothing on linear power (keep the linear power array from simdPowerSpectrumDb's power stage, or
  10^(dB/10)), then convert to dB; make updateMarkerValues read an unsmoothed per-bin dB array. Add
  an app/tests ctest that feeds a bin-centred unit sine with FFTWindowRectangular, N=256, and
  asserts the marker peak is -6.02 dB +/- 0.1 (currently ~-68.7 dB); run ctest -R 'fft|waterfall'.
  Standard: IEEE 754 / standard spectral-estimation practice (Harris 1978): smoothing must be done
  on power, not on log-power; amplitude readouts must not depend on neighbour-bin leakage

- [ ] **DSP-02** (DSP numerics, confidence high). In core/Ui/UI/Widgets/FFTPlot.cpp and
  core/Ui/UI/Widgets/Waterfall.cpp, precompute windowSum = sum(m_window) whenever fillFftWindow runs
  and pass invNorm = 4.0f / (windowSum * windowSum) to DSP::simdPowerSpectrumDb (DC and Nyquist bins
  use 1/(windowSum^2)); then state in doc/help/Widget-Reference.md (FFT Plot section) that 0 dB = a
  sine spanning the full fftMin..fftMax range. Add a ctest asserting a bin-centred full-scale sine
  reads 0 +/- 0.1 dB for Hann, Blackman-Harris and flat-top; run ctest -R fft.
  Standard: Spectral amplitude scaling convention (Heinzel, Ruediger & Schilling 2002 'Spectrum and
  spectral density estimation by the DFT'; scipy.signal.periodogram scaling='spectrum'): one-sided
  doubling and coherent-gain (sum w / N) correction; ISO 80000-3 / IEC 60027-3 require a stated
  reference for a level in dB

- [ ] **DOC-05** (Documentation, confidence high). Add '### Alarms Commands (9)' (🟢) to
  doc/help/API-Reference.md and add the three project.declaration.* entries to the Project
  Management section. Take each one's params and description from app/rcc/api/api-schema.json and
  its safety tier from core/Api/API/CommandSafetyTable.cpp:32-40,369-371. Then set the summary to
  'GPL Build (297 commands)', add '- Alarms: 9 commands', set Project Management to 80 in both the
  summary and the section heading, and run a script that diffs schema names against `#### ` headings
  so the result is 0 missing.
  Standard: Internal consistency vs app/rcc/api/api-schema.json (generated, 467 commands)

- [ ] **FW-10** (Firmware, confidence high). Change put_num (firmware/c/serialstudio.c),
  SerialStudioT::num (firmware/arduino/src/SerialStudio.h) and _number
  (firmware/python/serialstudio/__init__.py) to a shared significant-digit JSON number format that
  does not use printf %f/%g, so it also works on AVR. Add a golden sketch declaring formatScale
  1.4901161193847656e-07 and plotMax 1e10, update firmware/tests/golden, and run the CI build lines
  plus python3 firmware/tests/check_golden.py.
  Standard: IEEE 754 / ISO 80000-1 (significant digits); Serial Studio ValueDecoder
  (raw*scale+offset)

- [ ] **FW-11** (Firmware, confidence high). In firmware/c/serialstudio.c and
  firmware/arduino/src/SerialStudio.h, add a running declaration byte count (stop opening items when
  it would exceed SS_MAX_LINE_BYTES), a per-control-group SS_MAX_CONTROLS cap, and a control-title
  check that mirrors DeclaredControls::validName. In firmware/python/serialstudio/__init__.py
  control(), raise ValueError on invalid titles. Add Python unit tests and golden cases, then run
  the CI build lines and python3 firmware/tests/check_golden.py.
  Standard: Serial Studio DeviceDeclaration.cpp readEnvelope (kMaxLineBytes=16384), filterControls
  (kMaxControls=64 per group, validName); CWE-1284

- [ ] **FW-12** (Firmware, confidence medium). Replace the snprintf("%.*f") in ss_channel_double
  (firmware/c/serialstudio.c) with a printf-free fixed-point formatter that honours places (0-9) and
  NaN/Inf. Keep the goldens byte-identical by checking that python3 firmware/tests/check_golden.py
  still passes with the CI-built c_golden.
  Standard: C11 7.21.6.1 %f vs newlib-nano/avr-libc reduced printf (needs -u _printf_float /
  -lprintf_flt); MISRA C:2012 Rule 21.6 (required, stdio)

- [ ] **PROTO-02** (Protocols, confidence high). In core/Devices/IO/Drivers/Network/NetworkHttp.cpp,
  where m_reply is created (around line 159), connect QNetworkReply::downloadProgress to a handler
  that calls m_reply->abort() and logs "HTTP response truncated" once bytesReceived >
  kHttpMaxResponseBytes. Make onHttpReplyFinished treat that abort as a truncation rather than a
  failure, still publishing at most the capped bytes it read. Verify with pytest
  tests/integration/test_network_ws_http.py plus a new case serving a 64 MiB chunked body that
  asserts the process RSS stays bounded and the source reports truncation.
  Standard: CWE-400 / CWE-770 (allocation without limits); OWASP ASVS v4 V12.1.1

- [ ] **TT-02** (Tests & tooling, confidence high). In tests/security/conftest.py
  WeaknessTracker.log_weakness and in the module-local AuthBypassTester/SecurityTester.log_weakness
  (tests/security/test_access_control.py:41, test_api_input_hardening.py:42), call pytest.fail for
  CRITICAL and HIGH unless (category, description-prefix) is in a module-level ACCEPTED_BY_DESIGN
  set; seed that set with the unauthenticated-localhost entries. Remove test_command_authorization
  from _FLAKY_TESTS in tests/conftest.py if it remains deterministic. Verify with `pytest
  tests/security -m 'not destructive' -v` against a running app: accepted weaknesses pass and any
  new CRITICAL fails.
  Standard: xUnit Test Patterns: Assertion-free test smell. pytest docs: a test passes unless it
  raises.

- [ ] **TT-05** (Tests & tooling, confidence high). Add app/tests/fuzz/fuzz_modbus_rtu.cpp and
  fuzz_can_reassembly.cpp, modelled on fuzz_s7_pdu.cpp: feed the bytes into the ModbusRtuCodec
  decode entry and the CanReassembly feed entry. Register them with ss_add_fuzz_target in
  app/tests/CMakeLists.txt, linking only the codec TU plus SerialStudio::Core, and check in 2-4
  seeds under app/tests/fuzz/corpus/<name>/ taken from the existing tst_ unit inputs. FrameReader is
  a hotpath file: write a spec first, since it needs a harness-only construction path. Verify with
  `ctest --test-dir <build> -R '^fuzz_' --output-on-failure` on an existing build.
  Standard: OpenSSF Concise Guide / OSS-Fuzz practice: every parser of untrusted bytes gets a fuzz
  target; the repo's own rule R14.3 'one entry point per parser of untrusted bytes'
  (app/tests/CMakeLists.txt:3620)

- [ ] **TT-07** (Tests & tooling, confidence high). In scripts/ci/download-grpc.sh, require a
  GRPC_SHA256 environment variable and verify the asset with `sha256sum -c` (fall back to `shasum -a
  256 -c` when sha256sum is absent) before the tar -xzf. In
  .github/actions/download-grpc/action.yml, add a required `sha256` input mapped to GRPC_SHA256, and
  pass the per-platform digests from each workflow call. This touches .github/workflows, an isolated
  surface under commit-shape.json, so commit it alone. Verify with `bash -n
  scripts/ci/download-grpc.sh` and one CI run per platform.
  Standard: GitHub Docs 'Security hardening for GitHub Actions' (verify third-party artifacts);
  OpenSSF SLSA v1.0 build L2 (verified dependencies); CWE-494 (download of code without integrity
  check)

## 4. Low

- [ ] **API-06** (API security, confidence high). In core/Api/API/Handlers/ProjectFileCommands.cpp
  fileSave(), compute the final path (append .ssproj case-insensitively as
  ProjectPersistence::apiSaveJsonFile does) and return ErrorCode::PathNotAllowed if
  !API::isPathAllowed(final, true) or QFileInfo(final).isSymLink(); add a tests/security case that
  creates <tmp>/x.ssproj -> /ss-policy.probe and asserts project.save {filePath:<tmp>/x} is refused
  and the target is untouched.
  Standard: CWE-59, CWE-367; OWASP ASVS 4.0.3 V12.3.1

- [ ] **API-07** (API security, confidence medium). In
  app/qml/Widgets/Dashboard/WebEngineSurface.qml set settings.localContentCanAccessFileUrls: false
  and localContentCanAccessRemoteUrls: false; in core/Ui/UI/Widgets/WebView.cpp setUrl() refuse
  non-http(s) schemes; in core/Pipeline/DataModel/Project/ProjectSealing.cpp stripLogic() remove
  Keys::WebViewUrl when stripping for a mirror (or gate load behind a click). Extend
  app/tests/tst_publisher_logic_strip.cpp to assert the key is gone and run that ctest.
  Standard: CWE-829, CWE-200; Qt WebEngine WebEngineSettings (localContentCanAccessFileUrls default
  true, localContentCanAccessRemoteUrls default false); OWASP ASVS 4.0.3 V14.5 / V5.3

- [ ] **API-08** (API security, confidence high). In core/Ui/ApiHandlers/ExtensionHandler.cpp
  addRepository(), when Misc::ExtensionCatalog::isLocalRepo(url.trimmed()) is true return
  CommandResponse::makeError(id, ErrorCode::PathNotAllowed, ...) unless
  API::isPathAllowed(url.trimmed(), false); add ('extensions.addRepository','url') coverage to
  tests/security/test_path_policy_all_commands.py and run it against a live build.
  Standard: CWE-22; OWASP ASVS 4.0.3 V12.3.1; repo contract PathPolicy.cpp:44-48 ('a new path-taking
  command cannot ship ungated')

- [ ] **API-09** (API security, confidence high). Add an 'openWorld' list to
  app/rcc/ai/command_safety.json (extensions.*, io.connect, influx.*, mqtt.*, io.network.*), extend
  scripts/generate-command-safety.py to emit it into core/Api/API/CommandSafetyTable.cpp hints, and
  set .open_world from it in core/Api/API/MCPHandler.cpp generateToolsFromRegistry(); regenerate (do
  not hand-edit the table) and verify with tests that tools/list marks extensions.install
  openWorldHint:true.
  Standard: MCP specification 2025-06-18, Tool annotations (openWorldHint); MCP Security Best
  Practices

- [ ] **API-10** (API security, confidence medium). Make core/Api/API/Server/ClientReception.cpp
  count MCP batch array length toward state.messageCount before dispatchMcp (e.g. a cheap top-level
  array count via QJsonDocument already parsed in MCP::isMCPMessage), disconnecting when the window
  overflows; add tests/security/test_resource_exhaustion.py case sending 2 batches of 256 tools/call
  ping-equivalents and expecting a rate-limit error.
  Standard: CWE-770; OWASP API Security Top 10 2023 API4 (unrestricted resource consumption)

- [ ] **API-11** (**protected surface**, API security, confidence high). Move API/AuthToken storage
  in core/Api/API/Server/ServerAuth.cpp to the OS keychain abstraction used by core/Ui/AI/KeyVault
  (or a shared core equivalent), migrating an existing plaintext value once and deleting it; verify
  with the auth tests in tests/security/test_access_control.py (decision-visible file: spec first).
  Standard: CWE-312, CWE-256; OWASP ASVS 4.0.3 V2.10.4, V6.4.1

- [ ] **BS-14** (Build & supply, confidence high). Create .github/dependabot.yml (version: 2) with
  an updates entry for package-ecosystem 'github-actions', directory '/', weekly schedule and a
  single group, plus an entry for 'pip' with directory '/tests'. Create SECURITY.md describing
  supported versions and GitHub private vulnerability reporting, and .github/CODEOWNERS assigning
  the maintainer to /.github/, /cmake/, /lib/ and /scripts/ci/. Add the SPDX header REUSE expects
  (or a REUSE.toml annotation) and verify with `reuse lint` and `python3
  scripts/documentation-verify.py --quiet`.
  Standard: OpenSSF Scorecard 'Dependency-Update-Tool', 'Security-Policy', 'Code-Review'
  (CODEOWNERS)

- [ ] **BS-15** (Build & supply, confidence high). Maintainer decision needed (licensing/signing
  area): in CMakeLists.txt replace the three `set(... CACHE STRING ...)` credential definitions with
  plain variables read from $ENV (keeping -D override support via an `if(DEFINED CACHE{...})` read
  followed by `unset(... CACHE)`), and move ARCGIS_API_KEY from add_definitions to a
  configure_file-generated private header included only by the map widget. Verify that a commercial
  configure still validates the key and that `grep -c LICENSE_KEY build/CMakeCache.txt` returns 0.
  Standard: CWE-312 (cleartext storage of sensitive information); CWE-214 (sensitive info in process
  arguments); OWASP ASVS v4 V2.10.4 / V6.4.1

- [ ] **BS-16** (Build & supply, confidence medium). In cmake/Hardening.cmake, inside the non-MSVC
  ENABLE_HARDENING block, add `include(CheckPIESupported)` + `check_pie_supported()` +
  `set(CMAKE_POSITION_INDEPENDENT_CODE ON)`, and add, each guarded by
  check_cxx_compiler_flag/check_linker_flag, -Wformat=2, -fstrict-flex-arrays=3,
  -fno-delete-null-pointer-checks, -fno-strict-overflow, plus link flags
  -Wl,--as-needed,--no-copy-dt-needed-entries (Linux only). Add -fno-strict-aliasing to the lib/ C
  targets in lib/CMakeLists.txt. Verify with a Release configure (`cmake -B build
  -DENABLE_HARDENING=ON -DCMAKE_BUILD_TYPE=Release`), check build/compile_commands.json for the
  flags, run `checksec --file build/app/serial-studio*` (PIE, Full RELRO, Canary, FORTIFY), and
  confirm that the hotpath benchmark gate still passes.
  Standard: OpenSSF Compiler Options Hardening Guide for C and C++ (2024/2025 edition)

- [ ] **BS-17** (Build & supply, confidence high). Split the disabled step at
  .github/workflows/ci.yml:1829 into three steps (msiexec /i with /l*v log and a timeout-minutes of
  5; the installed exe --headless --selftest-suite qml with output redirected; msiexec /x), remove
  `if: false`, and upload install.log and the selftest output on failure. Validate with actionlint
  and one windows-latest run.
  Standard: SLSA v1.0 (build integrity of published artifacts); actionlint [if-cond]

- [ ] **BS-18** (Build & supply, confidence medium). In .github/workflows/ci.yml replace `runs-on:
  macos-latest` (3x), `windows-latest` and `ubuntu-latest` with explicit labels matching the images
  currently in use (check a recent run's 'Set up job' log for the image version), and update the
  test-suite caller `runner:` inputs (macos-latest, windows-latest) to the same labels. Validate
  with actionlint and a full CI run.
  Standard: SLSA v1.0 Build L3 (consistent build environment); OpenSSF Scorecard
  'Pinned-Dependencies' (runner images)

- [ ] **BS-19** (Build & supply, confidence medium). Update lib/KissFFT to upstream 131.2.0 (or
  cherry-pick the overflow checks from upstream commits 1b08316 and 8a8e66e into
  kiss_fft.c/kiss_fftndr.c) and update lib/VERSIONS.json. Run the app unit test tst_real_fft (ctest
  -R real_fft). When madler/zlib tags a release containing df84af2, move the lib/CMakeLists.txt:197
  GIT_TAG to that commit SHA.
  Standard: OWASP ASVS v4 V14.2.1; CWE-787 (CVE-2026-85091); CWE-190 (CVE-2025-34297,
  CVE-2026-41445)

- [ ] **BS-20** (Build & supply, confidence low). After publishing OpenSSL-Builder 4.0.3+ assets,
  update lib/OpenSSL/CMakeLists.txt VERSION and all ASSET_SHA256 values (sha256 of each downloaded
  zip) plus lib/VERSIONS.json, then run a Windows ENABLE_GRPC=OFF configure to confirm that the hash
  check passes. Separately, add a gRPC entry (version, BoringSSL commit, asset sha256s) to
  lib/VERSIONS.json so scripts/osv-scan.py can track it.
  Standard: OWASP ASVS v4 V14.2.1; OpenSSL security policy (4.0 branch)

- [ ] **DSP-03** (DSP numerics, confidence high). In core/Ui/UI/Widgets/FFTWindow.h
  fftWindowValue(), change `const float d = static_cast<float>(N - 1);` to use N (periodic/DFT-even
  form) and update the @brief to say 'periodic (DFT-even)'; add app/tests/tst_fft_window.cpp
  (register in app/tests/CMakeLists.txt) comparing fillFftWindow against reference values from
  scipy.signal.windows.<name>(N, sym=False) for N=8 and 256 with tolerance 1e-6; run ctest -R
  fft_window.
  Standard: Harris 1978 'On the use of windows for harmonic analysis with the DFT' (DFT-even /
  periodic windows for spectral analysis); scipy.signal.get_window default fftbins=True

- [ ] **DSP-07** (**hotpath kernel**, DSP numerics, confidence medium). In core/Core/DSPSimd.h
  SimdDetail::windowedRealSpan scalar tail and the SimdSse4/SimdNeon/SimdAvx2 windowedRealSpan
  lanes, treat a scaled value with |v| > FLT_MAX like a non-finite sample (0.0f), keeping
  lane/scalar bit-exactness; add a case to tst_dsp_kernels windowedRealSpan_data with raw=1e39
  expecting 0. In core/Ui/UI/Widgets/Waterfall.cpp paintRowInto, clamp v to [0,1] in float
  (std::clamp after a NaN->0 check) before static_cast<int>. Run ctest -R 'dsp_kernels|waterfall'.
  Standard: CERT C FLP34-C (floating-point conversions within range of the new type), CWE-681; C++20
  [conv.double]/[conv.fpint] (out-of-range conversion is UB); IEEE 754 Inf/NaN propagation

- [ ] **DSP-08** (DSP numerics, confidence medium). In core/Ui/UI/Widgets/AudioExport.cpp
  AudioExportWorker (the loop at ~line 226), map !std::isfinite(item.value) to 0.0f before scaling
  and peak tracking; in the write path close the session (or start a numbered continuation file)
  when bytesOnDisk + buffer.size() would exceed 0xFFFFFFFFLL - kRiffChunkOverhead. Add a unit test
  that feeds NaN/Inf items and asserts the finalized WAV has finite samples and a valid header; run
  ctest -R audio.
  Standard: Microsoft RIFF/WAVE (32-bit chunk sizes, 4 GiB limit) / EBU Tech 3306 RF64; CERT C
  INT31-C (narrowing conversion); IEEE 754 NaN/Inf

- [ ] **DSP-09** (DSP numerics, confidence high). In core/Ui/Misc/Problems/ProjectCheckers.cpp
  checkFftRange(), only flag the case that actually fails at runtime (fftMin == fftMax != 0 AND
  plotMin == plotMax, i.e. no usable input scaling) and reword the text to 'FFT input range ...';
  leave app/translations untouched (regenerated by the release flow). Run the ProblemCenter ctest
  (ctest -R problem) and pytest tests/scripts/test_problem_center_static.py.
  Standard: Doc/code consistency

- [ ] **DOC-13** (Documentation, confidence high). Add a '## Keyboard shortcuts' section to
  doc/help/Toolbar-Reference.md listing every `shortcut` from
  app/rcc/commands/{app,dashboard,projecteditor}.json with its command title. Use macOS Cmd
  equivalents and Qt StandardKey meanings. Run python3 scripts/documentation-verify.py
  doc/help/Toolbar-Reference.md.
  Standard: Internal consistency vs app/rcc/commands/app.json

- [ ] **DOC-14** (Documentation, confidence medium). In AGENTS.md:165 change '360+ commands' to
  '460+ commands' (count from python3 -c "import
  json;print(len(json.load(open('app/rcc/api/api-schema.json'))))"), then run python3
  scripts/documentation-verify.py AGENTS.md.
  Standard: Internal consistency vs app/rcc/api/api-schema.json (467)

- [ ] **FW-13** (Firmware, confidence high). In pack_value (firmware/c/serialstudio.c) and pack
  (firmware/arduino/src/SerialStudio.h), clamp v to [min,max] of the field type (NaN -> 0) before
  the integer cast. Add a mpu6050_bin-style golden with NaN, +/-1e30 and 40000-into-i16 values, and
  run check_golden.py with UBSan-built host drivers.
  Standard: CERT C FLP34-C; C11 6.3.1.4p1; CWE-681

- [ ] **FW-14** (Firmware, confidence high). In firmware/arduino/src/SerialStudio.h setBinary,
  ignore the call when startLen < 1 (matching C ss_set_binary). In firmware/README.md binary row,
  add that the start should be >= 2 bytes and that frames are shown one frame late. Run the CI
  Arduino host build and check_golden.py.
  Standard: Serial Studio FrameReader::readStartDelimitedFrames (frames end at the next start
  sequence); IEC 61158 / HDLC-style framing practice

- [ ] **FW-15** (Firmware, confidence medium). Switch examples/HexadecimalADC/HexadecimalADC.ssproj
  to FixedLength detection (frameDetection 4, 10-byte frames, header C0, CRC-16-CCITT) using the
  Project Editor so all keys are written consistently. Confirm on hardware or with a serial loopback
  script that each poll updates the dashboard immediately, and update the README.
  Standard: Serial Studio FrameReader::readStartDelimitedFrames (needs the next start to close a
  frame)

- [ ] **FW-16** (Firmware, confidence medium). In examples/TinyGPS/TinyGPS.ino and
  TinyGPS_Declared/TinyGPS_Declared.ino, keep rawLatitude/rawLongitude as long and print them as
  sign + abs/1000000 + "." + zero-padded abs%1000000 (for the Declared sketch, pass the value as
  text or as a double built on non-AVR targets). Compile with arduino-cli for arduino:avr:uno.
  Standard: IEEE 754 binary32 (24-bit significand)

- [ ] **FW-17** (Firmware, confidence high). Decide the normative reply behaviour, align
  firmware/python/serialstudio/__init__.py (_REPLY_BYTES=23, no reply without a handler) or the
  C/Arduino variants, add a tokened-command golden sketch with a 30-char message, and run
  check_golden.py plus python3 -m unittest discover firmware/python/tests.
  Standard: firmware/README.md (one wire format across three variants)

- [ ] **PROTO-05** (Protocols, confidence medium). In core/Protocols/FileTransfer/ZMODEM.cpp/.h,
  store the receiver capability flags from the ZRINIT argument in parseReceivedHeader. Add
  buildBinHeader (ZBIN, CRC-16/XMODEM high byte first) and a CRC-16 subpacket path, used when
  CANFC32 (0x20) is clear. Cap the chunk at min(blockSize, 1024, receiver buffer if non-zero).
  Extend app/tests/tst_zmodem.cpp with a ZRINIT arg=0 case that asserts a ZBIN (0x41) header and
  2-byte CRC subpacket, then run `ctest -R zmodem`.
  Standard: Forsberg, 'The ZMODEM Inter Application File Transfer Protocol' (1988): ZRINIT ZF0 flags
  CANFC32/CANOVIO/CANFDX and ZP0-ZP1 receive buffer size; data subpackets up to 1024 bytes

- [ ] **PROTO-06** (Protocols, confidence medium). In core/Devices/IO/Drivers/BluetoothLE.cpp
  write() and writeCharacteristic(), compute `const int limit = m_controller ? m_controller->mtu() -
  3 : 20;` and fall back to QLowEnergyService::WriteWithResponse when data.size() > limit (or chunk
  the payload). Verify against a peripheral with a 23-byte MTU that a 64-byte console write arrives
  intact.
  Standard: Bluetooth Core Specification v5.4 Vol 3 Part F sec 3.4.5.3 (ATT_WRITE_CMD value length
  <= ATT_MTU-3, no response/error)

- [ ] **PROTO-07** (Protocols, confidence medium). In
  core/Devices/IO/Drivers/CANBus/GsUsbCanBackend.cpp writeFrame (around line 653), build host.flags
  as kFrameFlagFd | (frame.hasBitrateSwitch() ? kFrameFlagBrs : 0). Check whether the CANBus.cpp
  send path sets setBitrateSwitch(true) by default, so current behaviour is preserved for users who
  expect BRS. Verify on a CANable 2.0 with candleLight FD firmware with `candump -td can0` on a
  second adapter, confirming the BRS flag follows the frame.
  Standard: ISO 11898-1:2015 sec 10.4.2 (BRS bit selected per frame); SocketCAN canfd_frame
  CANFD_BRS

- [ ] **PROTO-08** (Protocols, confidence high). Add `if (static_cast<int>(start) + count > 0x10000)
  return false;` to ModbusRegisterGroups::add and the same check (address + register_count > 0x10000
  returns std::nullopt) to decodeModbusWritePayload, in core/Devices/IO/Drivers/Modbus/. Add rows to
  app/tests/tst_modbus_generation.cpp (or a new tst_modbus_payload) for start=0xFFFF count=2 and run
  `ctest -R modbus`.
  Standard: Modbus Application Protocol V1.1b3 sec 6.1-6.4 and 6.12 (Starting Address + Quantity
  must stay within 0x0000-0xFFFF, else exception 02)

- [ ] **TT-04** (Tests & tooling, confidence high). In
  tests/security/test_unknown_input_hardening.py, make the three tests check an outcome. In
  test_null_byte_path_truncation, catch only APIError per probe, then assert
  security_client.command('project.getStatus') has no filePath containing 'passwd' or 'shadow' and
  that api.getCommands returns a dict. In test_reflected_payload_in_title, assert returned_title ==
  payload or that it is a documented sanitised form. In test_partial_json_then_valid, narrow the
  outer except to socket.timeout and assert a response arrived. Run `pytest
  tests/security/test_unknown_input_hardening.py -k 'null_byte or reflected_payload or partial_json'
  -v` against a running app.
  Standard: xUnit Test Patterns: Assertion-free test; OWASP ASVS v4 V12.3 (file path handling must
  be verified, not just exercised)

- [ ] **TT-06** (Tests & tooling, confidence high). Check doc/claude/TODO.md for an entry naming
  tst_dbc_importer and tst_proto_importer as blocked on the SessionContext test-double seam
  (M2-T16), and add one if it is missing. Then check whether ProtoLexer.cpp/ProtoParser.cpp can link
  without SessionContext. If so, register a reduced tst_proto_parser covering only the lexer and
  parser. Verify with `ctest --test-dir <build> -R proto --output-on-failure`.
  Standard: Test-suite hygiene: committed tests must run or be tracked as skipped (no silent dead
  tests)

- [ ] **TT-09** (Tests & tooling, confidence medium). In scripts/install-qt.sh and
  scripts/install-qt.ps1, stop passing --pw on argv. Check the Qt online installer CLI docs for the
  supported non-argv credential mechanism (qtaccount.ini under the user's Qt config dir, or a JWT
  token environment variable), write it with umask 077 inside a trap-cleaned temp HOME, and drop
  --email/--pw. Verify with `bash -n scripts/install-qt.sh`, and run the setup-qt action once in CI.
  Standard: CWE-214 (invocation of process using visible sensitive information); GitHub 'Security
  hardening for GitHub Actions' (secret masking covers logs, not the process table)

## 5. Information (decide, document or close)

- [ ] **API-12** (API security, confidence medium). In core/Ui/AI/Conversation/HelpFetcher.cpp
  urlAllowed(), additionally require the path to start with /Serial-Studio/ for github hosts; update
  the HelpFetcher unit test (app/tests, grep urlAllowed) with a case that
  https://raw.githubusercontent.com/attacker/x/main/a.md is refused, and run that ctest.
  Standard: OWASP Top 10 for LLM Applications 2025 LLM01 (prompt injection); MCP Security Best
  Practices (tool poisoning)

- [ ] **API-13** (API security, confidence medium). In core/Api/API/ProcessLauncher.cpp
  resolveExecutable(), replace the QFileInfo::exists(name) shortcut with
  `QFileInfo(name).isAbsolute() && QFileInfo::exists(name)`; check ctest tst_launch_consent still
  passes and add a case that a relative name present in the CWD resolves via PATH instead.
  Standard: CWE-427

- [ ] **BS-21** (Build & supply, confidence high). In .github/actions/setup-qt/action.yml change the
  cache-extra-path default to '' and update its description to state that credential files must
  never be cached. Check `qt-online-installer --help` on a runner for an environment-variable or JWT
  login, and if one exists switch scripts/install-qt.sh and scripts/install-qt.ps1 to it instead of
  `--pw`. Validate with actionlint and one cache-miss run (bump the cache key).
  Standard: GitHub Actions cache scoping (caches restorable by PR runs from the default branch)

- [ ] **DSP-10** (DSP numerics, confidence high). In doc/help/Widget-Reference.md, extend the
  `fftWindow` table row to say 6 = Nuttall (continuous first derivative, a0=0.355768) and 7 =
  Blackman-Nuttall (minimum 4-term, equals scipy 'nuttall'); keep ASCII; run python3
  scripts/documentation-verify.py --no-report doc/help/Widget-Reference.md.
  Standard: scipy.signal.windows (1.17.1) / Nuttall 1981 / Harris 1978

- [ ] **DSP-11** (DSP numerics, confidence high). Optional: in core/Ui/UI/Widgets/FFTPlot.cpp
  updateData(), skip computeBinSpectrum until data.size() >= m_size (show the floor) so
  partially-filled frames are not drawn with a truncated window; verify by connecting a sine source
  and confirming no transient broadband skirt in the first N samples.
  Standard: DFT one-sided spectrum definition (bins 0..N/2 inclusive)

- [ ] **DSP-12** (DSP numerics, confidence medium). Create app/tests/tst_fft_window.cpp (register in
  app/tests/CMakeLists.txt like tst_real_fft) with hard-coded reference coefficients from
  scipy.signal.windows for N=8 for all 15 SerialStudio::FFTWindow values (tolerance 1e-6), plus a
  level test: window a bin-centred unit sine, run kiss_fftr, apply the FFTPlot normalisation, and
  assert the expected peak dB. Run ctest -R fft_window.
  Standard: Verification practice: reference-vector tests against an independent implementation

- [ ] **DOC-15** (Documentation, confidence medium). Check Qt 6.11's supported-platforms page for
  the minimum Windows 10 build. If it is 1809, change doc/help/Communication-Protocols.md:72 to
  '1809' and align doc/help/FAQ.md:55.
  Standard: Qt 6 supported platforms (Windows 10 1809 or later)

- [ ] **FW-18** (Firmware, confidence high). In firmware/README.md (binary row) and
  examples/HexadecimalADC/README.md, add the reveng catalogue names and check values
  (CRC-16/IBM-3740 0x29B1; CRC-16/XMODEM 0x31C3). Documentation only; no tests needed.
  Standard: reveng CRC catalogue: CRC-16/IBM-3740 check=0x29B1; CRC-16/XMODEM check=0x31C3

- [ ] **PROTO-10** (Protocols, confidence high). In core/Devices/IO/Drivers/Modbus.cpp onReadReady,
  when reply->error() == QModbusDevice::ProtocolError, log `tr("Modbus exception %1 on group %2")`
  with reply->rawResult().exceptionCode() through logDriverError, rate-limited per group. Keep the
  placeholder frame so the generated parser's frame-counting cursor stays aligned. Verify with a
  pymodbus server returning exception 02 and ctest -R modbus.
  Standard: Modbus Application Protocol V1.1b3 sec 7 (exception codes 01-0B)

- [ ] **TT-13** (Tests & tooling, confidence high). In examples/OPC UA PLC
  Simulator/opcua_plc_simulator.py, write private keys via os.open(path, O_WRONLY|O_CREAT|O_TRUNC,
  0o600) instead of Path.write_bytes (line 478 and the ensure_server_certificate path). Consider
  defaulting --cert/--key to a platform cache dir. Verify with `python opcua_plc_simulator.py
  --help` and one secure run, then confirm `stat -f %Sp server_key.pem` shows -rw-------.
  Standard: CWE-798/CWE-321 (hard-coded keys) - assessed, not present; CWE-276 (default
  permissions); RFC 5280 §4.2.1.9 (basicConstraints)

- [ ] **TT-14** (Tests & tooling, confidence high). In .github/workflows/ci.yml, in the '🧬 Replay
  fuzz corpora' step, replace --no-tests=ignore with --no-tests=error and update the comment above
  it. Commit it alone (.github/workflows is an isolated surface in scripts/commit-shape.json).
  Verify that the sanitize job still passes on the next CI run.
  Standard: GitHub Actions hardening: a gate must fail closed when its selection is empty

## 6. Resolved in the working tree (for the record; delete with the commit)

- **DOC-01** (high): The help says Listen-Only means 'receive frames without acknowledging or
  transmitting'. In code the flag is passed as a private QCanBusDevice::UserKey that only the gs_usb
  backend reads. slcan always opens with 'O\r' (normal mode; listen-only would be 'L\r'). …
- **FW-01** (high): The frame buffer is a fixed 128 bytes, but -n is only checked against < 1.
  snprintf return values are summed into offset unchecked, so for 26 or more waveforms
  "sizeof(buffer) - offset" wraps and snprintf writes past the stack buffer. scanf("%s") into …
- **API-01** (medium): isPathAllowed() judges the parameter text. A file: URL is not absolute for
  QFileInfo, so it is resolved under the process CWD ('<cwd>/file:/target') and passes whenever the
  app was started from inside an allowlist root (terminal/headless/--api-external …
- **BS-10** (medium): In publish-firmware, actions/checkout persisted the repository GITHUB_TOKEN as
  `http.https://github.com/.extraheader` in the workspace .git/config. The state step then runs `git
  -c http.extraheader=... ls-remote https://github.com/${ARDUINO_MIRROR_REPO}.git` …
- **BS-11** (medium): All four integration-test callers use `secrets: inherit`, which hands every
  repository secret to test-suite.yml: GPG_PRIVATE_KEY/PASSPHRASE, QT_USERNAME/PASSWORD,
  ICON_ART_DEPLOY_KEY, ARDUINO_MIRROR_TOKEN, ARCGIS_API_KEY and others. The suite only uses …
- **DSP-04** (medium): The linear-axis upper bound is `m_samplingRate / 2` with m_samplingRate an
  int, so odd sampling rates truncate the Nyquist limit and fs = 1 Hz yields a degenerate [0, 0]
  axis. The marker editor (EditorForms.cpp:1087) and API …
- **DSP-05** (medium): Session-report stddev was computed as sqrt(max(0, AVG(x*x) - AVG(x)^2)). When
  |mean| >> stddev the two terms agree to all 53 bits and the difference is rounding noise, so the
  report prints 0 (or garbage) for typical engineering signals such as barometric …
- **DOC-03** (medium): The docs said the 3D Plot uses a 'custom QPainter-based 3D pipeline. No GPU
  or OpenGL driver required' and 'renders on the CPU'. The code says otherwise. Plot3D is a
  QQuickItem whose updatePaintNode builds QSGGeometryNodes with a custom material and vendored …
- **DOC-04** (medium): The FAQ said Linux is 'x64 via AppImage or Flatpak' and that Raspberry
  Pi/ARM64 needs 'Ubuntu 24.04+ or equivalent'. Linux-Installation.md and CI show x64 and ARM64
  AppImage/DEB/RPM with bundled glibc, smoke-tested on Debian 10 and RHEL/Rocky 8 (shipped since …
- **DOC-06** (medium): The README's required-module list omitted QtNetwork, QtWebSockets (a
  separately installed Qt add-on), QtDBus on Linux, and QtWebEngine. WebEngine is required by the
  default configure because WITH_WEBENGINE defaults to ON. CI itself passes -DWITH_WEBENGINE=OFF …
- **DOC-07** (medium): Drivers-Modbus.md explained the write payload format but carried no caution
  that output controls, actions and control scripts write holding registers on a live slave
  immediately (setpoints, run commands). It also did not say the driver has no coil write. …
- **FW-02** (medium): When sendto fails, the code closes the socket (and calls WSACleanup on
  Windows) but stays in while(1), so every later iteration calls sendto on a closed …
- **FW-03** (medium): The C and Arduino variants cut strings at SS_MAX_STRING_BYTES (64) bytes, not
  at a character boundary. A multibyte UTF-8 character that straddles byte 64 (for example a name
  ending in "°C" or "m/s²") leaves a lone lead byte in the declaration JSON, and the …
- **FW-04** (medium): SS_INPUT_BYTES defaults to 48, so at most 47 bytes of a command line fit. The
  app sends "#ss!" + a name of up to 32 bytes + "=" + a JS-formatted value + "@" + a token of up to
  5 digits. An over-long line sets the over flag and is dropped without a reply, so a …
- **FW-05** (medium): Adafruit_MPU6050::getEvent fills gyro.x/y/z as gyroX * SENSORS_DPS_TO_RADS
  (rad/s). Both sketches send these values labelled deg/s (comments, .ssproj units, README:44), so
  readings are 57.3x too small. The README-recommended Integrate Rate to Angle transform …
- **FW-06** (medium): The simulator tracks absolute pitch, roll and heading but sends body rates
  gx/gy/gz (deg/s) as columns 1-3. Those columns feed a Gyroscope (attitude) group that treats its
  inputs as angles, wrapped and …
- **TT-03** (medium): Each test wraps its only assert in `try: ... except Exception: pass`.
  AssertionError is an Exception, so a wrong result is swallowed. A ConnectionError from a crashed
  server is swallowed too. Four tests (seven parametrised cases) therefore cannot fail. …
- **BS-12** (low): 18 of 19 actions/checkout uses keep the default persist-credentials: true, which
  leaves GITHUB_TOKEN in .git/config for every later step. That includes third-party actions,
  pip-installed packages and the built binary under test, and in the upload job it is a …
- **BS-13** (low): ci.yml, docs.yml and test-suite.yml had no top-level `permissions:`. Every
  existing job sets job-level permissions, but any new job would silently get the repository default
  token scope. Separately, publish-firmware put ARDUINO_MIRROR_TOKEN in job-level env, …
- **DSP-06** (low): The help says fftMin/fftMax set the 'FFT frequency axis minimum/maximum'. The
  code uses them to map the input signal onto [-1, 1] (centre/half-range), falls back to
  plotMin/plotMax when equal, and swaps inverted values; the editor labels them 'Minimum/Maximum …
- **DOC-08** (low): Each findings.md entry was checked against the code. (1) [api] startDemo is
  still true, but the line ref moved (proto-fields.json:2481→3127) and the .ts half is already fixed
  (no DemoLauncher in app/translations/ts). (2) [packaging] is stale: …
- **DOC-09** (low): PROJECT_NUMBER is 'v4.0.1' while the project is 4.2.3. INPUT scans only app/src
  (30 headers) and README.md. Since the spec-0076 move, most first-party code lives in core/ (695
  headers), so the generated API docs omit about 96% of the …
- **DOC-10** (low): CONTRIBUTING told contributors to enable 'Settings > Miscellaneous > Enable API
  Server'. The setting is under Preferences > General > API & …
- **DOC-11** (low): README said Use-Cases covers 'ten fields' and DISCOVER said '18 fields'.
  Use-Cases.md is organised by connection type (9 H2 sections plus a 13-row at-a-glance table), so
  neither count is …
- **DOC-12** (low): Sweep/Trigger mode is Pro-gated (Cpp_CommercialBuild plus licence or trial) and
  Plots.md documents it as Pro. The 'full feature matrix' in Pro-vs-Free.md did not list …
- **FW-07** (low): With z up (az = +g cos(pitch)cos(roll)) and pitch positive nose-up, the gravity
  reaction on body x is +g sin(pitch). The code uses -g sin(pitch), so a steady climb reads negative
  ax. ay and az are consistent with that …
- **FW-08** (low): blinkUntil = millis() + kBlinkMs is compared with millis() < blinkUntil. Within
  200 ms of the 49.7-day millis() wrap the sum wraps and the BLINK acknowledgement shows no blink.
  Since this is a reference sketch, the pattern gets …
- **FW-09** (low): SS_INPUT_BYTES, SS_OUTPUT_BYTES and SS_MAX_FIELDS can be overridden by the user,
  but the counters behind them (in_len, out_len, fcount, m_len) are uint8_t. A value above 255 makes
  the counter wrap: the bounds checks never fire, and bytes or fields are …
- **PROTO-03** (low): The SLCAN token decoder checks that the payload has 2*DLC characters, then
  decodes it with QByteArray::fromHex. That function silently skips non-hex characters, so a
  corrupted token (serial noise) is published as a valid CAN frame with wrong bytes or a …
- **PROTO-04** (low): On selecting a characteristic, the driver always writes 0x0001 (enable
  notification) to the CCCD. For a characteristic that supports only Indicate, the server never
  sends data, or rejects the write, so the source stays silent with no …
- **TT-08** (low): `curl -L` without `-f` exits 0 on an HTTP 4xx/5xx and writes the error page to
  the installer path. Because of the `[ ! -f ... ]` cache guard (lines 91 and 121), every later run
  reuses the HTML page as the installer until the cache is cleared. That path is …
- **TT-10** (low): Five test modules draw from the global `random` module, and none of them seed it
  or print a seed (0 seed calls). A crash found by test_fuzzy's chaos loop or
  test_protocol_fuzzing's random-bytes case therefore cannot be …
- **TT-11** (low): The API client computes every timeout deadline from time.time(), the wall clock.
  An NTP step or a DST/VM clock jump during a run makes commands time out early, or wait far past
  the deadline. The other test helpers already use monotonic time (18 time.monotonic …
- **TT-12** (low): The module reads REPO/.claude/hooks/claim-check.py at import time and has no
  override. In any checkout without .claude/ (a sparse export, a source tarball, or a sandboxed
  copy), `pytest scripts/tests` stops at collection with exit 2 and none of the other ~540 …
- **DOC-16** (info): The only unit-style violation found by the lint across 97 in-scope Markdown
  files: …
- **PROTO-09** (info): All 12 checksum implementations in core are mathematically correct: 9 in
  Checksum.cpp, CRC-16/CRC-32 in Protocols/FileTransfer/CRC.h, RTCM CRC-24Q, plus the UBX, SiRF and
  NMEA checksums read by code. The generic registry names do not match the catalogue: …

<!-- claim-verify on -->
