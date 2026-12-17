---
spec: 0131-parser-fuzz-targets
title: Parser Fuzz Targets and a Parser-Only Build
status: done         # closed 2026-12-17, open checks in spec 0136
created: 2026-12-07
author: Alex Spataru
---

# Spec 0131 — Parser Fuzz Targets and a Parser-Only Build

> **Closed 2026-12-17.** The work is on master, but AC2, AC3, AC4, AC5, AC6, AC7 were never fully
> confirmed. They move to the non-blocking list of [spec 0136](../0136-release-4-3-0/spec.md).

> **Step 1 of 2 — what, why, and the design.** Everything above **Design** is readable without
> the codebase: no file paths, no class names, no signal wiring. Gate: do not start
> `/ss-implement` until a human marks this `approved`. It is the only gate.

## Problem / Motivation

Every byte a device sends passes through four parsers before anything else sees it: the frame
extractor that cuts a stream into frames, the Built-In parser templates, the Quick Plot line
parser, and the reader that turns a project file into a data model. None of the four has a fuzz
target. The fuzz tier that exists (eleven targets, added for the industrial protocol codecs, the
API server and the file players) covers the edges of the product and leaves the middle untested
against hostile input. The open audit item for this gap says the frame extractor "needs a spec
first".

Two more facts make the gap wider than it looks. CI replays the checked-in seeds through each
target and never runs a fuzzer, so the tier catches a regression of a known crash and cannot find
a new one. And the tier can only be built by configuring the whole application, which needs
sixteen Qt modules of one exact Qt version. A 2026 fuzzing study that ran an automated agent
across 1,365 C and C++ repositories (arXiv 2602.18689) lists Serial Studio among the projects its
agent failed to configure, so the project received none of the free coverage that 915 other
projects got.

## Goals

- Each of the four parsers has a fuzz target that runs in the existing tier.
- A fuzzer runs against every target on a schedule, and a crash it finds reaches the maintainer
  with the input that caused it.
- Someone with a plain Linux container and no knowledge of the project can build and run the fuzz
  targets from one documented command (stage 2).

## Non-Goals

- No edit to the frame extractor, the ring buffer or the frame builder to make them easier to
  fuzz, and no change to any parser's behavior beyond the one defect in R10.
- No fuzzing of the JavaScript or Lua script engines, of device drivers, or of the GUI.
- No onboarding to OSS-Fuzz or any other outside service.
- No fix for whatever else the new targets find. Apart from R10, a finding becomes a seed and
  its own change.
- Not the two protocol targets the audit item also names (Modbus RTU, CAN reassembly). They need
  no spec and stay on the audit list.

## Requirements

1. **R1** — A fuzz target exists for frame extraction. It covers every frame detection mode,
   every checksum choice, and delivery of the same stream in arbitrary chunk sizes.
2. **R2** — A fuzz target exists for the Built-In parser templates. It can reach every registered
   template and each of a template's entry points (text, binary, and the allocation-free path).
3. **R3** — A fuzz target exists for the Quick Plot line parser.
4. **R4** — A fuzz target exists for reading a project from JSON.
5. **R5** — Each target checks a property beyond "does not crash" wherever one is cheap:
   chunking does not change the frames extracted; a project that reads successfully reads to the
   same model after being written back out.
6. **R6** — Each target ships with seed inputs, and the seeds replay in the ordinary unit-test
   run on every toolchain, including those with no fuzzer.
7. **R7** — A fuzzer runs each target, old and new, for a bounded time on a schedule. A crash
   fails the run and the crashing input is kept where the maintainer can download it.
8. **R8** (stage 2) — The fuzz targets build without the application, its QML, or any Qt module
   that no target links.
9. **R9** (stage 2) — A documented single command builds and runs the targets in a clean
   container, and CI runs that same command so it cannot rot.
10. **R10** — Frame extraction gives the same frames however the stream is split into chunks.
    In particular, an empty frame followed by a checksum is skipped as a whole once all of its
    bytes have arrived, never in part.

## Acceptance Criteria

- [x] **AC1** — The unit-test run lists four new fuzz tests and all pass on the default
  (no-fuzzer) configure. *(R1-R4, R6)*
- [ ] **AC2** — With the fuzzer enabled under the address and undefined-behavior sanitizers,
  each new target runs five minutes from its seeds without a finding, or each finding is
  recorded as a seed and an entry in the open-work list. *(R1-R5)*
- [ ] **AC3** — A deliberately planted defect in a scratch copy of one parser (an off-by-one
  read) is found by its target within the scheduled time budget. This proves the target reaches
  the code. *(R1-R5)*
- [ ] **AC4** — The scheduled run appears in the CI history, covers all fifteen targets, and a
  forced failure produces a downloadable crash input. *(R7)*
- [ ] **AC5** — The hotpath throughput gate reports the same figure before and after, within
  run-to-run noise. *(Constraints)*
- [x] **AC8** — The seed that splits an empty checksummed frame across two chunks passes, and the
  existing frame-extraction unit suites still pass. *(R10)*
- [ ] **AC6** (stage 2) — The parser-only configure succeeds on a machine with only the reduced
  Qt module set installed, and the default configure is byte-for-byte unchanged in what it
  builds. *(R8)*
- [ ] **AC7** (stage 2) — The container command builds and runs the targets from a fresh clone,
  in CI. *(R9)*

## Constraints & Invariants

- **Deciding constraint: no production file changes for fuzzability.** The frame extractor is
  hotpath code. If a target cannot be written against the public surface the unit tests already
  use, the target is dropped from this spec, not the constraint. The R10 fix is the one
  production edit, and it is a correctness fix, not a test seam.
- The 256 kHz gate must not move.
- The default configure and every existing CI leg build exactly what they build today.
- No new dependency. The fuzzer is the one the compiler already ships.
- Seeds are small and hand-written or taken from existing unit-test inputs; no generated corpus
  is checked in.

## Premise Check

- **Question:** Is the plain-container failure caused by the fuzz tier's own needs, or only by
  where the tier sits in the build? If the four parsers themselves needed the full module set,
  stage 2 would be pointless.
- **Measured:** The application configure requires 16 Qt components (20 in a Pro configure),
  including Quick, Graphs, Bluetooth, SerialPort, WebSockets and a private GUI module. The link
  sets of the eleven existing targets plus the four proposed ones, read from the unit-test
  registrations that already build the same sources, need 8: Core, Gui, Qml, Widgets, Sql,
  Network, Svg and Core5Compat, plus the test module for seed replay. The core library itself
  links Core alone. No built fuzz binary exists locally, so nothing was run.
- **Not measured:** whether the code compiles against a Qt older than 6.11.2. That cannot be
  answered without a build, which the maintainer runs. Stage 2 therefore assumes the container
  installs 6.11.2 with the reduced module set and makes no promise about a distribution's Qt.
- **Found while reading:** the frame extractor was read in full for this spec, and one path
  already fails the chunking property of R5 on paper. In end-delimited mode with a checksum, an
  empty frame skips the delimiter plus the checksum width in one step, and the skip is clamped to
  the bytes buffered so far. If the checksum bytes arrive in a later chunk they are no longer
  skipped; they become the head of the next frame, which then fails its checksum and is dropped.
  The same stream delivered in one chunk loses nothing. Not reproduced by a run (no unit binary
  is built locally); the first fuzz run should find it within seconds.
- **Verdict:** The premise holds for stage 1 with no caveat (the link sets already build as unit
  tests). It holds for stage 2 on the module count, with the Qt version left as the open risk.

## Design

### Approach

Stage 1 adds four harness files to the existing fuzz tier and registers each with the existing
helper, reusing the link sets of `tst_frame_reader_modes`, `tst_cframe_parser`, `tst_line_format`
and `tst_frame_serialization`. Nothing under `core/` changes. A weekly scheduled job runs every
target under libFuzzer with a time cap and uploads crash inputs as an artifact. Stage 2 adds one
configure switch that discovers the reduced Qt module set, adds only `SerialStudio::Core`,
`SerialStudio::Protocols` and the fuzz registrations, and skips the application target; a small
container file wraps it and the scheduled job runs inside it.

Candidates considered:

- **Four More Targets** (stage 1 alone). About 400 lines. Drops R8 and R9.
- **Parser-Only Configure** (stage 1 + stage 2). About 600 lines. Chosen, in two stages that can
  be approved separately.
- **OSS-Fuzz Onboarding.** Continuous fuzzing on outside infrastructure. Rejected: it needs the
  stage 2 build anyway, adds an external service and a public bug tracker the maintainer must
  watch, and breaks the everything-in-repo assumption.

Harness shapes:

- `fuzz_frame_reader`: a short header in the input fills an `IO::FrameConfig` (operation mode,
  detection mode, delimiters, checksum, fixed length, byte rules) and a list of split points; the
  rest is the stream. Three rules come from reading the reader in full:
  - The config goes through `IO::FrameConfigBuilder::repairedDetection()` before it is applied,
    exactly as production does. The reader's own preconditions are `SS_ASSERT`s that abort in a
    debug build, so a config production can never produce would report a crash that is not one.
    An assertion reached from a repaired config IS a finding (the spec 0075 E1 rule).
  - The stream is fed once whole and once split, to two readers, and the two must extract the
    same frames (R5). No Delimiters mode is excluded from the comparison, because there each
    chunk is a frame by definition. Chunks carry fixed timestamps, never `now()`, so a seed
    replays identically.
  - Each input constructs its readers from scratch. The reader has no reset, and adding one is a
    production change this spec forbids. Inputs are capped (`-max_len=4096`), which also keeps the
    frame queue far from full, so the dropped-frame path and its reach into the notification
    singleton stay out of the harness.
  Construction follows `tst_frame_reader_modes` with `session_context_stub.cpp`.
- `fuzz_native_parser`: one byte indexes the template registry, parameters are the template's
  defaults, and the remainder goes through `parseBinary`, `parseUtf8` and `parseSpans` in turn.
- `fuzz_line_format`: the input is one line handed to the Quick Plot line parser.
- `fuzz_frame_json`: the input is parsed as JSON and handed to `DataModel::read(Frame&, ...)`;
  on success the frame is serialized and read again, and the two models must match (R5).

### Affected files

Stage 1:

| File | Change | ± lines |
|------|--------|---------|
| `app/tests/fuzz/fuzz_frame_reader.cpp` | new harness | +95 |
| `app/tests/fuzz/fuzz_native_parser.cpp` | new harness | +80 |
| `app/tests/fuzz/fuzz_line_format.cpp` | new harness | +50 |
| `app/tests/fuzz/fuzz_frame_json.cpp` | new harness | +65 |
| `app/tests/fuzz/corpus/fuzz_{frame_reader,native_parser,line_format,frame_json}/` | 3-4 seeds each | data |
| `app/tests/CMakeLists.txt` | four registrations; the template source list is hoisted into one variable shared with `tst_cframe_parser` | +45 |
| `.github/workflows/supply-chain.yml` | weekly fuzz job beside the existing schedule | +55 |
| `core/Pipeline/IO/FrameReader.cpp` | R10: the empty-frame branch of the end-delimited scan waits for the whole skip before consuming | +4 |
| `app/tests/tst_frame_reader_modes.cpp` | one case: an empty checksummed frame split across chunks loses no later frame | +25 |
| `app/tests/fuzz/README.md` | the new targets, the scheduled run, how to add a crash seed | +15 |
| `doc/claude/TODO-standards-audit.md` | TT-05 loses its frame-reader clause | -2 |
| **Stage 1 total** | tests and CI, plus the four-line reader fix | **≈ +430** |

Stage 2 (estimate is soft: `app/CMakeLists.txt` has not been read in full yet):

| File | Change | ± lines |
|------|--------|---------|
| `CMakeLists.txt` | `SS_PARSER_ONLY` option; skip `lib/` trees no target links | +15 |
| `app/CMakeLists.txt` | reduced module list and an early return before the executable when the option is on | +40 |
| `core/CMakeLists.txt` | add only Core and Protocols under the option | +15 |
| `app/tests/CMakeLists.txt` | register only the fuzz block under the option | +20 |
| `scripts/fuzz/Dockerfile` | Clang, CMake, Qt 6.11.2 reduced set, the one command | +40 |
| `.github/workflows/supply-chain.yml` | run the scheduled job through the container | +20 |
| `app/tests/fuzz/README.md`, `RESEARCH.md`, `doc/claude/scripts.md` | the command, one pointer each | +25 |
| **Stage 2 total** | build system and docs | **≈ +175** |

### Hotpath & threading impact

- **Touches the hotpath?** Yes, one branch of `FrameReader::readEndDelimitedFrames()` (R10).
  When the extracted frame is empty, the reader breaks out and waits if fewer than
  `frameEndPos` bytes are buffered, the same way the non-empty path already waits on
  `ChecksumIncomplete`; otherwise it consumes as today. The branch runs only for empty frames,
  adds no allocation, no lock, no signal and no cached flag, and with no checksum configured
  `frameEndPos` is always buffered, so the common path is unchanged. `FrameReader.cpp` was read
  in full for this spec; `CircularBuffer.h` is not edited. AC5 runs `--benchmark-hotpath`
  before and after.
- **New cross-thread signal/slot?** No. Each harness is single-threaded and drains the reader's
  queue on the thread that fed it.
- **New input to a cached hotpath flag?** No.
- **Timestamp ownership** — the harness stamps its synthetic chunks the way the unit tests'
  `capture()` helper does; nothing in production is re-stamped.

### Data model, API and UI

None. No `Keys::` addition, no schema change, no API command, no QML.

### Tradeoffs

| Decision | Options | Chosen + why |
|----------|---------|--------------|
| Scope | Stage 1 only / both stages | Both (maintainer's pick), built in order. Stage 1 is where the bugs are found; stage 2 serves outside tooling and costs build-system surface. |
| Frame-extractor construction | Reuse the unit-test stub / add a harness-only constructor | Reuse the stub. A constructor added for tests is a production change on a hotpath file. |
| Where the fuzzer runs | Every push / weekly schedule / never | Weekly, five minutes per target (maintainer's pick). Per-push fuzzing makes CI flaky on a finding unrelated to the push. |
| Scheduled job's home | `ci.yml` / `supply-chain.yml` / new workflow | `supply-chain.yml`, the only workflow that already has a schedule. |
| Stage 2 mechanism | Option in the root configure / separate top-level project under `fuzz/` | Option. A second project would duplicate the flag modules and drift from them. |
| Container Qt | Distribution packages / pinned 6.11.2 reduced set | Pinned. Older Qt is unmeasured and untested everywhere else. |
| Reader lifetime in the harness | One reader reused across inputs / fresh readers per input | Fresh. A reused reader carries buffered bytes from one input into the next, so a crash would not reproduce from its seed. The cost is a 1 MiB buffer and a 65,536-slot queue allocated twice per input; AC2 records the executions per second so the cost is known. |
| Native-parser parameters | Defaults only / parameters derived from input bytes | Defaults first. Fuzzed parameters multiply the space and can follow once the default run is clean. |

### Risks

- **A target finds real defects on day one.** Likely for the frame extractor and the binary
  templates. The plan is seed plus open-work entry, not a fix inside this change (Non-Goals).
- **The chunking property fails for a second reason.** R10 fixes the one divergence found by
  reading. If the fuzzer finds another, its input becomes a seed, the test is registered as
  expected-to-fail, and the fix is its own change. The property is never switched off to get a
  green run.
- **The R10 fix stalls a stream.** Waiting for bytes that never come would hold every later
  frame. It cannot: the wait is for the checksum width after a delimiter already received, the
  same wait every non-empty frame already makes.
- **Fresh readers make the target slow.** If AC2 shows too few executions per second to be
  useful, the fallback is a smaller input cap, not a reused reader.
- **Stage 2 leaks into the default configure.** A stray branch changes what a normal build
  compiles. AC6 guards it; the touched files are flag-adjacent, so the invariants are named in
  chat before each edit.
- **Template registry order changes reshuffle the corpus.** Indexing by registry position makes
  old seeds hit different templates. Mitigation: index by a hash of the template id.
- **The scheduled job rots unseen.** A weekly job nobody reads fails silently; the job opens or
  updates one tracking issue on failure.

### Tests

- AC1: `ctest --test-dir <build> -R '^fuzz_' --output-on-failure` on an existing build.
- AC2: the four binaries from a maintainer-built `ENABLE_FUZZERS=ON` tree, `-max_total_time=300`.
- AC3: one scratch-copy planted defect, run locally by the maintainer, not committed.
- AC4: a manual dispatch of the scheduled workflow, once clean and once with a forced crash seed.
- AC5: `--benchmark-hotpath` on the existing build before and after.
- AC6, AC7: the container job's first green run, and a diff of the default configure's target
  list before and after.

## Open Questions

None. Resolved at approval (2026-12-07): both stages are in scope; the empty-frame defect is
fixed here as R10; a failing scheduled run opens or updates one tracking issue; each target is
fuzzed for five minutes. Resolved while drafting: the scheduled job is a GPL configure with no
license secrets, since none of the fifteen registrations is gated on a Pro build.
