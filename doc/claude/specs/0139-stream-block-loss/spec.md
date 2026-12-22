---
spec: 0139-stream-block-loss
title: Stream sources stop losing whole blocks
status: in-progress  # draft -> approved -> in-progress -> done | shelved
created: 2026-12-22
author: Alex Spataru
---

# Spec 0139 — Stream sources stop losing whole blocks

> **Step 1 of 2 — what, why, and the design.** Everything above **Design** is readable without
> the codebase: no file paths, no class names, no signal wiring. Gate: do not start
> `/ss-implement` until a human marks this `approved`. It is the only gate.

## Problem / Motivation

A recording from the APU test cell (two audio devices at 48 kHz, two channels each, 10 ms
blocks) has holes in every audio channel. Each hole is an exact whole number of blocks, both
channels of a device share the same hole list, and the device's sample clock is unbroken
across them. The samples were captured and time-stamped, then discarded inside Serial Studio
before they reached the dashboard or the recorder. In the 48-second session, 1.77 s of audio
is missing per device: about 0.7 s in steady state (1.5%) and about 1 s in the first second
after connect.

Two causes are visible in the recording. In steady state, a block is discarded when it
arrives while the previous block's transform is waiting on a data-table call; this project's
vibration transform writes its metrics to a data table every fifth block, and 71 of the 72
single-block holes on one device come right after such a block. In the first second, the
stream source runs out of the eight block buffers it owns while the rest of the app is busy
starting up, and it discards every block until one frees up (670 ms in one go).

Nothing tells the user. The loss is counted in one number that only an API command returns,
under a name that says "display". The Problem Center, the dashboard and the session file's
dropped-frame count all stay clean.

## Goals

- A block that arrives while a transform waits on a data-table call is processed after that
  transform returns, in arrival order.
- A stall of the dashboard, of any length, never costs the recorder a block.
- A short stall of the frame pipeline (about two seconds at the block sizes in use) never
  costs the recorder a block.
- When a block is lost anyway, the Problem Center says which source and how many.

## Non-Goals

- No change to the data-table API a transform sees, and no change to how a table call waits.
- No guarantee for a stream whose transform is permanently slower than real time: its backlog
  is bounded and the excess is dropped and reported.
- No count of lost stream samples in the session file. Spec 0138 is changing the session
  schema; a column for this goes in after it (Open Questions).
- The blocks still queued when a link closes are not delivered; that is today's behaviour.
- The audio driver's own input-overrun count is not surfaced here.
- The frame lane's block pool keeps its size and its drop rule.

## Requirements

1. **R1** — A stream block that arrives while the same source is still processing an earlier
   block is held and processed next, with its original timestamps, instead of being
   discarded.
2. **R2** — Held blocks are processed in arrival order, and a block that arrives while a held
   block is being processed queues behind it. Block numbers stay consecutive across them.
3. **R3** — The hold is bounded. When it is full, the newest arrival is discarded and counted.
4. **R4** — A paused session holds nothing, and a held block is not processed after its
   source's script engines are torn down.
5. **R5** — While the dashboard is not draining (window busy, a long repaint), every stream
   block still reaches the recorder and the other export sinks.
6. **R6** — While the frame pipeline is not draining, a stream source keeps buffering finished
   blocks up to a memory budget, and delivers them in order when the pipeline resumes.
7. **R7** — Every discarded block is counted per source, and the count is safe to read from
   another thread.
8. **R8** — The Problem Center reports a source that has lost blocks since the link opened:
   the source, how many blocks, and what to do about it. The finding stays until the link
   closes.
9. **R9** — With no stall and no table call in a transform, a stream source does the same work
   per block as today: no allocation, no lock, no extra copy.

## Acceptance Criteria

- [ ] **AC1** — Unit: a second block delivered while the first is still being processed is
  published after it, numbered 2, with its own timestamp; lost count 0. (R1)
- [ ] **AC2** — Unit: a third block delivered while the held second block is being processed
  is published third; order and numbering hold. (R2)
- [ ] **AC3** — Unit: more arrivals than the hold's capacity during one wait: the first
  `capacity` are published in order and the lost count equals the excess. (R3, R7)
- [ ] **AC4** — Unit: a paused source holds nothing; a source torn down during a wait
  publishes none of its held blocks and does not crash. (R4)
- [ ] **AC5** — Unit: with 100 published blocks still held by a consumer, the next block is
  published and the lost count is 0. (R5, R6)
- [ ] **AC6** — Unit: with every buffer the budget allows held by a consumer, the next block
  is counted lost; after the consumer releases them, the next block is published. (R6, R7)
- [ ] **AC7** — The maintainer records 60 s of the APU project and the audio rows show no
  hole that is a whole number of blocks; `stream.getSources` reports zero lost blocks. (R1,
  R5, R6)
- [ ] **AC8** — The maintainer forces a loss (a transform that sleeps past the hold) and the
  Problem Center lists the source with a block count. (R8)
- [ ] **AC9** — `--benchmark-hotpath --min-fps 256000` passes, and the stream-lane throughput
  rows stay inside their run-to-run spread. (R9)
- [ ] **AC10** — The existing stream worker unit suite passes unchanged.

## Constraints & Invariants

- The deciding constraint: a stream source's per-block state (transform engines, scratch
  buffers, FFT rings) is not re-entrant. A block must never be processed inside another
  block's processing; it can only be held and processed after.
- A table call from a stream worker keeps its current wait (an event loop that a thread quit
  can unwind). Replacing it with a plain blocking wait reintroduces the teardown deadlock the
  wait was written to avoid.
- Source owns time: a held block keeps the timestamp its driver gave it.
- Blocks reach the pipeline in order per source; a display ring's clock never rewinds.
- No mutex on the stream worker's block path; no allocation there in steady state.
- Diagnostics are pulled at 1 Hz, never pushed from the block path.
- The API field `displayDrops` keeps its name; an integration test reads it.

## Premise Check

- **Question:** are the holes really the two in-app discard sites, and how deep would a hold
  and a larger buffer set have to be to cover what was recorded?
- **Measured** (the 2026-12-22 APU recording, three sessions, read-only):
  - Every hole is a whole number of 480-sample blocks on an unbroken sample clock.
  - Holes where the block number does not skip (discarded before numbering, the re-entrant
    site): 72 to 79 per device in session 1; 71 of 72 on device 1 follow a block whose number
    is a multiple of 5. Longest run lost this way: 22 blocks (220 ms), at connect.
  - Holes where the block number skips by the lost count (numbered, then discarded): two per
    session at connect. In sessions 1 and 2 the second such hole follows a run of exactly 8
    recorded blocks, the buffer count, on both devices (4 of 4). Session 3 shows 35 before
    its second hole, so a partial stall is in the mix too. Longest: 67 blocks (670 ms).
  - Two single-block numbered holes later in a session (one device) are not explained by a
    startup stall; they fit a momentary exhaustion and are unproven.
- **Verdict:** proceed. A hold of 256 blocks covers the worst recorded wait about eleven
  times over, and 256 buffers cover the worst recorded stall almost four times over. What is
  not measured: that the fix removes the holes. That needs a build and is AC7.

## Design

### Approach

`StreamProcessor::onSampleBlock` keeps its re-entry guard but stops discarding: a block that
arrives while `m_inBlock` is set goes into a fixed ring of 256 `SampleBlockPtr` owned by the
processor (same thread, so no lock), and the outer call drains that ring after its own block
is published. The existing body moves into `processBlock()`; `onSampleBlock` becomes the
gate (pause, re-entry, hold) plus the drain. The block pool grows from 8 slots to a budgeted
count between 40 and 256, with storage still bound lazily on a slot's first use, so a stall
pins slots instead of costing blocks. The drop counter becomes an atomic that a new Problem
Center checker samples.

Candidates considered:

- **Hold and widen** (chosen): above.
- **Plain blocking table call**: the worker waits on a semaphore, so nothing re-enters and Qt
  queues the blocks. Smallest diff, but it breaks the rule that a cross-thread wait must be
  unwindable by a thread quit; a link closed mid-call would hang for the 5 s join timeout and
  then abandon the thread.
- **Hold only**: about a third of the size. Drops R5, R6 and R8: the first-second holes stay
  and loss stays invisible.
- **Detached copy for the sinks when the pool is empty**: keeps 8 slots and heap-allocates a
  block for the recorder on exhaustion. Same memory under a stall, one more publish shape.

### Affected files

| File | Change | ± lines |
|------|--------|---------|
| `core/Pipeline/IO/StreamWorker.h` | `kDeferredBlockSlots` 256, `kBlockPoolSlots` 256 with `kBlockPoolFloor` 40 and `kBlockPoolBudgetBytes`; ring members; `processBlock`, `holdBlock`, `drainHeldBlocks`, `sizeBlockPool`; `m_displayDrops` becomes `std::atomic<quint64>`, accessor renamed `lostBlockCount()` | +40 |
| `core/Pipeline/IO/StreamWorker.cpp` | split `onSampleBlock` / `processBlock`; hold and drain; budgeted pool sizing on the first block; teardown clears the ring (1296 lines today, about 1410 after) | +115 |
| `core/Api/API/Handlers/StreamHandler.cpp` | `displayDrops` reads the renamed accessor | +0 |
| `core/Ui/Misc/Problems/LinkCheckers.cpp` | `stream-blocks-lost` finding beside `dropped-frames`, sampled at 1 Hz | +45 |
| `app/tests/tst_stream_worker.cpp` | AC1 to AC6 (re-entry driven by a direct `blockReady` slot that feeds the next block) | +180 |
| `doc/help/Problem-Center.md` | one row for the finding | +1 |
| `doc/claude/architecture/dataflow.md` | stream lane: hold, pool budget, what still drops | +10 |
| `doc/claude/hotpath-rules.md` | the stream pool line | +2 |
| `doc/claude/common-mistakes.md` | one row: never process a stream block re-entrantly, never discard on re-entry | +1 |
| **Total** | code 200 / tests 180 / docs 14 | **+394** |

### Hotpath & threading impact

- **Touches the hotpath?** Not `FrameReader`, `CircularBuffer`, `FrameBuilder` or the
  dashboard draw. It touches the stream lane's per-block path on the stream worker thread.
  The steady-state path gains one branch (ring empty) and no allocation; the ring is a fixed
  array and the pool shells are built in the constructor. A slot's column storage is
  allocated the first time that slot is claimed, as it is today for the eight. No mutex: the
  ring is written and read by the worker thread only, re-entrantly but never concurrently.
  Benchmark plan: AC9; the stream rows are ungated, so the readout is the before and after
  figure.
- **New cross-thread signal/slot?** No. One same-thread queued call continues a drain that
  hit its per-pass bound (256 blocks), which only happens under sustained overload.
- **New input to a cached hotpath flag?** No.
- **Timestamp ownership** — unchanged. A held block is the driver's `SampleBlock`, processed
  later with the `t0` and `dt` it arrived with.

### Data model, API and UI

- No project key, no schema change, no new API command.
- `stream.getSources` keeps `displayDrops`; it now counts blocks lost before publication
  (hold full, or pool budget exhausted).
- Problem Center finding `stream-blocks-lost`, Warning: "\"%1\" has lost %2 of stream data"
  with the advice to move data-table calls out of the per-block transform or lower the block
  rate. Text follows the `dropped-frames` donor.

### Tradeoffs

| Decision | Options | Chosen + why |
|----------|---------|--------------|
| Re-entrant arrival | discard (today) / hold and drain / plain blocking table call | Hold and drain: keeps the unwindable wait and loses nothing inside the bound. |
| Hold depth | 64 / 256 / unbounded | 256 pointers: 2.5 s at the APU block size, fixed array, no allocation. Unbounded hides a transform that can never keep up. |
| Pool size | 8 / fixed 256 / budgeted 40 to 256 | Budgeted: 256 where a slot is small (APU: 7.7 KB a slot, 2 MB if all are ever used), fewer for wide streams under a 32 MB budget per source. The floor of 40 sits above the 32-slot dashboard ring so a dashboard stall can never starve the worker. |
| Pool memory | preallocate all storage / bind on first claim | Bind on first claim, as today. A session that never stalls keeps using the first few slots. |
| Wide streams at the floor | honour the budget below 40 / floor wins | Floor wins: 40 slots of a 64-channel, 4096-sample stream is 84 MB, over the budget, but under the floor a dashboard stall costs blocks again. |
| Counter | keep one counter and the `displayDrops` key / add `blocksLost` | Keep: both sites lose the block for every consumer, so one number is the truth, and the key has a reader. |
| Session-file count | add now / after spec 0138 | After: 0138 owns the schema bump in flight. |
| Held blocks at teardown | process / discard | Discard, uncounted: the link is closing and queued blocks are already abandoned there. |

### Risks

- **Late, bursty delivery.** After a stall the worker publishes its backlog at once. The
  dashboard ring holds 32 blocks, so the display can skip while the recorder gets everything;
  the skip is counted in the existing dashboard drop total.
- **Drain re-entry.** A table call made while draining spins the same event loop; the arrival
  must be held, never drained from the inner call. The guard stays set for the whole drain.
- **Teardown during a wait.** `teardownEngines` already defers while a block is in flight;
  the drain must stop when that flag is set and the ring must be cleared before the engines
  go.
- **Transform watchdog.** A transform that waits more than 100 ms inside a table call can
  already time out and fall back to raw samples. Unchanged, and still reported as a timeout.
- **Slot probe cost.** `claimBlockSlot` scans from a hint; with every slot pinned it walks
  256 entries once per block, at block rate.
- **Counter rename.** `displayDropCount()` has one caller outside the worker
  (`StreamHandler.cpp`); the benchmark and tests do not read it.
- **Not explained by this design:** the two single-block numbered holes mid-session. If AC7
  still shows them, they are a third site and this spec does not close it.

### Tests

- AC1 to AC6: `app/tests/tst_stream_worker.cpp`, run by the maintainer through `ctest`.
- AC7: a 60 s recording of the APU project, then the read-only hole query over the audio
  rows.
- AC8: the maintainer, in the running app.
- AC9: `serial-studio-pro --headless --benchmark-hotpath --min-fps 256000` on a build of this
  change.
- AC10: `ctest -R tst_stream_worker`.

## Implementation Record (2026-12-22)

Approved by the maintainer in chat on 2026-12-22. Nothing below has been compiled: the build
tree holds no compile database, so only the structural linter and the pinned formatter have
run, and CI is the first build.

- **The pool is sized in the constructor, by what a slot really holds.** The design sized it
  "on the first block" from the block's frame count (7.7 KB a slot on the APU project). A
  slot's columns are bound at `kStreamBlockSampleCap` (4096) samples whatever the block
  carries, plus each dataset's FFT window, so `StreamProcessor::blockPoolSlotsFor()` computes
  the count from the configuration alone: 65.5 KB a slot for two channels without FFT, 256
  slots, 16.8 MB if every slot is ever bound. There is no `sizeBlockPool()`.
- **The lowest free slot is claimed first.** The rotating hint claimed every slot in turn, so
  all 256 would have been bound within 2.56 s and "a session that never stalls keeps using the
  first few slots" would have been false. `claimBlockSlot()` now scans from slot 0 and
  `m_updatePoolHint` is gone.
- **A later arrival never overtakes a continued drain.** When a drain stops at its per-pass
  bound and continues from the event loop (`resumeHeldBlocks()`), a driver block already
  queued ahead of that continuation is held behind the ring instead of being processed first.
- **`doc/claude/architecture/io.md` changed too.** The re-entrant drop and the pool were
  described there, not in `dataflow.md`, which gained one line.
- **Tests added beyond AC1 to AC6:** the pool sizing against the budget, and a backlog that
  outruns one drain pass (order kept, every block published or counted).
- **Static review (four blind readers, none with a compiler).** No compile or link error was
  found by reading and all the new tests were hand-traced to their expected values. Fixed from
  it: `StreamWorker::stop()` now calls `StreamProcessor::requestStop()` before it quits the
  thread, and the hold and the drain treat that like a pending teardown, because the queued
  teardown may never be delivered once the thread is quitting and the drain would otherwise
  run up to 256 held blocks inside the 5 s join; the `stream-blocks-lost` finding reads the
  source's title from the project model on the GUI thread, since the marshalling label helper
  spins a nested loop while the live worker list is being walked; the backlog test asserts the
  state after the first pass; a `static_assert` in `StreamWorkerPool.cpp` ties the pool floor
  to the dashboard ring; three briefs were corrected. Left as designed: a slot's storage is
  allocated on its first claim, which can now fall inside a stall, and stays until the link
  closes.
- **Size.** Net about +640 lines against the approved +394 (1.6 times) once the review fixes
  and their tests were in; the tests are +385 against +180. The size rule sent the spec back
  to `draft`; the maintainer accepted the diff at this size on 2026-12-22. It stays
  `in-progress` until a build has run the checks.
- **Not checked:** AC7 to AC10 need a build. The Problem Center text follows the checker's
  other findings and, like them, is not extracted by `lupdate` (a known gap, spec 0137).

## Open Questions

- Should a session file record how many stream blocks were lost while it was recording? The
  design leaves it out until spec 0138 has landed its schema change.
- Is 32 MB per stream source the right ceiling for pinned blocks, or should it scale with the
  machine's memory the way the frame pool's budget does?
