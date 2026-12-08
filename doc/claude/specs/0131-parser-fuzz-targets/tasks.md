---
spec: 0131-parser-fuzz-targets
phase: tasks
updated: 2026-12-07
---

# Tasks 0131 — Parser Fuzz Targets and a Parser-Only Build

> **The ordered checklist.** `/ss-implement` decomposes the Design in [`spec.md`](./spec.md)
> into units that are small, ordered, and *individually verifiable*, works the list top to
> bottom and keeps the boxes current. No approval gate: the spec was the gate.

## Conventions

- One task = one focused, reviewable change. If a task touches >3 files or needs a paragraph
  to describe, split it.
- **Verify** is how *this* unit is confirmed before moving on — usually
  `python scripts/code-verify.py --check <files>`, plus a test or a read-back where one fits.
- **Deps** lists task IDs that must land first.
- Order so the tree compiles (conceptually) after each task where practical.

## Tasks

### T1 — Reader fix for a split empty checksummed frame (R10)

- **Files:** `core/Pipeline/IO/FrameReader.cpp`, `app/tests/tst_frame_reader_modes.cpp`
- **Does:** In `readEndDelimitedFrames()`, the empty-frame branch breaks out when fewer than
  `frameEndPos` bytes are buffered, then consumes as before. Hotpath invariants: no allocation,
  no lock, no new signal, the non-empty path and the no-checksum path byte-for-byte unchanged.
  Adds one unit case feeding the delimiter and the checksum in separate chunks.
- **Verify:** `syntax-check.py` and `code-verify.py --check` on both files; read-back of the
  branch against the `ChecksumIncomplete` wait.
- **Deps:** none
- [x] done

### T2 — `fuzz_line_format`

- **Files:** `app/tests/fuzz/fuzz_line_format.cpp`, `app/tests/fuzz/corpus/fuzz_line_format/`,
  `app/tests/CMakeLists.txt`
- **Does:** Harness over the Quick Plot line parser entry points; seeds from `tst_line_format`
  inputs; registration with the `tst_line_format` link set.
- **Verify:** syntax-check with a donor compile entry; code-verify.
- **Deps:** none
- [x] done

### T3 — `fuzz_frame_json`

- **Files:** `app/tests/fuzz/fuzz_frame_json.cpp`, `app/tests/fuzz/corpus/fuzz_frame_json/`,
  `app/tests/CMakeLists.txt`
- **Does:** Bytes to JSON to `DataModel::read(Frame&)`; on success serialize and read again and
  require the second serialization to equal the first (R5).
- **Verify:** syntax-check with a donor compile entry; code-verify.
- **Deps:** none
- [x] done

### T4 — `fuzz_native_parser`

- **Files:** `app/tests/fuzz/fuzz_native_parser.cpp`,
  `app/tests/fuzz/corpus/fuzz_native_parser/`, `app/tests/CMakeLists.txt`
- **Does:** Template picked by a hash of the id, default parameters, the remainder through
  `parseBinary`, `parseUtf8` and `parseSpans`. Hoists the template source list into one
  variable shared with `tst_cframe_parser`.
- **Verify:** syntax-check with a donor compile entry; code-verify; the hoisted list is the
  same set of files as before (diff of sorted names).
- **Deps:** none
- [x] done

### T5 — `fuzz_frame_reader`

- **Files:** `app/tests/fuzz/fuzz_frame_reader.cpp`,
  `app/tests/fuzz/corpus/fuzz_frame_reader/`, `app/tests/CMakeLists.txt`
- **Does:** Config from the input header through `repairedDetection()`, the stream fed whole
  and split to two fresh readers with fixed timestamps, frames compared (No Delimiters
  excluded). Includes the T1 seed.
- **Verify:** syntax-check with a donor compile entry; code-verify.
- **Deps:** T1
- [x] done

### T6 — Weekly fuzz job

- **Files:** `.github/workflows/supply-chain.yml`
- **Does:** A scheduled job that runs every `fuzz_*` binary for 300 s under ASan and UBSan,
  uploads crash inputs, and opens or updates one tracking issue on failure. Written once, in its
  final form: it runs through the T9 container from the start, so T8 and T9 landed before it.
- **Verify:** YAML parses; read-back against the existing ASan leg in `ci.yml`.
- **Deps:** T2-T5, T8, T9
- [x] done

### T7 — Fuzz README and audit list

- **Files:** `app/tests/fuzz/README.md`, `doc/claude/TODO-standards-audit.md`
- **Does:** Documents the four targets, the weekly run and the crash-seed procedure; drops the
  frame-reader clause from TT-05.
- **Verify:** `documentation-verify.py` on the README.
- **Deps:** T6
- [x] done

### T8 — Parser-only configure (stage 2)

- **Files:** `CMakeLists.txt`, `app/CMakeLists.txt`, `core/CMakeLists.txt`,
  `app/tests/CMakeLists.txt`
- **Does:** `SS_PARSER_ONLY` discovers the reduced Qt module set, adds only the Core and
  Protocols libraries and the fuzz registrations, and returns before the application target.
  Invariant: with the option off, every one of these files evaluates exactly as today.
- **Verify:** read-back of each branch; every new line sits inside an `if(SS_PARSER_ONLY)`.
- **Deps:** T2-T5
- [x] done

### T9 — Container recipe and its CI run (stage 2)

- **Files:** `scripts/fuzz/Dockerfile`, `.github/workflows/supply-chain.yml`,
  `app/tests/fuzz/README.md`, `RESEARCH.md`, `doc/claude/scripts.md`
- **Does:** One container file that installs Clang, CMake and Qt 6.11.2 with the reduced module
  set and builds the targets; the weekly job runs through it; the command is documented.
- **Verify:** read-back; `documentation-verify.py` on the Markdown.
- **Deps:** T6, T8
- [x] done

## Definition of Done

- [ ] Every acceptance criterion in `spec.md` is met and checked off there.
- [x] `python scripts/code-verify.py --check` is clean on all changed files (no new errors).
- [x] `qt-cpp-review` run on the C++ diff; findings addressed or noted.
- [ ] `ss-hotpath` checks pass / `--benchmark-hotpath` not regressed (if hotpath touched).
- [ ] Relevant `pytest` tests identified for the maintainer to run (listed in `spec.md`).
- [ ] `python scripts/sanitize-commit.py` run, only if a generator input changed.
- [x] Diff is *what was asked, and only that* — no scope creep, no foreign files touched.
- [ ] `spec.md` status set to `done`.

## Handoff notes (2026-12-07)

- Nothing was built. Every acceptance criterion needs a maintainer build or a CI run, so none is
  ticked in `spec.md` and its status stays `in-progress`.
- Review changed two properties: `fuzz_frame_json` compares saves from the first save on, through
  text; `fuzz_native_parser` skips the empty frame. The review read four defects out of the
  source. Three were fixed on the maintainer's instruction the same day, each with a seed or a
  test (empty transform-parameter name, unbounded group source id, Start and End framing with no
  end delimiter). The fourth, the Base64 template, was not one: no production path hands it an
  empty string.
- `--benchmark-hotpath` before and after (AC5) is the maintainer's run.
