---
spec: 0133-built-in-dataset-filters
title: Built-in dataset filters
status: done         # closed 2026-12-17, open checks in spec 0136
created: 2026-12-12
author: Alex Spataru
---

# Spec 0133 — Built-in dataset filters

> **Closed 2026-12-17.** The work is on master, but AC2, AC5, AC8, AC9, AC11 were never fully
> confirmed. They move to the blocking list of [spec 0136](../0136-release-4-3-0/spec.md). AC1,
> AC3, AC4, AC6, AC7, AC10 were ticked from CI run 49861747619 (`5db1fe938`).

> **Step 1 of 2 — what, why, and the design.** Everything above **Design** is readable without
> the codebase: no file paths, no class names, no signal wiring. Gate: do not start
> `/ss-implement` until a human marks this `approved`. It is the only gate.

## Problem / Motivation

Filtering a noisy channel today means writing or pasting a script. The transform templates
include a low-pass, a high-pass, an exponential average, a moving average, a median, a
one-dimensional Kalman filter, a rolling RMS and a slew limiter, but each is JavaScript or Lua
source that the user tunes by editing constants in code. The low-pass template is tuned by
`alpha = 0.05`, a number with no unit: the same value gives a different cutoff at every sample
rate, and nothing tells the user what cutoff they have.

Scripts also cost too much for fast data. Measured on 2026-12-12 in the same script engine the
application uses, the shipped JavaScript templates take 160 ns (low-pass), 252 ns (Kalman) and
827 ns (median) per sample before any call overhead, and more than 600 ns per sample when
called from the host once per sample. At 256,000 samples per second, eight filtered channels
would need more than one second of script time per second of data. High-rate sources (audio
and other dense streams) do not run a per-sample script at all for that reason.

A dataset also has room for only one transform. A channel that needs a calibration formula
and a filter has to merge both into one script.

## Goals

- A user picks a filter for a dataset from a list, sets its parameters in fields with units
  (Hz, seconds, samples), and never writes code.
- Every filter has a help page beside its parameters that says what it does, how it works and
  how to tune it.
- A filter runs on every kind of source, including high-rate streams, at a cost that keeps the
  documented data rate.
- A dataset can have both a transform and a filter; the filter runs on the transform's result.
- The catalog covers the smoothing, frequency-selective, estimation and control filters an
  engineer expects to find, including Kalman filters.

## Non-Goals

- No filter with more than one input (complementary filter, sensor fusion, Kalman filters with
  a control input). A filter reads one dataset.
- No general state-space Kalman, EKF or UKF: they need matrices, which a parameter form
  handles badly. The two Kalman filters here have fixed models.
- No FIR designer, no Chebyshev, Bessel or elliptic designs, no arbitrary transfer function.
- No chain of several filters on one dataset. One filter per dataset.
- No controller blocks (PID and the like): they produce commands, not a filtered value.
- No change to the existing script templates and no migration of projects that use them.
- No block-diagram editing of the project. The overview diagram shows the filter (R14); making
  that diagram an editor is a separate spec.

## Requirements

1. **R1** — In Project File mode a dataset can have one filter, chosen from a catalog. The
   filter runs on the dataset's value after decoding and after its transform. The filtered
   number is the dataset's value everywhere (dashboard, alarms, exports, API). The raw value
   the device sent stays available unchanged wherever it is available today.
2. **R2** — The catalog has 17 filters in four families:
   - *Smoothing:* moving average, exponential smoothing, median, Savitzky-Golay, spike
     rejection (Hampel).
   - *Frequency:* low-pass, high-pass, band-pass and band-stop (Butterworth, order 1 to 8),
     notch (centre frequency and Q).
   - *Estimation:* Kalman (constant value), Kalman (constant rate), One Euro.
   - *Control:* rate limiter, deadband, filtered derivative, lead-lag.
3. **R3** — Parameters are in physical units: cutoff and centre frequencies in Hz, time
   constants in seconds, rate limits in units per second, windows in samples. No parameter is a
   unitless coefficient that changes meaning with the sample rate.
4. **R4** — Each parameter is a typed field with a default, a range and a one-line
   description. A combination that cannot work (a cutoff at or above half the sample rate, a
   band whose low edge is above its high edge, an even window where an odd one is needed) is
   refused when the user applies it, with a message that names the limit.
5. **R5** — Each filter has a help page shown beside its parameters: what it does, the
   equation it implements, each parameter, how to tune it, and its lag and cost. The page
   renders formulas and is translated like the rest of the in-app help set.
6. **R6** — A filter gives the same output for the same samples at the same sample rate on a
   frame-based source and on a high-rate stream source, to within 1e-9 relative.
7. **R7** — The filter uses the source's own sample rate. A high-rate stream source supplies
   it. On a frame-based source it is measured from the source's timestamps; until the first
   measurement the filter passes its input through, and it re-tunes itself when the measured
   rate moves by more than 5 % for one second.
8. **R8** — A not-a-number input passes through unchanged and does not disturb the filter's
   state. A text value passes through unchanged and starts the filter over: the number after
   it is taken as a first sample, at the rate already measured. State resets when a connection
   opens, when the filter or its parameters change (a project edit rebuilds every filter).
   (Amended 2026-12-23, approved by the maintainer: the draft left the state alone on text
   too, so a reading that showed "Disconnected" at 12 mA and came back at 4 mA showed values
   between the two for several time constants, none of which was measured.)
9. **R9** — A project with no filter pays nothing: every existing throughput gate is
   unchanged. With a second-order low-pass on each of the eight benchmark channels the
   frame-based pipeline still parses at least 256,000 frames per second.
10. **R10** — Running a filter allocates no memory per sample.
11. **R11** — A filter is Pro content exactly as a transform is. Applying one in the editor
    or setting one through the API needs a licence or the trial. A project that contains a
    filter does not connect without one, and a live session ends if a filter appears in it
    without one. The refusal names filters and their count. Removing a filter is never gated.
    Playback is not gated and runs no filter, as it runs no transform. The GPL build lists no
    filters.
12. **R12** — The filter and its parameters are saved with the dataset. A project without
    filters saves byte for byte as it does today.
13. **R13** — The API can list the catalog, return one filter's parameter schema, and read or
    set a dataset's filter. The three reads are classified read-only.
14. **R14** — The Project Editor's overview diagram shows a filter block on a dataset that has
    one, after its transform block, and opening the block opens the filter dialog.
15. **R15** — The Problem Center reports a dataset whose filter cannot run: an identifier this
    version does not know, or parameters invalid at the rate actually measured.

## Acceptance Criteria

- [x] **AC1** (R1, R12) — Integration test: set a filter on a dataset over the API, save,
  reload, and read it back; a project with no filter saves identically to the same project
  saved by the current release.
- [ ] **AC2** (R2, R3, R6) — Unit test per filter against reference vectors computed
  independently (SciPy for the Butterworth, notch, median and Savitzky-Golay filters; closed
  forms for the rest), on a step, an impulse and a two-tone sine. The same vectors run through
  the frame path and the stream path and agree to 1e-9.
- [x] **AC3** (R3) — Unit test: a 10 Hz low-pass attenuates a 100 Hz tone as its design
  predicts (within 0.05 dB) at 1 kHz and at 48 kHz sample rates, and the two agree within
  1 dB. (Amended 2026-12-12 during T7: the draft said 0.1 dB between the rates, which no
  bilinear design can meet; frequency warping alone is 0.58 dB at 1 kHz.)
- [x] **AC4** (R4) — Unit test: every filter builds with its defaults at 1 kHz; each documented
  invalid combination is refused with a non-empty message.
- [ ] **AC5** (R5) — Unit test: every catalog entry has a help page in the resources. The
  maintainer reads three pages in the running app in a light and a dark theme.
- [x] **AC6** (R7) — Unit test: fed timestamps at 500 Hz with 1 ms jitter the measured rate is
  within 2 % after one second; a jump to 1 kHz re-tunes within two seconds; before the first
  measurement output equals input.
- [x] **AC7** (R8) — Unit test: a NaN between two samples leaves the output sequence identical
  to the sequence without it; reset returns the filter to its initial state.
- [ ] **AC8** (R9, R10) — `--benchmark-hotpath`: the nine existing gates pass unchanged; a new
  gated row `native(numeric)+filters` reads at least 256 kHz and 0 allocations per frame in the
  allocation-counting build. Maintainer runs it.
- [ ] **AC9** (R11) — Unit test: a project whose only Pro content is one filter is counted
  as Pro content, and clearing the filter is not an authoring act. Integration test: setting
  a filter over the API without a licence fails with `OPERATION_FAILED`. Maintainer check:
  without a licence and with the trial off, Apply in the filter dialog opens the Pro prompt
  and changes nothing, and Connect on a project with a filter is refused with a message that
  counts the filters.
- [x] **AC10** (R13) — Integration test: list, schema, set and get commands; an unknown filter
  identifier and an out-of-range parameter are both refused.
- [ ] **AC11** (R14, R15) — Maintainer check: the overview shows the block and opens the
  dialog; a hand-edited project with an unknown filter identifier shows one Problem Center
  entry and the dataset keeps its unfiltered value.

## Constraints & Invariants

- **Deciding constraint:** the filter runs once per sample on the acquisition pipeline, so it
  must not allocate, must not lock, and must not regress the 256 kHz gate.
- IEEE-stable arithmetic: no fast-math, identical results on every platform to 1e-9.
- Source owns time: the filter reads the timestamp the source stamped and never takes a clock
  reading of its own.
- Project File mode only. Quick Plot and Console Only have no datasets to configure.
- Pro feature: the filter sources carry the commercial licence header and the catalog is empty
  in a GPL build.
- No new dependency.

## Premise Check

- **Question:** are script filters slow enough that a compiled catalog is worth building, and
  is the frame timestamp fine enough to tune a filter in Hz?
- **Measured:** (1) In Qt's script engine, the shipped templates cost 160 ns (`low_pass.js`),
  252 ns (`kalman_1d.js`) and 827 ns (`median_filter.js`) per sample with the loop inside the
  engine, and more than 600 ns per sample through a host call (PySide6 6.11.1 harness, 1 M
  samples, this machine). The compiled side is **not measured**: compiling is the maintainer's,
  so the comparison rests on a biquad being a handful of multiply-adds. (2) Read in the code,
  not measured: the frame timestamp handed to a transform is an integer number of
  milliseconds, so the time between two frames is 0 or 1 ms at any rate above 1 kHz.
- **Verdict:** proceed. Script filters cap near 1.5 million samples per second in total across
  all channels, under the 2 million that eight channels at 256 kHz need. Finding (2) rules out
  per-sample time steps on the frame path and is why R7 measures an average rate instead.

## Design

Read for this design: `TransformDispatch.cpp` and the transform sites of `FrameBuilder.cpp`
(slices, not the whole file), `StreamWorker.cpp` channel and expression loops, the Built-In
parser template interfaces, the dataset property registry section of `project.md`, and the
`ss-hotpath` rules. `/ss-implement` reads `FrameBuilder.cpp` in full before editing it.

### Approach

A filter is a new step with its own two dataset properties (`filter`, `filterParams`), not a
fourth transform language, so calibration and filtering compose. The catalog copies the
Built-In parser templates: an `IFilterTemplate` declares an id, a translated name, typed
parameter specs (reusing `NativeParamSpec`) and a factory; the factory returns an
`IDatasetFilter` whose state is sized once at build time. On the frame lane a
`DatasetFilterBank` member of `FrameBuilder` owns one filter per filtered dataset, reached by
a slot index stored on the dataset at compile time, so the per-sample test is one integer
compare. On the stream lane each channel state owns its filter and runs it over the whole
block. The dialog is QML, built on the `AlarmBandsEditor` layout, with the same parameter
table and Markdown viewer the Built-In parser pane uses.

### Affected files

| File | Change | ± lines |
|------|--------|---------|
| `core/Pipeline/DataModel/Filters/DatasetFilter.{h,cpp}` (new, commercial) | `IDatasetFilter`, `IFilterTemplate`, parameter helpers, `RateEstimator` | +290 |
| `core/Pipeline/DataModel/Filters/FilterRegistry.{h,cpp}` (new) | catalog, lookup by id, schema export | +110 |
| `core/Pipeline/DataModel/Filters/SmoothingFilters.{h,cpp}` (new) | 5 filters | +450 |
| `core/Pipeline/DataModel/Filters/FrequencyFilters.{h,cpp}` (new) | 5 filters, Butterworth and notch biquad design | +460 |
| `core/Pipeline/DataModel/Filters/EstimationFilters.{h,cpp}` (new) | 3 filters | +325 |
| `core/Pipeline/DataModel/Filters/ControlFilters.{h,cpp}` (new) | 4 filters | +305 |
| `core/Pipeline/DataModel/FrameBuilder/DatasetFilterBank.{h,cpp}` (new) | frame-lane owner: build, step, reset, errors | +260 |
| `core/Pipeline/DataModel/FrameBuilder.{h,cpp}` | bank member; one guarded call at the three apply sites and the span writer; build and reset hooks | +55 |
| `core/Pipeline/IO/StreamWorker.{h,cpp}` | per-channel filter, block run, reset | +80 |
| `core/Core/IO/StreamConfig.h`, `StreamConfigBuilder.cpp` | carry filter id and params to the stream lane | +10 |
| `core/Core/DataModel/Frame.{h,cpp}`, `FrameKeys.h` | `filter`, `filterParams`, runtime `filterSlot`; params read/write | +55 |
| `app/rcc/properties/dataset.json`, `PropertyHooks`/`PropertyValidators` | two properties, one runtime field, id validator | +95 |
| generated: `DatasetRegistry.h`, `DatasetSerialization.cpp`, `DatasetForm.cpp`, `DatasetApiFields.cpp`, `proto-fields.json`, typed proto | regenerated | +90 |
| `core/Ui/ProjectEditor/Editors/ParameterForm.{h,cpp}` (new) | parameter spec to form rows, lifted from `FrameParserModel` | +190 |
| `core/Ui/ProjectEditor/Editors/FrameParserModel.cpp` | use the shared form builder | −80 |
| `core/Ui/ProjectEditor/Editors/DatasetFilterModel.{h,cpp}` (new) | dialog model: catalog, params, help text, validate, apply, Pro gate | +420 |
| `core/Ui/ProjectEditor/ProjectEditor.{h,cpp}`, `EditorForms.cpp` | `openFilterEditor…` slots and the apply path | +95 |
| `app/src/Misc/ModuleManager.cpp` | register the model type for QML (no construction-order entry) | +3 |
| `app/qml/ProjectEditor/Dialogs/DatasetFilterEditor.qml` (new) | family list, parameter table, help view | +330 |
| `app/qml/ProjectEditor/Views/DatasetView.qml`, `FlowDiagram/*`, `Commands/ProjectEditorMenuBindings.qml`, command manifest | Filter button, diagram block, menu entry | +100 |
| `core/Ui/Misc/Problems/ScriptCheckers.cpp` | filter problems | +50 |
| `core/Api/API/Handlers/ProjectDatasetCommands.cpp`, `command_safety.json` | `listFilters`, `getFilterSchema`, `getFilter`, `setFilter` | +120 |
| icon `editor/filter` (Basic drawing, house art, maps) | new id, same route as the console icons of 2026-12-12 | +12 |
| `core/Core/DataModel/FrameSupport.{h,cpp}` | `ProContentSummary::filters`, counted in `proContentSummary`; `authorsFilter` beside `authorsTransform` | +30 |
| `app/src/Misc/ProFeatureNotice.cpp` | the connect refusal names filters | +12 |
| the callers of `authorsTransform` (API dataset fields, editor apply paths) | refuse an unlicensed filter write the same way | +25 |
| `app/tests/tst_pro_content.cpp` | AC9 | +45 |
| `core/Pipeline/CMakeLists.txt`, `app/tests/CMakeLists.txt` | sources and tests | +42 |
| `app/rcc/scripts/filters/<id>.md` × 17, `app/rcc/rcc.qrc` | help pages | +790 |
| `doc/help/Dataset-Filters.md` (new), `help.json`, `Dataset-Transforms.md` | manual | +180 |
| `doc/claude/architecture/dataflow.md`, `project.md` | where the filter step sits | +35 |
| `app/tests/tst_dataset_filters.cpp`, `tst_filter_bank.cpp` (new), `tst_stream_worker.cpp` | AC2-AC7 | +800 |
| `app/src/Benchmark/HotpathBenchmark.cpp` | `native(numeric)+filters` row | +70 |
| `tests/integration/test_dataset_filters.py` (new) | AC1, AC10 | +220 |
| **Total** | code 3,970 / tests 1,135 / docs 1,005 | **≈ 6,100** |

Translations are updated by the usual tooling and not counted. One additional filter after
this lands costs about 170 lines: its class, its help page and its test vectors.

### Hotpath & threading impact

- **Touches the hotpath?** Yes: `FrameBuilder`'s dataset apply sites, including the span fast
  lane writer, and the stream worker's channel loop.
  - *No filter, no cost.* The only added work for an unfiltered dataset is
    `if (dataset.filterSlot >= 0) [[unlikely]]` on a field already in the cache line being
    written. No map lookup, no virtual call, no flag read.
  - *No allocation.* Window buffers and biquad sections are allocated when the bank is built
    (project load, project edit, connect), never in `step`. The filtered value is written with
    the in-place number formatting the span lane already uses, not `QString::number`.
  - *No lock, no signal.* The bank lives inside `FrameBuilder` on the pipeline thread; the
    stream filters live inside the stream processor on its worker thread. Nothing crosses a
    thread per sample. Rebuilds arrive the way transform recompiles do today.
  - *Bounded.* Windows cap at 1,025 samples, Butterworth order at 8 (four sections); every
    loop has a fixed bound. Per-sample kernels use `SS_ASSERT_HOTPATH`.
  - *Benchmark plan.* New gated row `native(numeric)+filters` at the 1x tier (256 kHz) with a
    second-order low-pass on all eight channels, plus its allocation readout. The existing
    nine gates must be unchanged within run-to-run noise.
- **New cross-thread signal/slot?** No.
- **New input to a cached hotpath flag?** No. `filterSlot` is per-dataset state written at
  build time on the owning thread, not a cached mode flag.
- **Timestamp ownership** — the frame lane reads the timestamp already computed for
  transforms and the stream lane reads the block's `t0`/`dt`; nothing re-stamps. One
  consequence: the frame timestamp is computed today only when a transform exists, so that
  condition widens to "a transform or a filter exists".

### Data model, API and UI

- **Dataset:** `filter` (string id, empty means none) and `filterParams` (object), written
  only when `filter` is non-empty, so R12 holds. `filterSlot` is a runtime field, declared as
  such in the manifest.
- **Order on the frame lane:** decode, transform, *filter*, then publish to the expression
  slots and the data tables. A sibling expression therefore reads the filtered value.
- **Rate on the frame lane:** `RateEstimator` counts samples over at least 250 ms of source
  time. Filters hold their coefficients until the estimate moves 5 % for one second, then
  redesign in place (coefficients only; no allocation).
- **Reprocess:** in the reprocess pass a channel-fed dataset takes the value its filter last
  produced and the filter is not stepped, so a stateful filter never sees one sample twice;
  a computed dataset's recomputed value is a new sample and steps the filter. (Amended
  2026-12-12 during T11, pending the maintainer's confirmation: the draft said "reset and
  re-seed", but the pass runs on every table write and, in a project with a stream source,
  on every display tick, so that would have reset filters many times a second.)
- **Skipped transforms** (amended 2026-12-16 after 4.2.4, approved by the maintainer): a
  dataset whose change-driven transform was skipped still steps its filter, in the reprocess
  pass too, and the moved value is published for the transforms that read it. Measured on
  4.2.4 with a parser that returns an empty list: a loop that dropped from 12 mA to 0 froze
  at 5.2 mA.
- **Text values** (amended 2026-12-23, approved by the maintainer): a dataset that shows text
  after its transform starts its filter over, in `DatasetFilterBank::filter()` and, for a
  computed dataset, in `refilter()`; a channel-fed dataset's copy in the reprocess pass can
  hold a text its source has since replaced, so it restarts nothing there.
  `FilterChannel::restart()` clears the filter's state and keeps the tuned rate and its
  measurement, so the first number after the text is filtered as a first sample without the
  pass-through that follows a reset. A slot restarts once per run of text values, which costs
  one compare per frame while the text stands. The stream lane carries numbers only and is
  unchanged. Pinned by `tst_filter_bank` (`textStartsTheFilterOver`,
  `textKeepsTheMeasuredRate`, `reprocessTextStartsOnlyComputedOver`) and
  `test_a_filter_starts_over_after_a_text_value`.
- **API:** `project.dataset.listFilters`, `getFilterSchema`, `getFilter` (read-only) and
  `setFilter` (project mutation, same class as setting a transform). The generated dataset
  fields expose both properties. No command runs code, so spec 0098's launch rules do not
  apply; spec 0096's sealed-session rule covers the reads through the existing dataset path.
- **UI:** a **Filter** button beside **Transform** in the dataset toolbar opens the dialog:
  filters grouped by family on the left, parameters in the middle, help on the right. The
  intro line is plain text; units sit at the fields. Apply is the Pro gate
  (`requestProFeature("dataset.filters")`), the same call transforms make.
- **Entitlement:** `SerialStudio::proContentSummary` is the one rule the connect gate, the
  live-session check and the refusal notice all read (spec 0094). A filter is added to that
  rule, not checked anywhere on the pipeline: a project that got past the gate runs its
  filters unconditionally, because a dashboard showing unfiltered values without saying so is
  worse than a refusal.

### Tradeoffs

| Decision | Options | Chosen + why |
|----------|---------|--------------|
| Shape | own step / fourth transform language / stateful functions in expressions | **Own step** (maintainer, 2026-12-12): calibrate-then-filter is the common case. The language option is a third of the size but forbids it; expression functions have no form and no help page. |
| Tier | Pro / free / split | **Pro like transforms** (maintainer, 2026-12-12). |
| Run-time gate | new check where filters run / join the spec 0094 content rule | **Join the rule** (maintainer asked for a run-time gate, 2026-12-12). Transforms already have one: the connect refusal and the live-session end. A second check on the pipeline would be a new place to get wrong and a branch per sample. |
| Rate on the frame lane | per-sample dt / measured average rate / user types the rate | **Measured average.** Per-sample dt is 0 or 1 ms (premise check). A typed rate is one more thing to get wrong; the Problem Center reports a cutoff the measured rate cannot support. |
| Files | one pair per filter (17 pairs) / one pair per family (4) | **Per family.** The filters are 40 to 90 lines each and share design helpers; 34 files would be mostly headers. Each class still lives in exactly one file pair. |
| Parameter form | duplicate the 90-line mapping / lift it out of `FrameParserModel` | **Lift it.** Two copies would drift; the cost is an edit to a working model, covered by its existing tests. |
| Dialog toolkit | QML dialog / extend the widget transform dialog | **QML.** It reuses the parameter table and the formula-rendering Markdown viewer; the widget dialog has neither. |
| Catalog size | 17 now / 6 now and the rest later | **17**, built in the order of the families so the first six (moving average, exponential, median, low-pass, notch, Kalman) are usable while the rest are written. Cutting to six saves about 1,900 lines. |
| Complementary filter | include / defer | **Defer.** I listed it on 2026-12-12; on design it needs a second input dataset, which is the multi-input non-goal. |

### Risks

- **Entitlement rule (decision-visible).** Adding filters to `proContentSummary` changes who
  can connect. Failure modes: (a) an authoring path that writes `filter` without the
  `authorsFilter` refusal lets an unlicensed user build a project that then refuses to
  connect, which is safe but confusing; (b) forgetting the notice text makes the refusal say
  "0 dataset transforms"; (c) counting an empty or unknown filter id as content would lock a
  free user out of a project with nothing in it, so only a non-empty id counts and clearing
  is never gated. No file under the licensing directories changes. This edit lands as its own
  reviewable task and is named in chat before it is made.
- **Span fast lane.** A filtered dataset on the Built-In plain-text lane must stay
  allocation-free; a share-assigned string there silently returns to per-frame mallocs. AC8's
  allocation readout is the check.
- **Rate estimate on bursty links.** A source that delivers frames in bursts (Bluetooth LE,
  network) has a correct average rate but uneven spacing. The filter treats samples as evenly
  spaced, which is right for the data and wrong only if the device itself samples unevenly.
  The help pages say so.
- **Older versions.** A project with a filter opened in an older release is expected to load
  and ignore the two unknown keys; unchecked, and the manual will state the minimum version.
- **Generator inputs.** `dataset.json` and the command manifests are generator inputs, so
  `sanitize-commit.py` runs before the commit, with the maintainer's tree clean.
- **Composition root.** Only a QML type registration is added; no entry in the construction
  order, so the ctor-edge proof is not re-run.

### Tests

- AC2-AC4, AC7: `app/tests/tst_dataset_filters.cpp` (reference vectors generated once with
  SciPy in the scratchpad and checked in as constants).
- AC5: catalog-versus-resources check in the same test.
- AC6 and the frame/stream agreement of AC2: `tst_filter_bank.cpp`, `tst_stream_worker.cpp`.
- AC8: `--benchmark-hotpath`, maintainer.
- AC1, AC10: `tests/integration/test_dataset_filters.py`, maintainer with the app running.
- AC9, AC11: maintainer observations.

## Open Questions

None. Closed with the maintainer on 2026-12-12: all 17 filters; a filter joins the existing
Pro-content rule, which already refuses to connect a project with transforms (the draft of
this spec wrongly said transforms were gated only at Apply).
