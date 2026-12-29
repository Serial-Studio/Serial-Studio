# Architecture — Data Flow, Threading & the Hotpath

> Part of the architecture corpus ([index](../architecture.md)). Read this file in full
> before touching anything on the Driver → FrameReader → FrameBuilder → Dashboard path.
> The most dangerous rules are also summarized inline in CLAUDE.md under
> "Threading & Hotpath — Non-Negotiable"; the `ss-hotpath` skill re-states them at edit time.

## Data Flow

Since spec 0051 M3 the frame pipeline runs on a dedicated **processing thread**
("FramePipeline", owned by `IO::PipelineHost`, a SessionContext module adopted between
FrameBuilder and FrameParser, before ConnectionManager). FrameReaders, the FrameParser engines
and the FrameBuilder all live there; the GUI thread only drains pooled `DataBlock`s and
structure snapshots from two SPSC rings on the display tick (`Dashboard::onDisplayTick`).

```
Driver  (driver thread OR main, depending on driver)
  │ HAL_Driver::dataReceived(CapturedDataPtr)           Auto → QUEUED to pipeline (chunk rate)
  ▼
FrameReader::processData  (pipeline thread — moveToThread at creation)
  │ appends to CircularBuffer (SPSC); tracks per-chunk timestamps;
  │ delimiter scan; extracted frames fill REUSED CapturedData pool slots
  ▼
PipelineHost::routeFrames  (pipeline thread, DirectConnection — same thread)
  ▼
FrameBuilder parse  (pipeline thread — moveToThread as the LAST composition-root step)
  │ parse → per-dataset transforms → mutate the pooled Frame slot
  │ Native + PlainText takes the span fast lane (trySpanLane), unchanged by spec 0055:
  │ the pooled Frame is now a STAGING BUFFER, not the published object
  ▼
BlockStager::stage  (spec 0055; FrameBuilder's m_stager)
  │ appends one row into the per-source open DataBlock (pooled slot, pre-sized
  │ columns — plain stores, no allocation); flushes at kFrameBlockSampleCap or
  │ when the display tick moved PipelineHost's flush epoch
  ▼
BlockPublisher::publish  (FrameBuilder's m_publisher)
  ├─ PipelineHost block ring (SPSC, 32) ──> Dashboard::onDisplayTick drain
  └─ if m_anyAsyncSink: ONE clone_block_trimmed copy shared by every sink
       CSV / MDF4 / Sessions / API / gRPC / MQTT / AudioExport / InfluxDB

Dense sources (audio, or streamLane=on) — spec 0055 D8
  Driver SampleBlock ──> StreamWorker thread (transforms, FFT ring, latest values)
    │ a block arriving while one is in flight is held and drained after it (spec 0139)
    │ blockReady(DataBlockPtr)   QUEUED to FrameBuilder::ingestStreamBlock
    ▼ (pipeline thread)
  the SAME BlockPublisher::publish tail as above

Structure travels separately
  FrameBuilder::ensureStructurePublished on pool-generation bump only (structure ring, SPSC, 32)
  ──> its own small ring, drained BEFORE the block ring each tick
  ──> Q_EMIT structurePublished(sourceId, frame) for the frame-shaped wires
      (API server, gRPC, MQTT) to rebuild what they serialize
```
## The Unified Block Lane (spec 0055)

There is ONE publication payload and ONE ingestion path. `DataModel::DataBlock` (`DataBlock.h`)
carries N samples of M datasets: per-dataset `values` (float64), optional `text` + per-sample
`numeric` flags, optional `rawValues`/`rawText` (the pre-transform twin MDF4's "(raw)" channels,
the session `blocks` table and spec-0044's parse-vs-transform classification all need; carried
only for datasets with a transform, computed datasets (spec 0085) and datasets with a value
decoder (spec 0108), every consumer reading the final value when `hasRaw` is false), and a
timebase that is either a uniform grid (`dt != 0`) or explicit per-sample offsets (`dt == 0`).

- **Parsing is unchanged and still per frame.** Delimiter scanning is inherently sequential; spec
  0055 changed only what happens *after* `applyDatasetValues*` returns. `trySpanLane` and the frame
  slot pool are untouched — the pooled `Frame` simply became the staging buffer.
- **Two caps, not one (D6).** `kFrameBlockSampleCap` (64) bounds the frame lane because its columns
  carry a display string per sample — `applyBlockValues` writes `dataset.value` into DataGrid and
  the API-serialized frame, and re-rendering that from the double changes what the user sees.
  `kStreamBlockSampleCap` (4096) bounds the numeric-only dense lane (D2).
- **The pipeline thread is the single producer for every sink (D8).** A stream worker owns no
  display ring and never touches a sink; it emits `blockReady` queued to the pipeline. Wiring a
  worker straight to a consumer would give that consumer's SPSC queue a second producer.
- **Sinks get a trimmed copy, the dashboard gets the pooled slot.** A queued sink must never hold a
  pool slot: its backlog would pin every slot, `claimBlockSlot` would return null, and staging
  would drop frames from the exports as well as the display.
- **Structure is not in the block.** It travels as a `StructureSnapshot` on pool-generation bumps,
  drained ahead of the block ring, so `Dashboard` reconfigures once per layout change — the
  per-frame `compare_frames()` walk is gone, not moved. A block whose generation does not match the
  layout on screen is stale and dropped; generation `0` means an unversioned producer (a stream
  worker) and gates on its source template instead.
- **Consumers that still publish frames** (API wire, gRPC, MQTT) keep one `DataModel::FrameTemplate`
  per source and stamp block values onto it via `apply_block_sample()`, so the wire is unchanged
  (D5) while the storage underneath is not.

### FrameBuilder's Lane Sub-objects (specs 0070, 0075)

`FrameBuilder` is a facade over member sub-objects, one class per `.h/.cpp` pair under
`core/Pipeline/DataModel/FrameBuilder/`. Three of them sit on the publish path, so a change to the lane
usually belongs in one of them rather than in the facade:

- **`DataModel::BlockStager` (`m_stager`)** owns everything between a parsed row and a finished
  block: the pooled block slots (`kBlockPoolSlots` 64), the per-source open entries (a flat
  vector that is never erased, so open/flush allocate nothing in steady state, spec 0085), the
  `kFrameBlockSampleCap` (64) and flush-epoch rules, and `flushAll()`. At bind it sets a column's
  `hasRaw` from `dataset_carries_raw()` (`DataBlock.h`, the ONE rule: transform, computed or
  decoded dataset), and the builder's writers mirror the raw twin through `mirror_raw_value()`
  under the same rule. It reaches the facade only
  through the four-hook `BlockStagerHost` interface (`noteStagingPoolExhausted`,
  `publishStagedBlock`, `announceStructure`, `stagingFlushEpoch`) — which is what lets
  `tst_frame_builder_staging` drive it against a stub host with none of FrameBuilder's link set.
  Every method is pipeline-thread only; that is what makes the pool's `use_count()==1` free probe
  exact and why none of this state carries a mutex or an atomic.
- **`DataModel::BlockPublisher` (`m_publisher`)** owns the fan-out: the dashboard hop through
  `PipelineHost::publishBlockToDashboard`, the cached `m_anyAsyncSink` flag
  (`refreshSinkFlag()`), and the ONE `clone_block_trimmed` copy every async sink shares. The sinks
  arrive as an injected `BlockPublisher::Sinks` struct the composition root resolves and binds
  through `FrameBuilder::bindBlockSinks()` (`ModuleManager.cpp`), so the publisher reaches no singleton of its own; it
  binds `FrameBuilder::m_maskSinks` by `const bool&`, the same bool `BlockStager` binds, so the
  two can never disagree about whether the sinks are masked.
- **`DataModel::ReplayIngest`** owns the replay column map and both replay cell writers with
  their shared value tail. Its writers are non-virtual on purpose: they run per dataset per
  replayed row, so the `BlockStagerHost` pattern's vtable hop would land in that loop; it takes
  the three facade members it needs by reference instead.

The **frame** slot pool (`m_framePool` / `DataModel::FramePoolPolicy`) is a separate, older thing
and it still exists: it is the per-source flat-table staging cache the span lane writes into
before `BlockStager::stage` copies the row out. `claimPoolSlot` still returns `kInvalidSlotIdx`
under saturation and the `notePoolExhausted()` + `make_shared<TimestampedFrame>` heap fallback is
still the path a flat-out producer with a slow consumer takes. What is gone (spec 0075 A6) is the
memory-budget machinery around it:
<!-- claim-verify off -->
`kFramePoolBudgetBytes` and `refreshFramePoolBudget` no longer exist, and
`FramePoolPolicy::applyMemoryBudget` has no production caller. `FrameBuilder` no longer has a
`frameChanged` signal either.
<!-- claim-verify on -->

### The Quick Plot Lane (spec 0106)

Quick Plot has no project: `FrameBuilder::parseQuickPlotFrame` hands each line to
`DataModel::QuickPlotBuilder`, which owns the lane's state and field scratch, and stages the result
through the same `BlockStager` as the project lanes. ONE tokenizer serves both the live lane and the
`line_values` Built-In template: `DataModel::LineFormat` (`core/Pipeline/DataModel/Scripting/LineFormat.h`)
detects a line's shape (separator comma, semicolon, tab or runs of spaces, a decimal comma,
`name:value` pairs, unit suffixes, a slash-star wrapper) and tokenizes it into bounded
`QByteArrayView` fields; `JsonLeafScanner` flattens a one-line JSON object into numeric leaves in
text order (`QJsonObject` sorts keys, so it is never used on this path). Save as Project
(`QuickPlotProject::build`) emits `delimited` for an unwrapped plain comma stream and `line_values`
with the detected format otherwise, so the saved project parses what the dashboard showed by
construction. A second splitter anywhere on that path makes the two diverge.

- **State machine (`QuickPlotFormatState`).** Unestablished: a line qualifies when at least half
  its fields are numeric; the first qualifying line fixes the format and builds the channel
  registry (names or positions, plus the unit read once); a non-qualifying line is the header
  candidate, accepted at establishment only when it is all text with the same field count.
  Established: `observe` returns `Text` (no numeric field, stage nothing), `Rebuild` (a new name or
  JSON path, a positional field-count change, or the ONE re-evaluation that fires when the fixed
  format yields no number but a fresh detection qualifies) or `Apply`. Detection never runs per
  line otherwise, and the caller rebuilds only through `invalidateFramePool()` + `build()`.
- **Values.** `QuickPlotBuilder::applyFields` writes dataset strings in place and never allocates.
  A present text field writes its text with `isNumeric` false and NaN; a missing field writes ONLY
  NaN and leaves the flag and text as they were, because `!isNumeric && !value.isEmpty()` is the
  multi-plot's text-channel test and the data grid re-formats on a flag or text change, so the gap
  neither hides a curve nor re-renders a row. The time rings and `push_ring_tail` skip the NaN. A
  text line in a positional comma stream used to be a one-field frame that rebuilt the dashboard
  twice; it now stages nothing.
- **Replay and audio pin.** `m_playerOpen` routes rows through `observeReplayRow` (the RFC-4180
  cells under the byte-level `toDouble` grammar) and the audio template through `pinPositional`;
  a pinned state never detects, so playback behavior is unchanged.
- **Asserts.** The lane's TUs are outside the `hotpath-assert-scope` allowlist and use
  `SS_ASSERT` with a recovery; `FrameBuilder.cpp` keeps `SS_ASSERT_HOTPATH`.
- **Tests.** `tst_line_format` (grammar and scanner), `tst_quickplot_format_state` (the 35-stream
  corpus, 4 rebuilds), `tst_quickplot_roundtrip` (saved project equals live parse),
  `tst_quickplot_project` (which template Save as Project emits).

### Device Declarations (spec 0111)

A device may describe its own dashboard in one `#ss1{...}` line: compact project JSON whose
strings escape every character that could start a number, so under any 0106 separator no token of
it parses as a value.

- **Prefix before detect.** `parseQuickPlotFrame` tests `DataModel::isDeclarationLine` (one
  first-byte compare) BEFORE `observe`, live only (`!m_playerOpen`). `line_values` returns no
  frame for the same lines, so the saved project ignores the boot declaration exactly as the live
  lane does. A declaration that reached the detector would establish a format or a header.
- **The declared pin.** `QuickPlotBuilder::declare` parses once per content
  (`DeclarationState` keeps the last line); on `Rebuild` it calls `QuickPlotFormatState::pinDeclared`,
  and the caller rebuilds through `invalidateFramePool()` + `build()` like every other lane rebuild.
  A pinned state never detects. `reset()`, `pinPositional()` and the replay pin call
  `forgetDeclaration()`, so an identical line declares again after a reconnect. A live session
  decodes declared formats in `applyField`, as the saved project's parse would.
- **Binary sessions.** A declared `packed_struct` source publishes `Core::Bus::DeclaredFraming`
  (declaration rate, from the pipeline thread). `AppState::applyDeclaredFraming` honors it only in
  Quick Plot with the link up and re-announces the frame config, so the reader is recreated on the
  usual path. Frames then go to `QuickPlotBuilder::applyPacked`, and a re-declaration that the
  binary reader cannot frame is posted by the watch through `FrameBuilder::submitDeclarationLine`
  (fire-and-forget, never a blocking hop). The watch scans text Quick Plot sessions too: a binary
  device declaring before the app knows it is binary glues the line to the tail of its last frame
  (packed values hold `0x0A` bytes), which the line lane's first-byte test misses. Both paths may
  offer the same line; `DeclarationState` drops the repeat, so it rebuilds once.
- **Project File mode.** `DataModel::DeclarationWatch` (a `ProjectModel` sub-object, a raw-byte
  tap, GUI thread, chunk rate) compares the prefix in place before copying a byte, so `#` frames
  cost one search each. It parses through its own `DeclarationState` (once per content, the same
  one-second hold), compares `wireProjection` with the loaded project on a coalescing timer, and
  offers a differing one as a new unsaved project (`adopt`) or dismisses it per project and
  content (`keep`). A disconnect forgets it, since the next link may be another device; the
  loaded file is never touched, and the watch is inert in a sealed session.
- **One vocabulary.** `app/rcc/properties/declaration.json` plus the `wire` flag on every
  `dataset.json` property generate `DataModel/Generated/DeclarationVocabulary.h` and the three
  library vocabularies under `firmware/` (`generate-property-registry.py`). A hand-typed key list
  in the app or a library drifts silently: the device declares a key the app drops.
- **Tests.** `tst_device_declaration` (parse, caps, controls), `tst_declaration_inert` (no
  0106 detector or pre-0111 app takes a declaration as data), `tst_declared_roundtrip` (saved
  project equals live values), `tst_packed_struct`; the golden pairs in `firmware/tests/golden`
  are shared with `firmware/tests/check_golden.py`.

### Value Decoders in the Value Tail (spec 0108)

A dataset's `format` (fixed point, bit field, scale) is decoded on the pipeline thread by
`DataModel::decode_dataset_in_place()` (`core/Core/DataModel/ValueDecoder.h`, header-only,
allocation-free: the decoded number is re-rendered with `std::to_chars` into a stack buffer and
`assign_utf8_in_place`). Every value tail of `FrameBuilder` calls it with an "at this stage" flag:
a channel dataset decodes after the numeric parse, `mirror_raw_value()` and the raw capture, and
BEFORE its transform; a computed dataset decodes the transform's result. So the raw twin stays the
wire value and `dataset_carries_raw()` gains its third case instead of a second rule. A text token
is left alone. The stream lane cannot see a dataset, so `IO::StreamChannelConfig` carries a
detached `DataModel::ValueDecoderSpec` (copied in `StreamConfigBuilder.cpp`) and
`StreamProcessor` decodes each block's samples before the block or per-sample transform. A dataset
without a decoder pays one `format != 0` compare. Labels and the hexadecimal / binary notation are
NOT here: they are presentation, resolved on the GUI thread by `DataModel::ValueFormat`, so no
block, export or Historian row ever carries a label. Benchmark row `native(numeric, decoded)` is
ungated and prints the decoder's cost beside `native(numeric)`.

### Built-In Dataset Filters (spec 0133)

A dataset's `filter` (a catalog id) and `filterParams` (numbers only) name a compiled filter from
`core/Pipeline/DataModel/Filters/`: 17 `FilterDescriptor` rows (`datasetFilters()`), each making an
`IDatasetFilter` whose state is sized once. The bodies sit under `#ifdef BUILD_COMMERCIAL`; a GPL
build has an empty catalog. `FilterChannel` wraps one filter with a `RateEstimator` (quarter-second
windows of at least eight samples; a retune after four windows more than 5 % off), passes a
non-finite input through and passes everything through until a rate-tuned filter knows its rate.

- **Frame lane:** `DatasetFilterBank` is a `FrameBuilder` sub-object. `build()` runs in
  `applyProjectSnapshot` BEFORE `invalidateFramePool()` and stamps the runtime field
  `Dataset::filterSlot` on the template frame, which is what every pooled slot and source frame is
  copied from; a slot stamped later would never reach them. The value tails call
  `m_filters.filter(dataset, timestampMs)` after the transform, behind one `filterSlot >= 0`
  compare, and the number is re-rendered in place with `render_number_in_place`: no allocation,
  no lock. The final-value replay skips it, so playback never runs a filter.
- **Reprocess passes** (`reprocessDatasetValues`) call `refilter()`: a channel-fed dataset takes
  the value its filter last produced and is NOT stepped again; a computed dataset's recomputed
  value is a new sample and steps. Stepping a channel-fed filter there would feed it one sample
  several times a frame.
- **A skipped change-driven transform still steps its filter**, through `repeatSkippedFilter()`,
  which also publishes the moved value to the table store and the expression slots. A live lane
  repeats per frame; a reprocess pass repeats computed datasets once per stamp. Without it a filter
  stops partway to a value that stands still, and a transform reading `datasetGetFinal` keeps a
  believable old one (2026-12-16: a loop that opened read 5.2 mA for good).
- **A text value starts the filter over** (2026-12-23): `filter()`, and `refilter()` for a computed
  dataset, call `FilterChannel::restart()` once per run of text values. It clears the filter's
  state and keeps the tuned rate, so the number after a "Disconnected" is a first sample, filtered
  at once, and never a blend with the values from before the text. A NaN still passes through
  without touching the state, and a channel-fed dataset restarts nothing in a reprocess pass,
  whose copy can hold an old text.
- **Stream lane:** `StreamChannelConfig` carries `filter`/`filterParams`; `StreamProcessor` builds
  the channel in its constructor, tunes it once from the block's rate and steps the scratch
  samples after the transform and the timeout fallback.
- **Lifetime:** `onConnectedChanged` resets the bank; a project edit rebuilds it.
- **Entitlement:** a filter is Pro content in `SerialStudio::proContentSummary`, so the connect
  gate refuses it; nothing on the pipeline checks a licence.
- **Diagnostics are pulled:** the `script.filter` checker reads the project on the GUI thread and
  pulls `FrameBuilder::filterBank().problems()` through `invokeOnBuilderThreadBlocking` at 1 Hz;
  the stream lane exposes `StreamProcessor::filterFailureCount()`.

Benchmark row `native(numeric)+filters` (a second-order low-pass on every dataset) is gated at
`min-fps` in a commercial build and joins the allocation gate.

### The Session Boundary (spec 0075 A2)

Recording sinks close on **`FrameBuilder::sessionBoundary(bool connected, bool paused)`**, not on
`connectedChanged` / `pausedChanged`. `emitSessionBoundary()` runs `m_stager.flushAll()` and
*then* emits, and the order is the contract: the flush's SPSC enqueues happen-before the queued
signal, so each sink's `close()` drains the samples staged while its file was open instead of
finding the file gone and opening a second one for the tail. Both edges route through it —
`onConnectedChanged` and the new `onPausedChanged` (which reads `PipelineHost::paused()`, the
pipeline's own mirror, never ConnectionManager, which the GUI thread owns). It is session-edge
rate, never per frame. `CSV::Export`, `MDF4::Export` and `Sessions::Export` all subscribe to it.

A related bracket: a `syncFromProjectModel` that arrives while the pipeline is **parked** (an
apiCall from a parser or transform script) is held in `m_deferredProjectSnapshot` and applied when
`PipelineHost::parkedOnGuiChanged(false)` closes the bracket — **posted, never inline**, because
applying it inline would run inside the script call that parked the pipeline, mid-frame, where
`applyProjectSnapshot` clears `m_frame` under a live dataset pass.

### Cross-thread marshal protocol (spec 0051 M3)

The pipeline is single-threaded internally; the thread boundary is crossed only by:

- **GUI → pipeline commands**: FrameBuilder/FrameParser public mutators self-marshal
  (`invokeOnBuilderThreadBlocking` / `IO::PipelineHost::runOnObjectThread`). GUI-side
  waits spin a QEventLoop so the GUI keeps serving the pipeline's own blocking apiCall
  dispatches — never a plain BlockingQueuedConnection from GUI to pipeline (deadlock),
  with ONE exception: the player replay lanes (`replayChannels*`) use plain
  BlockingQueued because transform engines are torn down during replay, so no apiCall
  cycle can exist and the borrowed span/text pointers must stay alive.
- **pipeline → GUI reads**: `runOnGuiThreadBlocking` snapshots GUI-owned state
  (ProjectModel sources/groups/tables). Plain blocking is safe by protocol: the GUI
  never plain-blocks on the pipeline. `resolveDecoderMethod` never reaches ProjectModel —
  it reads the builder-local `m_frame.sources` snapshot + `m_projectDecoderMethod`,
  refreshed on `ProjectModel::sourceChanged`.
- **apiCall from pipeline engines** (parser/transform scripts): dispatches to the GUI
  via BlockingQueued with the parked-flag bracket
  (`PipelineHost::setPipelineParkedOnGui`); while parked, GUI-side marshals run inline
  against the quiescent pipeline — exactly the old single-thread mid-frame semantics.
- **Table store**: single-writer on the pipeline thread. Every external access path
  (Lua closures, TableApiBridge JS methods, API datatables verbs, the 1 Hz session
  snapshot) marshals to the builder thread; GUI-side script engines pay the hop only
  at command/paint rate.
- **Headless/benchmark bootstraps never move the builder** (they skip
  `setupCrossModuleConnections`), so the spec-0044 verifier and `--benchmark-hotpath`
  stay single-threaded by construction and every marshal hits its same-thread fast path.
- **The in-app benchmark dialog borrows the same property in a live session**: it drives
  the pipeline with plain synchronous calls from the GUI thread, so
  `BenchmarkRunner::beginSession()` takes FrameBuilder/FrameParser onto the GUI thread and
  `endSession()` hands them back. Run is blocked while a device is connected or a recording is
  open (any other producer both pollutes the rows and, for a live device, reaches a builder that
  no longer lives on the pipeline thread). The session is `ephemeralSession` +
  `setSettingsPersistent(false)` throughout and `abortSession()` runs on `aboutToQuit`, so a quit
  mid-run persists none of the synthetic project, forced-on exporters, or 10 s plot range.

## The Two Republish Lanes (spec 0064)

A dataset fed from a data table rather than from parsed channels has **one** publication path: the
synthetic refresh. A parser that returns an empty dataset list never stages a row (`parseProjectFrame`
skips an empty channel list), so nothing else ever publishes those datasets. Two callers drive that
refresh and they are not interchangeable:

| Caller | Call | Sinks |
|--------|------|-------|
| Control script / `dashboard.tick` | `dashboardTick()` -> `republishFrames(exportLane())` | **fed** |
| `dashboard.reprocess`, watchdog renders | `reprocessFrames()` -> `republishFrames(dashboardLane())` | masked |
| `refreshStreamDrivenFrames()`, UI tick while a stream source produces | `republishFrames(dashboardLane())` | masked |

Both lanes run `reprocessDatasetValues()`, which honors the change-driven skip. **They must not
share one "already republished" mark.** They did until spec 0064, and the result was that any
active stream-lane source drove the masked lane on every UI tick, consumed the change-driven
transform clock, and left the export lane seeing `changed == false` — so the dashboard updated
live while every recording sink got nothing. A 635-dataset project recorded 4 channels; the 4 were
the only ones not fed from tables.

`DataModel::RepublishGate` (`RepublishGate.h`, header-only so the rule is unit-testable without
FrameBuilder's link set) keeps the lanes apart:

- **any** lane observing a change calls `noteChanged(key)` — a masked pass is exactly what leaves
  the sinks stale, so it marks them dirty rather than clearing the obligation;
- the dashboard lane keeps the cheap "changed, or never published" rule;
- the export lane asks whether the **sinks** are behind (`sinkDirty`), not whether this pass saw a
  change;
- only an export publish clears the mark.

Never gate an export publish on "did THIS pass see a change". Since spec 0095 a pass holds one
`DataModel::RepublishLane`, issued by `RepublishGate::dashboardLane()` or `exportLane()`: its
`feedsExports()` drives the gate questions and the sink mask alike, and the gate's bool-taking
methods are private, so a pass can no longer ask with one lane and record with the other.

`tst_republish_lanes` pins the asymmetry; `tests/integration/test_export_replay_fidelity.py`
reproduces the original failure end-to-end with no hardware (parser returns no datasets,
`dashboard.reprocess` stands in for the stream lane).

## Timestamp Ownership — Source Owns Time

Timing is stamped at the driver boundary and preserved downstream. Do not re-stamp in
export or report workers.

- `IO::CapturedData` (`HAL_Driver.h`): `data` (`QByteArray`, inline COW — no second
  `shared_ptr` indirection), `timestamp` (steady_clock), `frameStep` (ns cadence),
  `logicalFramesHint`. `CapturedDataPtr` is the hotpath transport. The hint is timing only; a
  chunk is cut into frames by the reader's configuration. For a CAN source
  (`FrameConfig::recordFraming`, set from the source's bus type) the No Delimiters lane walks the
  self-describing records of `Core/IO/CanWire.h` and enqueues one frame per bus frame (spec
  0132); a chunk that is not a whole sequence of them stays one frame.
- Drivers publish via `HAL_Driver::publishReceivedData(...)`. When cadence is known, fill
  `frameStep`; when backdatable (e.g. audio: `timestamp = now - step * (totalFrames - 1)`),
  do so. Never emit timing-free `QByteArray`.
- When a driver hops to the main thread (`QMetaObject::invokeMethod`, queued connection),
  capture `SteadyClock::now()` **before** queueing and pass it to `publishReceivedData`.
  Default-constructed timestamps fire on the receiving thread — silent bug.
- `FrameReader` is a splitter, not a clock: `appendChunk` records `PendingChunk
  { nextFrameTimestamp, frameStep }`; `frameTimestamp(endOffsetExclusive)` walks pending
  chunks and advances each chunk's clock by `frameStep` per logical frame.
- `FrameBuilder` interpolates only when one captured chunk expands into N parsed frames:
  publishes at `data->timestamp + step * i`.
- Export workers use `FrameConsumerWorkerBase::monotonicFrameNs(frame->timestamp, baseline)`
  as a strictly-increasing safety net against same-ns collisions on coarse clocks (Windows
  `steady_clock` ~15 ms). Not the source of truth.
- **The tie-break is PER SOURCE** (`FrameConsumerWorkerBase::monotonicSourceNs(sourceId, ns)`,
  backed by an `std::unordered_map<int, qint64>` cleared by `resetMonotonicClock()`). One global
  last-offset let a fast source ratchet a slow one's timestamps forward, so two sources recorded
  into one file no longer shared a clock (spec 0075 B1). A **uniform-grid** block never takes the
  tie-break at all: its offsets are exactly derived (`t0 + i * dt`), and bumping them would
  falsify the grid. Only an irregular block's `t0 + times[i]` passes through
  `monotonicSourceNs`. `tst_csv_export_times` pins these cases.
- Debug order when timing looks wrong: driver stamp → `CapturedData` propagation → FrameReader
  split → FrameBuilder fan-out → export/report. Never patch PDF/Chart.js first.

## Threading Rules — DO NOT VIOLATE

| Component | Rule |
|-----------|------|
| `PipelineHost` | GUI-affine module owning the processing `QThread`, the dashboard SPSC ring and the atomic mode/paused/connected/dashboardAccepting mirrors. Joined in `ModuleManager::stopFrameConsumerWorkers()` right after the annunciator audio and the stream workers stop (bounded 5 s wait, warn-and-abandon on a hung Fast-mode script, R21) with FrameBuilder/FrameParser `prepareShutdown()` queued ahead of quit() so script engines die on their own thread. |
| `FrameReader` | **Pipeline thread** (configured on GUI before `moveToThread`, then registered via `PipelineHost::registerFrameReader`). Recreate via `ConnectionManager::resetFrameReader()` / `DeviceManager::reconfigure()` — the old reader's deleteLater executes on the pipeline loop. **Never add mutexes.** Single-delimiter uses KMP; multi uses `CircularBuffer::findFirstOfPatterns()` (single-pass, stack array ≤8). The fifth extractor, `readFixedLengthFrames()` (Fixed Length, spec 0103), cuts `N` bytes per frame and finds the header byte with the wrap-aware `CircularBuffer::findMaskedByte()`. Preserves driver timing via `PendingChunk` spans. |
| `CircularBuffer` | **SPSC only.** Producer/consumer are both the pipeline thread (processData appends and scans). Never MPMC. |
| `FrameBuilder` / `FrameParser` | **Pipeline thread** after the composition root's final `relocateProcessingObjects()` step. All external mutators self-marshal; the parse path is plain same-thread calls. Ownership moves only through `PipelineHost::moveProcessingObjectsTo()`, which releases every script engine on the outgoing thread and rebuilds them via `readCode()` on the new one — a `lua_State` / `QJSEngine` used off its creating thread corrupts the QV4 heap (crashed the in-app benchmark's JS phase, 2026-08-12). |
| `Dashboard` | **GUI thread only.** Ingests pooled `DataBlockPtr`s (and `StructureSnapshotPtr`s from the separate structure ring) from PipelineHost on the display tick (`onDisplayTick`). |
| Export workers | Lock-free enqueue from the pipeline thread (single producer); batch on worker thread. Consume the single detached `clone_block_trimmed` block copy (NOT the pooled slot), so a slow worker's backlog can't pin the pool. The threshold trigger is coalesced: `markFlushPosted()` / `clearFlushPost()` (an `std::atomic<bool>` on `FrameConsumerWorkerBase`, cleared at `processData` entry) means ONE pending `processData` event per drain cycle instead of one `QMetaCallEvent` allocation per enqueue past the threshold, and a consumer with a second SPSC lane shares that trigger through `noteSecondaryEnqueued(pending)`. A full queue discards the item and counts it in `queueOverruns()` (spec 0144): one relaxed increment on the branch that already failed, pulled at 1 Hz by the session's loss sample and the `recorder-blocks-lost` finding, never signalled from the drop site. |

**In-pipeline signal hops must be `Qt::DirectConnection`.** A queued connection between two
pipeline-thread objects costs a `QMetaCallEvent` alloc + event-queue insertion per emit; at
10+ kHz that fills FrameReader's 65536-slot queue faster than the consumer drains and
trips `Frame queue full -- frame dropped`. GUI↔pipeline traffic is chunk/command/tick rate,
never per-frame signals. Known frame-path sites:

- `FrameReader::readyRead → PipelineHost::routeFrames` (explicit Direct, same thread)
- `routeFrames → FrameBuilder::hotpathRx*` (plain call)
- `FrameBuilder → PipelineHost dashboard ring` (SPSC enqueue, no signal)
- `DeviceManager::rawDataReceived → ConnectionManager::onRawDataReceived` (Direct, GUI raw path)

## Cached Hotpath Flags

The hotpath reads **cached** flags, never live getters. A cached hotpath flag is, by definition,
a `DataModel::Cached<T>` member (spec 0095 M1): it cannot be declared without registering its
derivation with its owner's `CachedFlagChecker`, which re-derives every flag at 1 Hz on the
owner's thread and, when a mismatch survives two consecutive checks, reports it once, aborts a
debug build and repairs through the owner's refresh path. The registered flags are FrameBuilder
`m_playerOpen`, `m_captureDatasetValues`, `m_captureLatestFrame`, `m_changeDriven` and
`m_operationMode`, BlockPublisher `m_anyAsyncSink`, and Dashboard `m_streamAvailable` (whose
checker also audits the `PipelineHost` dashboard-accepting and operation-mode mirrors). The
frame-builder derivations live in `BuilderFlagAudit`, and the refresh slots assign from the same
helpers. A plain `bool` used as a cache is invisible to every tool, so never add one.

A new input to any of them must wire its change signal to the matching
cache refresh (`updateStreamAvailable` / `BlockPublisher::refreshSinkFlag` / the player lambdas) or
the cache sits stale until the 1 Hz audit repairs it, and that repair report is a bug. `m_playerOpen` is the cache the two per-frame
`isFinalValuePlayerOpen()` calls became (spec 0075 A5); the two getters are byte-identical
implementations, which is what makes that substitution exact rather than approximate. **Two-thread refresh rule (spec 0051 M3):** FrameBuilder's
refresh slots are pipeline-affine, so their connections auto-queue from GUI emitters —
that is correct and cannot be "fixed" back to Direct: refreshes are FIFO in the pipeline's
event queue, so they can lag in-flight frames by queued hops but can never be torn or
lost. Dashboard-side (`m_streamAvailable`) stays GUI-affine with Direct wiring, and it
pushes the `PipelineHost::setDashboardAccepting` atomic mirror the publish gate reads.
PipelineHost's own mode/paused/connected mirrors are written Direct on the GUI thread at
transition rate. `streamAvailable()` also
carries the spec-0040 mirror input: a leading `[[unlikely]]` read of
`API::MirrorSession::mirroring()`, deliberately a plain module-static bool (never a
`MirrorSession` construction — the getter runs inside Dashboard's ctor); see
[mirror.md](mirror.md).

- `m_changeDriven` (project property `changeDrivenTransforms`, opt-in/off by default) skips a
  virtual dataset's transform when none of its captured read-set slots changed since its last
  run (per-slot version vs `DataTableStore::writeClock`); refreshed in
  `refreshDatasetCaptureFlag`. "Changed" means value change, not write: the store's
  computed-register write paths treat an identical value as a successful no-op and skip the
  version bump, so a parser rewriting the same value every frame doesn't defeat the skip.
- `m_captureLatestFrame` (control script running or API server on) gates the latest-frame
  capture behind `io.getLatestFrame`: it retains one `CapturedDataPtr` per source (the
  FrameReader pool probe skips pinned slots) plus the channel tokens — keep it gated and
  allocation-free.
- `m_captureDatasetValues` (spec 0086) mirrors every dataset's raw/final value into the
  `DataTableStore`. Its inputs, all re-derived in `refreshDatasetCaptureFlag` on the existing
  dirty/epoch path: `TransformCompiler::referencesTableApi()` (the shared library and every
  transform scanned by `TableApiScan::referencesTableApi` at compile time),
  `FrameParser::anyEngineReferencesTableApi()` (each engine scans its script in `loadScript`,
  refreshed by the engine-epoch bump), and `m_externalTableUsers`, the counter
  `acquireTableApiUser()` increments (every `injectTableApi*` goes through it, and so does
  `ControlScript::startWorker()` for a script that names the table API: its reads go through the
  API's GUI snapshot, not an engine of its own) and `releaseTableApiUser()` decrements, both as
  queued posts, never waits: `runOnObjectThread` skips its functor when the caller's loop was
  unwound by `QThread::quit()` (a stream worker stopped mid-inject), which lost the arm while the
  worker's flag said armed, and the release then hit zero (2026-09-12). Builder FIFO orders a
  thread's release after its own arm (`TableApiUserLease` is the RAII form). The counter belongs
  to the lease holders and is never reset by a project snapshot. Nothing else arms it: an engine
  that merely has the helpers installed
  (`NamesOnly`) does not. The mirror write is slot-addressed (`datasetSlots()` once per dataset,
  `setDatasetRawAt` / `setDatasetFinalAt`) and copies the string with `assign_string_in_place`,
  so a steady frame shape mirrors without a heap operation (`tst_table_snapshot_channel`).

## Diagnostic Counters — Pulled at 1 Hz (spec 0033)

The problem center reads link and script health from **plain counters polled on
`Misc::TimerEvents::timeout1Hz`**, never from a per-frame signal. The frame path only
increments; nothing on it emits, allocates, locks, or calls into `Misc::ProblemCenter`.

- **`FrameReader`** (pipeline-thread, SPSC — plain `quint64`, no atomics): `m_bytesIn` (chunk size
  in `processData`), `m_framesExtracted` (next to the existing `noteDroppedFrame` accounting in
  `enqueueCaptured` and the `NoDelimiters` branch), `m_checksumErrors` (inside the existing
  `ValidationStatus::ChecksumError` branch), and `m_totalOverflowBytes`, accumulated inside the
  existing `if (overflow > 0)` guard immediately before `resetOverflowCount()` — which
  previously destroyed the number. `resetDiagnosticCounters()` clears all four. The per-failure
  checksum hex dump is throttled to the same 5 s pattern `noteDroppedFrame` uses.
- **`DataModel::TransformCompiler`** (FrameBuilder's sub-object): `m_transformErrors` increments in the existing transform-error branches;
  `m_lastTransformError` / `m_lastTransformDatasetUniqueId` are assigned **only on a dataset's
  FIRST failure since the last engine rebuild** (`m_errorNotedDatasets`), so several datasets
  failing on every frame allocate one message each in total — a last-writer rule re-materialized
  the string per failing dataset per frame as they ping-ponged (`noteTransformError`, `SS_COLD`;
  spec 0088 review follow-up).
- **`DataModel::ShortFrameWatch`** (`FrameBuilder/ShortFrameWatch.h`, spec 0088 R5): per-source
  max configured frame index vs the delivered-token watermark, written with one compare+store at
  the three parse call sites (span, cell, list lanes). Single pipeline-thread writer over fixed
  storage with the count published last; `FrameBuilder::shortFrameStats()` reads it torn-benign
  for the 1 Hz `link.statistics` checker (`reportShortFrames`, finding key `short-frames`). Watermarks are session-monotonic, reset on connect,
  mode change and project sync.
- **Reading them.** `IO::PipelineHost` owns the readers (spec 0077); `ConnectionManager::
  linkStats()` forwards to `IO::IIngestBinder::linkStats()`, which the host answers by summing the
  per-device counters into an `IO::LinkStats` POD — the struct lives in
  `core/Core/IO/LinkStats.h`. It is called from the 1 Hz tick only — no caching, no signal, no call site on the frame path. Script health
  comes from `FrameParser::scriptStats()` (per-source engine counters) and `FrameBuilder::
  parsedFrameCount()`. The stream lane's own timeout counter (`StreamProcessor::
  transformTimeoutCount()`) is pulled the same way: a JS transform that overruns its budget
  restores the raw samples and increments, it never signals.

**A `FrameReader` is recreated, not reused** (`resetFrameReader()` / `DeviceManager::
reconfigure()`), so the counters restart at zero on every connect and config change. The link
checkers therefore work on **deltas against the previous sample and treat any decrease as a
reset**, never on absolute totals. Finding text is bucketed ("more than 1,000") so it stays
stable while the condition is stable — a live count in the string would reset the panel's model
once per second.

None of these counters is an input to a cached hotpath flag, and none of them gates frame
processing.

## Parse-Load Governor (spec 0051)

`FrameBuilder` owns one `DataModel::ParseBudget` (header-only, `core/Core/ParseBudget.h`,
spec 0076): parse time is
charged **per source** into EWMA duty estimates (leaky integrator, tau 250 ms) plus a shared
total. While total duty stays under 90% of one core nobody is thinned; past it, only sources
above their fair share (`0.90 / active sources`) are decimated — every Nth frame processed, N
proportional to the overrun, recovering continuously as the EWMA decays. There is no fixed
window, no global latch, and no message box: a light source can never be starved by a heavy
one. Diagnostics follow spec 0033 — `parseLoadSnapshot()` / `parseBudgetThinning()` are pulled
by the 1 Hz `link.statistics` checker (`Misc/Problems/LinkCheckers.cpp`, banded text) and the
Dashboard taskbar badge poll; nothing on the frame path signals, allocates, or locks.
`setParseBudgetEnabled(false)` (benchmark) bypasses both the skip gate and the accounting.

## Replay Ingestion (spec 0020)

ProjectFile replay does not travel the byte pipeline: players call
`FrameBuilder::replayChannels(sourceId, channels, recordedTs)` with already-split cells, and
`publishReplayValues` fans out to the dashboard (pooled slot) plus API/gRPC observers only —
**recording sinks never see replayed frames**. While a player is open, transform engines are
destroyed and `m_captureDatasetValues` is forced off (`refreshDatasetCaptureFlag` gates on
`!m_playerOpen`); the player `openChanged` lambdas set `m_captureFlagsDirty` on both edges and
recompile transforms on close. Scrubbing bulk-fills plot rings via
`Dashboard::bulkLoadPlotWindow` (rings only, plot clocks reset, times normalized to end at 0);
a debounced settle pass replays the exact trailing window through `replayChannels`.

## Hotpath Benchmark — The 256 kHz CI Gate

256 kHz is a CI gate, not a slogan. `--benchmark-hotpath` (`Benchmark::HotpathBenchmark`) drives the
real parse pipeline in-process — `FrameReader` extraction → `FrameBuilder` → frame parser →
per-dataset transforms → Dashboard — against a project loaded programmatically via
`ProjectModel::loadFromJsonDocument`. **Ten runs are gated**, all tiered off `--min-fps` (default
256000) so a `--min-fps 1` PGO training run stays effectively ungated: **data-pipeline** at 4x
(1.024 MHz; `runDataPipeline` — `FrameReader` extraction only, no parse; `HOTPATH_DATA_FPS`),
**Native numeric** at 4x (1.024 MHz; Built-In `delimited` template,
`HOTPATH_NATIVE_FPS`), **Native mixed** at 2x (512 kHz),
**Lua numeric** at `min-fps` (256 kHz), **JS numeric** at half (128 kHz), **Lua mixed**
(numeric + string columns) at half (128 kHz), **JS mixed** at a quarter (64 kHz), **`native(numeric)+filters`** at `min-fps` (commercial builds; spec 0133), and two
**consumer-path floors** at half: **`lua+exporters`** and **`lua+dashboard`**. The seven parser
tiers disable the `FrameBuilder` parse-budget guard (the spec-0051 fair-share governor, which a
100%-duty benchmark would engage) via `setParseBudgetEnabled(false)` and run **no** exporters or
dashboard, so they measure pure parse capacity. The two floors deliberately do not: they exist so
a consumer-path collapse cannot ship silently, and they are set at 0.5x rather than at a tier
because their consumers cannot drain faster than a flat-out producer, so the slot pool saturates
into the heap-fallback path by design. Numeric runs drop both the 3 string chunk columns and the
string datagrid group from the project; mixed runs keep them. The synthetic chunk is built once
*before* the timed loop (string columns included), so chunk/string construction never contaminates
the measurement. The exit code (and `HOTPATH_PASS`) is nonzero if *any* gated run misses its tier.
Everything after those nine is ungated and exists for PGO training and code-path coverage: the
`lua+dashboard(off)` isolation row that produces `HOTPATH_DASHBOARD_INGEST_COST`, an
engine x {numeric,mixed} x {exporters,dashboard} coverage matrix, and the stream-lane phase
(`HOTPATH_STREAM_*`). The dashboard rows load an all-widget-types project and set
`HotpathBenchmark::active()` (which `Dashboard::streamAvailable()` honors so headless frames are
accepted with no live device). Each run lasts until both
the `--benchmark-frames` floor (default 1M) and the `--benchmark-seconds` window (default 10) are
met. Throughput = `FrameBuilder::parsedFrameCount()` / elapsed; `--benchmark-output FILE` mirrors
the report to a file (default: stdout only). `ci.yml` (the only workflow that benchmarks) runs it per push/PR
as a hard gate on the PGO-optimized binary. Don't regress the parse hotpath. (The `ss-hotpath` skill, invoked before
a hotpath edit, re-states this check.)

**Allocations per frame (spec 0084).** Every run row also carries an `Alloc/frame` column and a
`HOTPATH_<ROW>_ALLOC_PER_FRAME=` key: heap allocations made by the benchmark thread inside the
timed loop, per parsed frame, with the event-loop pump subtracted and the captured chunk built
once before the loop so the harness itself contributes nothing. The count is mimalloc's main-heap
aggregate (`mi_heap_stats_get(mi_heap_main())`): the reading thread merges its counters in, other
threads only when they exit or read statistics, so the Native rows, which run before any script
engine, watchdog or exporter thread exists, count the benchmark thread alone. It exists only in a
build configured with `-DSS_ALLOC_STATS=ON`
(`cmake/MiMalloc.cmake` compiles mimalloc with `MI_STAT=2` and defines `SS_ALLOC_STATS`); any
other build prints `n/a` and `HOTPATH_ALLOC_GATE=n/a`. CI turns the option on for both PGO
configures, so the gate fires twice: on the `--min-fps 1` training run, and again on the
256 kHz gate run against the optimized binary. Either way the Native numeric and Native mixed
rows must read `0`, or `HOTPATH_PASS` is `0` and the step fails. The two stages have to match:
a flag that changes mimalloc and the benchmark TU under GENERATE but not under USE makes the
compiler discard that part of the profile, so the shipped binary carries mimalloc's statistics
bookkeeping as the price of an exact profile. Script lanes print their count and are never
gated on it.

**Width (`--benchmark-channels N`, default 8).** Sets the numeric channel count of the
synthetic project for every parser tier and the exporter floor; the dashboard rows keep the
fixed all-widget project. The report prints `channels: N` and `HOTPATH_CHANNELS=N`, and at a
non-default width the throughput tiers are printed but not gated (they were calibrated at 8).
The Native span lane accepts at most `FrameBuilder::kMaxSpanFields` (128) fields per frame;
above that `trySpanLane` returns `-1` and Native parses through the list path, so the report
labels the run `native lane: span` or `native lane: list (> 128 fields)`. A 256- or
635-channel run therefore measures the list lane, which is the cost a wide project pays today.

**Second training load (`tests/benchmarks/big_db_test/run_load.sh` / `.ps1`).** The benchmark
never loads QML, so the PGO flow runs a second profile: the `big_db_test` project against its
UDP simulator, **windowed on the offscreen platform** (`-platform offscreen`,
`QT_QUICK_BACKEND=software`), which builds, lays out and paints the real dashboard with no
display. The project is shaped like a large customer project on purpose: one shared Lua
transform library called through `transformParams`, `luaFastMode`, a Lua parser writing tables
by handle, a second plain-text source on the built-in parser, constant-heavy tables,
`datasetGetFinal` aggregates, LED and bar panels, large FFTs with waterfalls. Its control
script walks every workspace when launched with `--define BIGDB_TOUR=1` and logs each one;
the load script fails a windowed run that logged none, because that run exits 0 having
profiled no widget code. A widget type only trains if a workspace of that project shows it,
so a new widget family needs a tile there. `headless` as the third argument keeps the old
no-QML run.

**Symbols.** Production builds compile with line-table debug info (`-gline-tables-only` on the
Clang flavours, `-g1` on GCC, `/Z7` on clang-cl); the commercial hardening block in
`app/CMakeLists.txt` splits it into a `.dSYM` / `.debug` sidecar (Windows keeps its PDB) before
stripping, and each release job uploads it as `symbols-<platform>`. A profile of a shipped
binary symbolicates against that artifact.

The optimization/hardening/sanitizer/allocator flags this gate is measured under live in four
cmake modules (`cmake/Optimization.cmake`, `Hardening.cmake`, `Sanitizers.cmake`, `MiMalloc.cmake`),
one per-toolchain branch each; the `cpp-compiler-flags` skill maps them and the two-stage PGO flow.

**CI gotcha — benchmarking the Windows GUI-subsystem exe.** Running the `--benchmark-hotpath`
(or any CLI) path of the GUI-subsystem (`WIN32_EXECUTABLE TRUE`) Windows exe and expecting the
shell to wait + capture stdout fails: a `/SUBSYSTEM:WINDOWS` binary **detaches from the
launching console** — `cmd`/PowerShell don't wait for it, its stdout is unwired, and the
`AttachConsole`+`CONOUT$` fallback writes to the console *screen buffer* that GitHub's
pipe-based log capture never reads → CI hangs with no output and no exit code
(`Start-Process -Wait` and plain `bash` both fail differently). CI instead launches it with
`Start-Process -PassThru -NoNewWindow`, waits on the process handle (`WaitForExit(300000)`),
and greps `HOTPATH_PASS=1` from the `--benchmark-output` file rather than stdout. Leave the
shipped exe `/SUBSYSTEM:WINDOWS` so it never flashes a console for end users. Background:
<https://www.devever.net/~hl/win32con>
