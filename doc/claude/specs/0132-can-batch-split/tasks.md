---
spec: 0132-can-batch-split
phase: tasks
updated: 2026-12-07
---

# Tasks 0132 — Deliver every CAN frame of a burst to the frame parser

> **The ordered checklist.** `/ss-implement` decomposes the Design in [`spec.md`](./spec.md)
> into units that are small, ordered, and *individually verifiable*, works the list top to
> bottom and keeps the boxes current. No approval gate: the spec was the gate.

> **Rewritten 2026-12-07** for the amended design (reader walk). The first design's transport
> field and size flush were removed; its pooled split loop and test scaffolding carried over.

## Tasks

### T1 — Shared CAN wire layout

- **Files:** `core/Core/IO/CanWire.h` (new), `core/Core/CMakeLists.txt`
- **Does:** Layout constants, `canRecordLength` (0 when not one whole frame) and the frame
  serializer, moved here from the driver so the layout has one definition both sibling libraries
  can include.
- **Verify:** syntax-check through a consumer TU, `layer-verify.py`, `reuse lint-file`.
- **Deps:** none
- [x] done

### T2 — Record framing in the reader configuration

- **Files:** `core/Core/IO/FrameConfig.h`, `core/Core/IO/FrameConfigBuilder.cpp`
- **Does:** `RecordFraming` (None, CanFrames) and the field; the builder sets CanFrames for a
  source whose bus type is CAN, under the commercial guard.
- **Verify:** syntax-check, code-verify.
- **Deps:** none
- [x] done

### T3 — Reader walks CAN records

- **Files:** `core/Pipeline/IO/FrameReader.h`, `.cpp`, `core/Pipeline/IO/PipelineHost.cpp`
- **Does:** `setRecordFraming`, `countCanRecords` and `enqueueRecords` on the No Delimiters lane;
  `attach` passes the configuration. Invariants: no mutex, slots from `claimCapturedSlot`, loops
  bounded by the record cap, stamps derived from the driver's (never the clock), framing set
  before adoption, a single-record or malformed chunk takes the old zero-copy branch.
- **Verify:** syntax-check, code-verify.
- **Deps:** T1, T2
- [x] done

### T4 — Driver: plain batching and the stamp nudge

- **Files:** `core/Devices/IO/Drivers/CANBus.h`, `.cpp`
- **Does:** Removes the size flush and record argument, uses the shared serializer and marker,
  and starts a batch just after the previous one when their stamps overlap by under 1 ms.
  Invariant: one emission per adapter read on any bus.
- **Verify:** syntax-check, code-verify (the TU is back under 1500 lines).
- **Deps:** T1
- [x] done

### T5 — Session marker and verifier gate

- **Files:** `core/Storage/Sessions/Export.cpp`, `core/Storage/Sessions/Verifier.h`, `.cpp`
- **Does:** `canRecordSplit` in the reproducibility JSON; the verifier applies record framing
  to its readers only when the session carries it.
- **Verify:** syntax-check, code-verify.
- **Deps:** T2, T3
- [x] done

### T6 — Unit tests

- **Files:** `app/tests/tst_frame_reader_modes.cpp`
- **Does:** Six cases: burst split with stamps (AC1), mixed formats and FD lengths (AC2), the
  verifier-shaped feed through a builder-made configuration (AC3), malformed chunks (AC4), no
  framing (AC5), and per-record drop accounting past saturation.
- **Verify:** borrowed-entry syntax check; `ctest -R frame_reader_modes` after the maintainer
  rebuilds.
- **Deps:** T3
- [x] done

### T7 — Docs

- **Files:** `doc/claude/architecture/dataflow.md`, `export.md`, `doc/claude/TODO.md`
- **Does:** The record contract, the marker, and the parser test dialog follow-up.
- **Verify:** read-back.
- **Deps:** T5
- [x] done

### T8 — Rebuild the reader after a Setup-pane bus switch

- **Files:** `core/Devices/IO/ConnectionManager.cpp`
- **Does:** `resetFrameReader()` after each place `setBusType` mirrors the bus type into the
  project, since device 0's reader was built from the previous bus type (review finding).
- **Verify:** syntax-check, code-verify.
- **Deps:** T2
- [x] done

### T9 — Parser preview and fuzz coverage (requested after handoff)

- **Files:** `core/Core/IO/FrameConfigBuilder.h`, `.cpp`, `FrameParserPipeline.h`, `.cpp`,
  `FrameParserModel.cpp`, `app/tests/fuzz/fuzz_frame_reader.cpp`, two corpus seeds, fuzz README
- **Does:** `recordFramingFor(busType)` is the one bus-type rule; the Project Editor's parser
  preview passes it through `PipelineSpec`; the fuzz target checks the CAN walk on every No
  Delimiters input.
- **Verify:** syntax-check, code-verify, layer-verify.
- **Deps:** T3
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
