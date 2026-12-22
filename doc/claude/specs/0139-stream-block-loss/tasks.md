---
spec: 0139-stream-block-loss
phase: tasks
updated: 2026-12-22
---

# Tasks 0139 — Stream sources stop losing whole blocks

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

### T1 — Processor: hold and drain, budgeted pool, atomic loss counter

- **Files:** `core/Pipeline/IO/StreamWorker.h`, `core/Pipeline/IO/StreamWorker.cpp`
- **Does:** `onSampleBlock` becomes the gate and `processBlock` the body; a block that arrives
  while another is in flight is held in a fixed ring and drained after it, in order, with the
  re-entry guard set for the whole drain. Binding invariants: per-block state is not
  re-entrant; no mutex and no steady-state allocation on the block path; a held block keeps
  its driver timestamp; held blocks are discarded before the engines are torn down. The pool
  grows to a budgeted 40 to 256 slots and the loss counter becomes an atomic.
- **Verify:** `syntax-check.py`, `code-verify.py --check`, read-back of the gate and drain.
- **Deps:** none
- [x] done

### T2 — API: the renamed accessor

- **Files:** `core/Api/API/Handlers/StreamHandler.cpp`
- **Does:** `displayDrops` reads `lostBlockCount()`; the key keeps its name.
- **Verify:** `code-verify.py --check`.
- **Deps:** T1
- [x] done

### T3 — Problem Center: `stream-blocks-lost`

- **Files:** `core/Ui/Misc/Problems/LinkCheckers.cpp`
- **Does:** One Warning per source whose loss counter is above zero, sampled on the 1 Hz
  tick. Binding invariant: diagnostics are pulled, the block path signals nothing.
- **Verify:** `code-verify.py --check`.
- **Deps:** T1
- [x] done

### T4 — Unit tests AC1 to AC6

- **Files:** `app/tests/tst_stream_worker.cpp`
- **Does:** Drives a processor on the test thread and re-enters it from a direct `blockReady`
  slot: order and numbering, the hold bound, pause, teardown during a wait, a consumer that
  pins blocks, and the pool budget.
- **Verify:** `code-verify.py --check`; run by the maintainer through `ctest`.
- **Deps:** T1
- [x] done

### T5 — Docs

- **Files:** `doc/help/Problem-Center.md`, `doc/claude/architecture/dataflow.md`,
  `doc/claude/architecture/io.md`, `doc/claude/hotpath-rules.md`,
  `doc/claude/common-mistakes.md`
- **Does:** The finding's row in the manual; the stream lane's hold, pool budget and what
  still drops; the ledger row against discarding or processing a re-entrant block.
- **Verify:** `documentation-verify.py`, `claim-verify.py`.
- **Deps:** T1, T3
- [x] done

## Definition of Done

- [ ] Every acceptance criterion in `spec.md` is met and checked off there.
- [x] `python scripts/code-verify.py --check` is clean on all changed files (no new errors).
- [x] `qt-cpp-review` run on the C++ diff; findings addressed or noted.
- [ ] `ss-hotpath` checks pass / `--benchmark-hotpath` not regressed (if hotpath touched).
- [x] Relevant `pytest` tests identified for the maintainer to run (listed in `spec.md`).
- [x] `python scripts/sanitize-commit.py` run, only if a generator input changed.
- [ ] Diff is *what was asked, and only that* — no scope creep, no foreign files touched.
- [ ] `spec.md` status set to `done`. Left `in-progress`: nothing has been compiled or run, and
      AC7 to AC10 need a build and the APU cell.
