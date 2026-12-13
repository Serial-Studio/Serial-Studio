---
spec: 0133-built-in-dataset-filters
phase: tasks
updated: 2026-12-12
---

# Tasks 0133 — Built-in dataset filters

> **The ordered checklist.** `/ss-implement` decomposes the Design in [`spec.md`](./spec.md)
> into units that are small, ordered, and *individually verifiable*, works the list top to
> bottom and keeps the boxes current. No approval gate: the spec was the gate.

## Conventions

- One task = one focused, reviewable change.
- **Verify** is `python scripts/code-verify.py --check <files>` and
  `python scripts/syntax-check.py <C++ files>` unless a task says more.
- **Deps** lists task IDs that must land first.

One shape change from the spec's Approach, inside the same files: the catalog is a table of
`FilterDescriptor` values (id, name, family, parameter list, factory) rather than one
`IFilterTemplate` subclass per filter, which removes about 40 lines of overrides per filter.

One licensing-header change from the spec's Constraints: the filter sources are dual-licensed
with their bodies under `#ifdef BUILD_COMMERCIAL`, the pattern `WireLatchTemplates.cpp` uses,
so the files compile to an empty catalog in a GPL build instead of being left out of it.

## Tasks

### T1 — Filter interface, descriptor, rate estimator, channel

- **Files:** `core/Pipeline/DataModel/Filters/DatasetFilter.{h,cpp}`
- **Does:** `IDatasetFilter` (`step`, `reset`, `retune`), `FilterDescriptor`, `RateEstimator`
  (250 ms windows, 5 % for one second before a retune) and `FilterChannel`, the per-dataset
  owner both lanes use: NaN passes through, pass-through until the rate is known. Nothing here
  allocates after construction.
- **Deps:** none
- [x] done

### T2 — Smoothing family

- **Files:** `core/Pipeline/DataModel/Filters/SmoothingFilters.{h,cpp}`
- **Does:** moving average, exponential smoothing, median, Savitzky-Golay, spike rejection.
  Windows are sized at construction and capped at 1,025 samples.
- **Deps:** T1
- [x] done

### T3 — Frequency family

- **Files:** `core/Pipeline/DataModel/Filters/FrequencyFilters.{h,cpp}`
- **Does:** Butterworth low-pass, high-pass, band-pass, band-stop (order 1 to 8, cascaded
  second-order sections designed by bilinear transform) and the notch. Redesign in place.
- **Deps:** T1
- [x] done

### T4 — Estimation family

- **Files:** `core/Pipeline/DataModel/Filters/EstimationFilters.{h,cpp}`
- **Does:** Kalman constant-value, Kalman constant-rate, One Euro.
- **Deps:** T1
- [x] done

### T5 — Control family

- **Files:** `core/Pipeline/DataModel/Filters/ControlFilters.{h,cpp}`
- **Does:** rate limiter, deadband, filtered derivative, lead-lag.
- **Deps:** T1
- [x] done

### T6 — Registry and build lists

- **Files:** `core/Pipeline/DataModel/Filters/FilterRegistry.{h,cpp}`,
  `core/Pipeline/CMakeLists.txt`
- **Does:** the catalog in family order, lookup by id, defaults and schema export; empty in a
  GPL build.
- **Deps:** T2-T5
- [x] done

### T7 — Filter unit tests

- **Files:** `app/tests/tst_dataset_filters.cpp`, `app/tests/CMakeLists.txt`
- **Does:** AC2 (reference vectors from SciPy and closed forms), AC3, AC4, AC6, AC7, and the
  catalog-versus-help-pages half of AC5.
- **Verify:** the maintainer builds and runs `ctest -R tst_dataset_filters`.
- **Deps:** T6
- [x] done (written and compiler-checked; the run is the maintainer's)

### T8 — Dataset properties

- **Files:** `core/Core/DataModel/Frame.{h,cpp}`, `FrameKeys.h`,
  `app/rcc/properties/dataset.json`, `PropertyHooks`/`PropertyValidators`, the generated TUs
- **Does:** `filter`, `filterParams`, runtime `filterSlot`; written only when `filter` is set
  (R12). Regenerate with `scripts/generate-property-registry.py`.
- **Verify:** `generate-property-registry.py --check`, `registry-verify.py`.
- **Deps:** none
- [x] done (also `app/rcc/properties/schema.json`, which lists the allowed read hooks; the `api-schema.json` snapshot needs the maintainer's build to refresh)

### T9 — Entitlement rule (decision-visible; named in chat before the edit)

- **Files:** `core/Core/DataModel/FrameSupport.{h,cpp}`, `app/src/Misc/ProFeatureNotice.cpp`,
  the callers of `authorsTransform`, `app/tests/tst_pro_content.cpp`
- **Does:** a non-empty `filter` counts as Pro content; `authorsFilter` refuses an unlicensed
  write; clearing is never gated; the refusal counts filters. No licensing file changes.
- **Deps:** T8
- **Lane widened by the maintainer 2026-12-12** to `EntitlementGate.{h,cpp}` and
  `DeviceTableQuery.cpp`: the gate admits and compares a separate `filters` count through one
  `admit()` writer. API refusal added at `project.dataset.update` (`ProjectApiSupport`,
  `ProjectUpdateCommands.cpp`); the `setFilter` command and the editor apply path get theirs in
  T19 and T15.
- [x] done

### T10 — Frame-lane filter bank

- **Files:** `core/Pipeline/DataModel/FrameBuilder/DatasetFilterBank.{h,cpp}`,
  `app/tests/tst_filter_bank.cpp`
- **Does:** builds one `FilterChannel` per filtered dataset and stamps `filterSlot`; `filter`,
  `refilter` (the reprocess rule as amended in the spec), `reset` and the problem list the
  Problem Center reads. Pipeline thread only, no lock.
- **Deps:** T6, T8
- [x] done

### T11 — FrameBuilder wiring (hotpath)

- **Files:** `core/Pipeline/DataModel/FrameBuilder.{h,cpp}`
- **Does:** the bank as a member; one `filterSlot >= 0` guarded call after the transform at
  the three apply sites and the span writer; build and reset beside the transform compile;
  the frame timestamp is computed when a transform or a filter exists. Invariants: no
  allocation on the span lane, no new signal, no lock, unfiltered datasets pay one compare.
- **Deps:** T10
- **Note:** `FrameBuilder.cpp` grew 13 lines (2891 to 2904), which trips the TU-census ratchet;
  the re-baseline (`code-verify.py --tu-census --accept`) is the maintainer's call.
- [x] done

### T12 — Stream lane

- **Files:** `core/Core/IO/StreamConfig.h`, `StreamConfigBuilder.cpp`,
  `core/Pipeline/IO/StreamWorker.{h,cpp}`, `app/tests/tst_stream_worker.cpp`
- **Does:** each channel owns a `FilterChannel` tuned to the declared rate and runs it over
  the block on the worker thread before the value is published to siblings.
- **Deps:** T6, T8
- [x] done

### T13 — Benchmark row

- **Files:** `app/src/Benchmark/HotpathBenchmark.cpp`
- **Does:** `native(numeric)+filters` at the 1x tier with its allocation readout (AC8).
- **Deps:** T11
- **Note:** the row is gated through the report's own table, so `HotpathReport.{h,cpp}` changed
  too (a row tag and the allocation gate); a GPL build runs the row ungated.
- [x] done (maintainer runs it)

### T14 — Shared parameter form

- **Files:** `core/Ui/ProjectEditor/Editors/ParameterForm.{h,cpp}`, `FrameParserModel.cpp`
- **Does:** lifts the parameter-spec-to-rows mapping out of `FrameParserModel` so both models
  use one copy.
- **Deps:** none
- [x] done

### T15 — Filter dialog model

- **Files:** `core/Ui/ProjectEditor/Editors/DatasetFilterModel.{h,cpp}`,
  `ProjectEditor.{h,cpp}`, `EditorForms.cpp`, `app/src/Misc/ModuleManager.cpp`
- **Does:** catalog by family, parameter rows, help text, validation, apply with the Pro
  gate. Type registration only in the composition root; no construction-order entry.
- **Deps:** T6, T8, T9, T14
- **Note:** the open and commit path lives in a new sub-object, `ProjectEditor/EditorFilter.{h,cpp}`
  (outside the spec's file list), because adding it to `EditorForms.cpp` and `ProjectEditor.cpp`
  pushed both over the 1500-line cap. `EditorForms.{h,cpp}` end up unchanged. The model edits a
  working copy; `ProjectEditor::commitFilter` owns the gate (`dataset.filters`) and the write.
  `ModuleManager.cpp` is at 1501 lines after its two added lines (it was 1499).
- [x] done

### T16 — Dialog, button, icon, menu

- **Files:** `app/qml/ProjectEditor/Dialogs/DatasetFilterEditor.qml`, `DatasetView.qml`,
  `Commands/ProjectEditorMenuBindings.qml`, the command manifest, icon `editor/filter`
- **Deps:** T15
- **Note:** command `editor.editFilter` (palette + dataset context menu); also touched
  `ProjectEditor.qml` (the dialog Loader), `ProjectEditorCommandBindings.qml`,
  `layouts/editor-menus.json` and `app/CMakeLists.txt`. Icon base `signal-filter`: Basic
  drawing in `doc/art/drawn/`, Fine Line Tabler `wave-sine`, house art in the private Icons
  repository (uncommitted there). The button and commands are disabled in a GPL build. Not run:
  the dialog has only been through `code-verify` and `qmllint`.
- [x] done

### T17 — Overview diagram block

- **Files:** `app/qml/ProjectEditor/Views/FlowDiagram/*`
- **Does:** R14.
- **Deps:** T16
- **Note:** the block reuses `NodeTransform.qml` with a `filter` flag; its column is laid out
  only while some dataset has a filter, so a project without one draws as before. Also touched
  `Views/FlowDiagram.qml` (click dispatch) and `ProjectPresentation.cpp` (`hasFilter` in the
  dataset summary), both outside the task's file list. A right-click on the block opens the
  dataset menu.
- [x] done

### T18 — Problem Center

- **Files:** `core/Ui/Misc/Problems/ScriptCheckers.cpp`
- **Does:** R15.
- **Deps:** T10, T12
- **Note:** checker `script.filter`. Unknown id and refused values are read from the project on
  the GUI thread; the rate failure is pulled at 1 Hz through `invokeOnBuilderThreadBlocking`
  (the route the transform checker uses), only while the project has a filter that passed the
  first check. Outside the task's file list: an inline `FrameBuilder::filterBank()` accessor
  (header only) and `StreamProcessor::filterFailureCount()`, a worker-written relaxed counter
  bumped once at tune time. In a GPL build every filtered dataset is reported, which is true:
  the build cannot run it.
- [x] done

### T19 — API commands

- **Files:** `core/Api/API/Handlers/ProjectDatasetCommands.cpp`, `command_safety.json`
- **Does:** R13.
- **Deps:** T8, T9
- **Note:** the commands live in `ProjectDatasetFieldCommands.{h,cpp}` (where the alarm-band
  and transform setters are), not `ProjectDatasetCommands.cpp`. Classified, and named in chat
  first: reads Safe, `setFilter` Confirm (the tier of `project.dataset.update`, which writes
  the same fields); all four plain in `CommandCapabilities.cpp` (no user code runs) and denied
  in `SealedPolicy.cpp`, like every `project.dataset.*` command. `CommandSafetyTable.cpp`
  regenerated. The `api-schema.json` snapshot needs a build to refresh.
- [x] done

### T20 — Help pages

- **Files:** `app/rcc/scripts/filters/<id>.md` × 17, `app/rcc/rcc.qrc`
- **Does:** R5.
- **Deps:** T6
- **Note:** each page has what the filter does, how it works, a parameter table read from the
  schema in the code, tuning advice and notes; `documentation-verify.py` clean. With the pages
  in place `tst_dataset_filters::everyFilterHasAHelpPage` can pass.
- [x] done

### T21 — Manual and architecture docs

- **Files:** `doc/help/Dataset-Filters.md`, `help.json`, `Dataset-Transforms.md`,
  `doc/claude/architecture/dataflow.md`, `project.md`
- **Deps:** T16
- **Note:** also `Problem-Center.md` (the `script.filter` row), `Pro-vs-Free.md` (filters named
  beside transforms, always with the trial), `architecture/io.md` (the entitlement contract's
  wording) and the `ss-hotpath` skill's gate table (a tenth row). `API-Reference.md` is generated
  from the schema snapshot and needs a build.
- [x] done

### T22 — Integration test

- **Files:** `tests/integration/test_dataset_filters.py`
- **Does:** AC1, AC10 and the API half of AC9.
- **Deps:** T19
- **Note:** written and byte-compiled, not run: no app with the API server was up. Tests skip
  in a build without filters; the entitlement test runs only without a licence or trial and the
  others only with one. Listed in `tests/README.md`.
- [x] done

## Review fixes (2026-12-12, after `qt-cpp-review`)

- Notch: `retune` refuses a stop band that reaches half the rate (Q under `2 f / fs`), which
  gave unstable coefficients. Low/high/band designs refuse a warped lower edge under 1e-6.
- `filterParamsValid` refuses a fraction for an integer parameter (it ran the default).
- `project.dataset.setFilter` type-checks `filter` and `filterParams`; `project.dataset.update`
  trims the id and builds the filter before storing it.
- `RateEstimator::note` counts a stamp up to one window late instead of restarting.
- `DatasetFilterBank::refilter` steps a computed dataset once per stamp; new `repeat()` steps
  with the last sample when a change-driven transform is skipped (two call sites in the value
  tails). New atomic `failedCount()` gates the Problem Center's pipeline hop.
- `EditorFilter::commit` emits `groupDataChanged` so the overview diagram redraws.
- Left as noted debt: schema defaults repeated as factory fallbacks, One Euro recomputing a
  constant per sample, the bank rebuilt on every project sync, one rate estimator per dataset,
  spike rejection and Savitzky-Golay costing O(window) per sample.

## Definition of Done

- [ ] Every acceptance criterion in `spec.md` is met and checked off there.
- [ ] `python scripts/code-verify.py --check` is clean on all changed files (no new errors).
- [ ] `qt-cpp-review` run on the C++ diff; findings addressed or noted.
- [ ] `ss-hotpath` checks pass / `--benchmark-hotpath` not regressed.
- [ ] Relevant `pytest` tests identified for the maintainer to run (listed in `spec.md`).
- [ ] `python scripts/sanitize-commit.py` run (`dataset.json` and doc/help change).
- [ ] Diff is *what was asked, and only that* — no scope creep, no foreign files touched.
- [ ] `spec.md` status set to `done`.
