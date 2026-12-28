# Architecture — Frame Parsers, Transforms, Data Tables & Control Scripts

> Part of the architecture corpus ([index](../architecture.md)). Read this file in full
> before touching the JS/Lua/Native parser engines, per-dataset transforms, the data-table
> store, the control script, or the code-editor QML.

## Lua Runtime — LuaJIT (spec 0051)

The vendored runtime is **LuaJIT 2.1** (`lib/luajit/`, pinned via `.relver`; replaced Lua 5.4
2026-08). The user-facing script surface is **Lua 5.1 + shims**: `LUAJIT_ENABLE_LUA52COMPAT`
is on, `LuaCompat.cpp` restores 5.2-era names plus a `bit32` table over the native `bit`
library, and `LuaCompatJIT.h` restores the newer C-API subset (`lua_rawlen`, `lua_isinteger`,
`lua_geti/seti`, `luaL_len/requiref/tolstring`, `lua_pushglobaltable`) under canonical names —
include it after the Lua headers in every VM TU, and wrap those Lua includes in `extern "C"`
(LuaJIT is C; the old 5.4 tree was compiled as C++). **5.3 bitwise/floor-division syntax
(`<< >> & | ~ //`) does not parse**: shipped scripts and both importer generators were
migrated to `bit.*`/`math.floor` (values wider than 32 bits accumulate in plain arithmetic —
exact to 2^53, the pipeline's double ceiling), and a user script that fails compilation with
that syntax gets an enriched error naming the replacement. `string.pack/unpack` do not exist.
Per-project **Safe/Fast** mode (`ProjectModel::luaFastMode`, consent-gated in the UI):
Safe = interpreter + count-hook watchdog (default); Fast = JIT on, watchdog structurally off
(hooks never fire inside compiled traces — measured, which is why it is one mode switch, not
two flags). Macros and the MQTT publisher are pinned Safe regardless (macro Lua runs on the
GUI thread). `ffi` and `jit` modules are never opened in any sandbox, and every state-setup
path runs under a protected bootstrap so `lua_atpanic` is unreachable.

## Frame Parser — Three Languages (JS + Lua + Native)

- `IScriptEngine` is the abstraction. Three impls:
  - `JsScriptEngine` — `QJSEngine` with `ConsoleExtension + GarbageCollectionExtension`
    only (**not** `AllExtensions`). Watchdog: **always route through
    `JsScriptEngine::guardedCall()`** (concrete engine — the `IScriptEngine` interface does
    not carry it); never call `parseFunction.call()` directly.
  - `LuaScriptEngine` — LuaJIT (`lib/luajit`), one `lua_State*` per source.
  - `CFrameParser` — native C++ parametrized templates (`SerialStudio::Native = 2`). The
    "script" is a canonical JSON descriptor `{"params": {...}, "template": "<id>"}` built by
    `CFrameParser::buildDescriptor()` (compact + key-sorted, so the BackupManager SHA stays
    byte-stable). Template registry: `Scripting/NativeTemplates/` — stateless
    `INativeTemplate` descriptors (id, tr()'d metadata, param schema, `makeParser()`) +
    per-source stateful `INativeParser` instances (latch buffers live in the instance, never
    in the registry singleton). Catalog/schema for QML + AI:
    `CFrameParser::templateCatalog()` / `templateSchema(id)`.
- **Engine mismatch detection uses `IScriptEngine::language()`** (the old `dynamic_cast`
  bool check silently broke with 3 languages). `FrameParser::parseMultiFrame*` never falls
  back to source 0 across language boundaries.
- Native config persists in the `DataModel::Source` fields `frameParserTemplate` (string id)
  + `frameParserParams` (JSON object). `FrameParser::scriptForSource()` builds the
  descriptor for native sources (empty template id falls back to the default `delimited`
  comma config).
- **Language switches convert the template, both directions.**
  `FrameParser::nativeEquivalentForFile()` / `fileForNativeTemplate()` map script template
  file basenames ⇄ native ids (+ `delimited` separator params for the CSV/TSV/pipe/semicolon
  variants); `JsCodeEditor::switchNativeLanguage` uses them, so JS → Native → Lua lands on
  the equivalent Lua template, never stale wrong-language code. Custom code that matches no
  template falls back to the default template (same semantics as the JS ↔ Lua switch).
- UI: `SourceFrameParserView.qml` is **the only parser editor view** — every parser tree
  item (source 0 included) routes through `selectSourceParserItem` →
  `SourceFrameParserView` (the old project-level `FrameParserView.qml` was dead code and
  was deleted). In native mode it swaps the code editor for `NativeParserPane.qml` (param
  form + Markdown documentation page) and hides the code-editor toolbar row; the native
  template combo lives in the secondary toolbar next to a Help button and "Test With
  Sample Data". Per-template docs ship at
  `app/rcc/scripts/native/<id>.md` (exposed via
  `FrameParserModel::templateDocumentation`). The bridge is
  `DataModel::FrameParserModel` (registered as QML type `FrameParserModel` in the
  `SerialStudio` module, in `ModuleManager`'s QML type registration).
- **The frame parser test dialog is QML** (`app/qml/Dialogs/FrameParserTest.qml`, one dialog
  for all three languages), backed by the same `FrameParserModel` bridge: pipeline
  get/setters write through `ProjectModel::updateSource`, and `dryRun()` branches by source
  language (JS/Lua → live engines via `runFrameParserPipeline`, Native →
  `runNativeTemplatePipeline`). The old QWidget `FrameParserTestDialog` was deleted;
  `JsCodeEditor::prepareParserTest()` only loads/validates the script before QML opens
  the dialog. **The dialog is hosted by a `DialogLoader` in `ProjectEditor.qml`
  (`parserTestLoader.openTester(sourceId)`)** — never instantiate it inside the
  Loader-managed views, or any `updateSource` triggered from the dialog rebuilds the view
  and destroys the window mid-interaction.
- **JS interruption is cross-thread.** A `QTimer` on the thread running `QJSValue::call()`
  can never fire — the event loop is blocked while the script runs (this was a real,
  shipped no-op against `while(true){}`). `JsWatchdogThread` (a dedicated `QThread` polling
  armed `JsWatchdog`s every 20 ms) flips `setInterrupted(true)` from off-thread, which Qt
  documents as thread-safe. Every JS engine (parser, transform, Painter, Output, MQTT) holds a
  `JsWatchdog` that registers with the thread; `arm()`/`disarm()` are lock-free atomic-deadline
  stores safe on the hotpath. **`setInterrupted(true)` may appear only in `JsWatchdogThread.cpp`**
  — `code-verify.py:js-interrupt-off-thread` blocks it anywhere else.
- **Lua's counterpart is `DataModel::LuaDeadlineHook`**
  (`Scripting/LuaDeadlineHook.{h,cpp}`): a `LUA_MASKCOUNT` hook at
  `kLuaHookInstructionCount` (10000) instructions over a `QDeadlineTimer`, raising
  `"<label> timed out after <n> ms"`. Two forms, because not every owner owns the timer: the
  owning object (`install` / `arm` / `disarm` / `timedOut`), and the static
  `bind(L, QDeadlineTimer*, budget, label)` + `enable(L)` pair for a caller whose deadline lives
  elsewhere — the frame lane's shape, where `FrameBuilder` arms `TransformEngine::luaDeadline`
  and `TransformCompiler` only installs the hook. Rules: `bind()` allocates a registry userdata
  and must therefore run **inside** the caller's protected bootstrap (LuaJIT reaches
  `lua_atpanic` on allocation failure), `enable()` is allocation-free and runs after it, and
  **Fast mode installs neither** — hooks never fire inside JIT-compiled traces, which is why
  Safe/Fast is one mode switch and not two flags. A finished call is never reported as a
  timeout: `hasExpired()` alone means "the budget elapsed", so a timeout is only latched when the
  `pcall` also failed. Adoption is partial: `ScriptDryRun` and `TransformCompiler` use it;
  `LuaScriptEngine`, `MacroRunner`, `MQTT/PublisherScript` and `IO::StreamWorker` still carry
  their own `lua_sethook` with a private copy of the same 10000-instruction constant, and
  consolidating them is a known follow-up (it moves each bind into a protected bootstrap and
  changes the error text).
- **One GUI-thread entry point for throwaway evaluations: `DataModel::ScriptDryRun`**
  (`Scripting/ScriptDryRun.{h,cpp}`). It is a deadline-guarded throwaway session — a `QJSEngine`
  behind a `JsWatchdog`, or a sandboxed `lua_State` behind a `LuaDeadlineHook` — under
  `kScriptDryRunBudgetMs` (2000). The caller installs whatever API surface it needs on the
  exposed engine or state; the session owns both. Every validate/test/preview path goes through
  it: `controlScript.dryRun`, `project.painter.dryRun`, `project.outputWidget.dryRun` (including
  the sample `transmit()` run, which reports `sampleRun.timedOut`), `ControlScriptEditor`'s
  Validate, `DatasetTransformEditor`'s validate and test in both languages,
  `TransmitTestDialog`, the macro verifier, and the MQTT publisher-script editor. A top-level
  timeout answers `ErrorCode::ScriptTimeout` (`SCRIPT_TIMEOUT`). Two deltas worth knowing:
  dry-run Lua now runs with the **JIT off**, because a count hook never fires inside a compiled
  trace and an uninterruptible validation is the bug being fixed; and the dry-run sandbox does
  not strip `load`/`string.dump`, matching what the editors did before, while the runtime
  transform sandbox does. It does strip `dofile`/`loadfile` (spec 0098): a dry run reads no file.
- Per-source `frameParserLanguage` (0 = JS, 1 = Lua, 2 = Native) picks the engine in
  `FrameParser::engineForSource()`. JS/Lua templates in `app/rcc/scripts/parser/{js,lua}/`
  + `templates.json`; native templates are compiled in (`nativeTemplates()` registry,
  delimited/comma is the default).
- **New projects/sources default to Native CSV** (`ProjectSources::seedDefaultFrameParser` in
  `core/Pipeline/DataModel/Project/ProjectSources.cpp`, called from ProjectModel: language = Native, template = delimited, params = schema defaults).
  `frameParserCode` is not seeded; the switch mapping generates the equivalent script
  template on demand.

**Binary-decoder scripts get byte tables, not strings.** Writing string-based byte access
(`string.byte`, `string.unpack`, `charCodeAt`, `split`) in a Lua/JS parser that runs under
the **Binary decoder** — including the Lua templates the importers generate (`DBCImporter`,
`ModbusMapImporter`) — breaks every frame: with `SerialStudio::Binary`,
`LuaScriptEngine::parseBinary` pushes the frame as a **1-indexed table of byte integers** and
`JsScriptEngine::parseBinary` passes an `Array` of bytes — not a string. Every frame dies with
`bad argument #1 to 'byte' (string expected, got table)` (Lua) or `frame.split is not a
function` (JS). Index the table/Array directly (`frame[1]`, sawtooth/LSB walks like the DBC
template); when `string.unpack` is genuinely needed (multi-byte/float fields, Modbus), convert
once at the top of `parse()`:
`if type(frame) == "table" then frame = string.char(table.unpack(frame)) end`. The shipped
parser templates (`app/rcc/scripts/parser/`) and `ProtoImporter`'s `bytesToString` are the
reference patterns; both importers shipped this bug in 2026-06.

## Typed Cell Lane (spec 0086)

Lua and JS parsers on a PlainText decoder no longer round-trip through `QList<QStringList>`.
`IScriptEngine::parseUtf8Cells(frame, rows, fallback)` fills a builder-owned
`DataModel::ScriptCellRows` (offset/length cells into one reused scratch; `clear()` does
`resize(0)` so the buffer survives; `kMaxCellsPerResult` 10000 is the old element cap) and returns
`true`; on `false` the engine has already produced the legacy list result into `fallback`, so the
script never runs twice. The collectors are engine-free classes (`LuaCellCollector::collect`
on a `lua_State*`, `JsCellCollector::collect` on a `QJSValue`), which is what lets
`tst_script_cells` drive them on a bare state. Result contract: a scalar is one cell, a flat
table/array one row, a table of tables / array of arrays one row per inner one (a non-table inner
element is skipped with the same warning as before); a mixed scalar-plus-table result declines and
the list path's unzip handling owns it, as does a JS non-array result. Number cells keep the double
the script produced **and** the text the list path would have shown: Lua through `formatLuaNumber`
(`%lld` for `lua_isinteger` values, else `%.15g`, byte-equal to the old `QString::number` calls),
JS through `formatJsNumber` (ECMAScript `Number::toString`, byte-equal to `QJSValue::toString()`,
pinned by `tst_js_number_format` against the Node corpus in `tests/fixtures/js-number-format.json`;
regenerate with `tests/scripts/gen_js_number_corpus.py`). `FrameBuilder::tryCellLane` sits between
`trySpanLane` and the list path and shares the per-dataset tail (`applyDatasetToken`) with the span
lane, so `assign_utf8_in_place`, the spec-0085 raw rule, transforms, capture and `m_stager.stage`
are one body; numeric detection is skipped for `Number` cells. Binary decoders and Native keep
their own lanes. `TransformDispatch` (the per-dataset transform call, formerly inline in
`FrameBuilder.cpp`) moved to its own class to keep the TU under the census.

## Dry Runs Are Inert (spec 0098)

Code a caller supplies runs only with that caller's own permissions, and a dry run or compile
check IS code the caller supplies, from the API without a prompt, the assistant, or an editor. So
a dry run never gets a live bridge: it leaves no trace outside itself and returns the diagnostics
it always did. No reply shape changed. Three mechanisms, by what the session needs:

- **`DataModel::InertScriptSurface`** (`Scripting/InertScriptSurface.{h,cpp}`) is the host
  surface of an engine built `ScriptSurface::Inert` (the `JsScriptEngine` / `LuaScriptEngine`
  ctor argument, `Live` by default). An Inert engine installs the surface INSTEAD of the live
  bridges (`installJs` / `installLua`); it never installs a live bridge and overwrites it.
  `apiCall`, `deviceWrite`, `actionFire` and the dashboard controls answer
  `{ok:false, error:'dryRun'}`, `notify*` / `console` / `print` are dropped, `mqttPublish`
  returns -1, and the table API runs on a scratch `DataTableStore` laid out from the project at its
  starting values (writes are discarded). It never reads the GUI mirror:
  `FrameBuilder::guiTableApiContext()` registers a GUI table user for good, and every display tick
  would then publish a snapshot nothing reads. It is GUI-thread
  only, so every table call is direct: nothing marshals into the pipeline thread. The SDK prelude
  is evaluated over the stand-ins (`ScriptApiCall::evaluateSdk`), so every wrapper a script can
  name still exists. Users: `FrameParserPipeline` (`project.frameParser.dryRun`, the Test dialog),
  `ProjectDryRunCommands` (`dryCompile`, `transform.dryRun`, `endToEnd`), `project.validate`'s
  scratch engine, `DatasetTransformEditor` (validate and test), and a mirror viewer's Canvas
  widgets ([mirror.md](mirror.md)). A Lua dry run is always Safe mode: the deadline hook plus the
  memory budget, whatever `luaFastMode` says.
- **`verify()` makes the install a proof, not an assumption.** `InertScriptSurface::verify`
  checks that every bridge global is still the stand-in (JS: each carries `inert: true`; Lua:
  identity against the table of what the chunk installed, held in the registry). `loadScript`
  runs it before every load of user code and refuses on false, and the Lua bootstrap fails the
  state when the first install does not verify. It is a check, not an assertion, because
  top-level user code can reassign a global and the next load on that engine must then fail.
  **A new host global belongs in the stand-in chunk AND in the probe**, or a dry run reaches it.
  Debt: nothing mechanical ties the probe list to the globals an engine can carry; the spec 0098
  AC1 marker sweep is the intended backstop.
- **`ScriptDryRun` sessions install only what they need.** `project.painter.dryRun` and
  `controlScript.dryRun` stub their own globals, `project.transformLibrary.dryRun` gives the
  chunk no host API at all, and the transmit preview (`project.outputWidget.dryRun`, the output
  editor) runs under `TransmitScriptEnvironment` (`TransmitScriptSurface::Judging`), whose
  "judged" recorders replace device, action, apiCall, table writes, MQTT, the dashboard controls
  and notify while reads still reach the real bridge, so the preview shows the payload the live
  widget would send.

Whoever adds a dry-run path picks one of the three; building a bare `JsScriptEngine()` for a
caller's code is the bug. Dry-run commands carry the `RunsInertCode` capability in
`API::CommandCapabilities` (`core/Api/API/CommandCapabilities.h`), which is why the remote gate
asks no consent for them. A command that runs caller code any other way must not claim it.

## Embedded Code Editors — Hidden-Widget Plumbing

The QML-embedded code editors (`JsCodeEditor` & siblings) are an offscreen `QCodeEditor`
grabbed into a `QQuickPaintedItem`, so three invariants hold them together.

**All six hosts now derive from one base (spec 0075 H12).**
`DataModel::EmbeddedCodeEditorItem` (`Editors/EmbeddedCodeEditorItem.{h,cpp}`) is the
`QQuickPaintedItem` that owns the `EmbeddedCodeEditor`, the theme hook, the gated per-tick grab,
the resize forward, the render marks and the sixteen event overrides;
`ControlScriptEditor`, `TransformLibraryEditor` (spec 0083), `JsCodeEditor`, `MacroEditor`,
`OutputCodeEditor` and `PainterCodeEditor` derive from it and keep only their own document wiring. Each host's render gate is a constructor
argument, carried across unchanged: `RenderGate::ItemVisible` for `MacroEditor`,
`RenderGate::WindowVisible` for the five Project-Editor hosts. The three invariants below were
never in the hosts to begin with — they live inside `EmbeddedCodeEditor`
(`syncWidgetPosition()`, `handleShortcutOverride()`, `handleKeyPress()`), and the hosts only
forwarded into them; the base forwards into exactly the same three. The five copies were
byte-identical except that `MacroEditor` also repainted on focus in/out, and the base adopts that
superset, so the Project-Editor editors now repaint on focus change too.

- `renderWidget()` first calls `syncWidgetPosition()` (moves the hidden top-level to the
  item's screen position — completer popups and drag auto-scroll resolve global coordinates
  through it).
- `event()` forwards `ShortcutOverride` to the widget (editing keys handled natively —
  without it QML `Shortcut` soup decides, and duplicated sequences across the same window go
  *ambiguous* and silently dead).
- `keyPressEvent` reroutes to `completer()->popup()` while it's visible (the popup never has
  real focus in the embedded setup).

**`OutputCodeEditor` is the exception to the retained-view story (spec 0079).** It no longer sits
in the Output Widget view; it lives in `TransmitCodeDialog.qml`, an application-modal window behind
a `Loader` that goes `active: false` on close. The item is therefore destroyed with the window
rather than kept alive by the right-panel Loader, so its `WindowVisible` gate has nothing left to
gate -- the cost is zero by construction, not by check. The other four Project-Editor hosts still
live in retained views and still need the gate.

**Every embedded editor is gated; none grabs unconditionally (2026-08-18).** The old rule here
said the project-editor siblings could grab on every `uiTimeout` because "they live in modal
editors, so the cost is bounded by the dialog". That was wrong twice over: the Project Editor is a
separate **top-level window** whose Loader is `active: !app.runtimeMode`, so it is constructed at
startup and never destroyed, and its right-panel Loader keeps the last-selected view instantiated.
On top of that **`QQuickItem::isVisible()` stays true for an item inside a closed window** — item
visibility tracks the item's own chain, not whether the window is on screen. A user who once
opened the Control Script tab and closed the editor therefore paid a full `QCodeEditor::grab()`
(software text shaping through HarfBuzz) 60 times a second for the rest of the session. Measured
with `sample` on a live app with the editor **not open**: the host's `renderWidget` 40%,
`QLineNumberArea::paintEvent` 11%, `QCodeEditor::getFirstVisibleBlock` 5% — **56% of the GUI
thread**, 4x the 2026-08-17 incident. The gate is `EmbeddedCodeEditor`'s `renderable()` helper,
selected by the `RenderGate` each host passes: `WindowVisible` additionally requires
`window() && window()->isVisible()`, which is what the five Project-Editor hosts need.

**`MacroEditor` is the pattern all of them follow (2026-08-17).** It is embedded in the main
window (Macros dialog, and the console annotations decoder tab), where an unconditional
`m_widget.grab()` per tick cost **13% of the main thread plus a per-frame texture upload for the
whole session** — measured with `sample`, not guessed. Handlers there call `scheduleRender()`
(sets `m_dirty`), the `uiTimeout` slot grabs only when `isVisible() && (m_dirty ||
hasActiveFocus())`, and the widget's `textChanged` / `selectionChanged` / `cursorPositionChanged`
feed the same flag so undo, paste, `clear()` and `selectAll()` still repaint. Focus keeps the caret
blinking; unfocused steady state costs zero grabs. Never re-wire an embedded editor's tick to grab
unconditionally — check with a sample first if you think you need to, and never gate a grab on
`isVisible()` alone: it is true behind a closed window.

## Per-Dataset Value Transforms

- Each dataset may carry a `transformCode` string (language matches its source). The user
  defines `function transform(value) -> number`.
- **Compile-once, call-many.** `FrameBuilder::compileTransforms()` runs on project load /
  connection open. One Lua state or `QJSEngine` per source; per-dataset function refs cached
  in `DataModel::TransformCompiler` (spec 0070), read per frame through its inline `empty()`.
- **Lua isolation**: `luaL_dostring` once; top-level `local`s become upvalues in the
  `transform` closure, so two datasets sharing the same Lua state don't clobber each other.
- **JS isolation**: user code is wrapped in an IIFE at compile time so top-level `var`s are
  closure-scoped per dataset.
- **Shared library + `params` (spec 0083), compile-time only.** `ProjectModel::transformLibraryCode`
  (`Keys::TransformLibrary`) is one Lua chunk `DataModel::loadLuaLibraryChunk` runs into `_G` of
  every Lua transform state (frame lane: `TransformCompiler::compileLuaLibrary`; stream lane:
  `StreamProcessor::setupLuaState` via `StreamConfig::transformLibrary`, carried by the
  `ProjectStructureSnapshot`; editor: `DatasetTransformEditor::validateTransform`) before the
  entries compile, so the existing `__index = _G` fallthrough resolves its functions at no per-call
  cost. A failing library is `noteTransformError`'d under `kTransformLibraryErrorId` (-2; -1 already
  means "none") and the entries still compile. `Dataset::transformParams` (`QVariantMap`, manifest
  sub-entity `transformParams` with `shape: map` and the `readDatasetTransformParams` /
  `writeDatasetTransformParams` hooks in `Frame.cpp`) is pushed as a `params` table into the entry
  env (`pushTransformParams`) and handed to the JS IIFE as its `params` argument
  (`transformParamsJson`). Expression transforms see neither. The frame lane reads the library
  from `FrameBuilder::ProjectSnapshot` / `m_frame.transformLibrary` (collected on the GUI thread),
  never from `ProjectModel` on the pipeline thread, so `transformLibraryChanged` re-syncs the
  snapshot (`ExternalWiring::watchProjectScripting` -> `syncFromProjectModel`) while
  `luaFastModeChanged` only recompiles; the library runs under its own compile deadline. Dry-run
  sites (editor, API) run it through `ScriptDryRun::runLuaChunk`, which arms the deadline hook and
  catches a panic. The JavaScript twin (addendum A) is `ProjectModel::transformLibraryJsCode`
  (`Keys::TransformLibraryJs`): `TransformCompiler::compileJsLibrary` evaluates it into the
  per-source `QJSEngine` global object before the IIFE entries, with the `JsWatchdog` created
  first and armed around the evaluate (`kTransformLibraryJsErrorId`, -3); the stream lane does
  the same in `StreamProcessor::setupJsEngine` under `m_jsWatchdog`. Both libraries are edited
  from the Project Editor's **Project Scripts** node through one `TransformLibraryEditor`
  (`lua` property picks the model field, highlighter and starter).
- **Hotpath**: `TransformDispatch::apply(language, uniqueId, rawValue, info)` (spec 0086 moved
  the per-dataset call out of `FrameBuilder.cpp` into `FrameBuilder/TransformDispatch`) → cached
  per-source engine pointers (`TransformDispatch::select(sourceId)` refreshes `m_lua` / `m_js` /
  `m_expr` on `sourceId` change; **no `std::map::find` per dataset per frame**) →
  `lua_pcall` / `QJSValue::call`. Single-arg transforms skip the info table / object
  allocation: `acceptsInfo` is detected at compile time via `lua_getinfo(">u")` (Lua) and
  `function.length` (JS) and stored on the per-dataset ref.
- **JS watchdog is frame-level**, not per-call. `applyDatasetValues` arms the active source's
  per-engine watchdog (`m_dispatch.jsEngine()->jsWatchdog->arm()`) once, runs the dataset loop,
  and disarms it. The 100 ms budget covers the whole frame's transforms collectively, and the
  interrupt is delivered off-thread by `JsWatchdogThread` (see Frame Parser). On timeout
  `TransformDispatch::applyJs` latches `m_jsTimedOut` (read through `jsTimedOut()`, cleared
  per pass); the user-facing notification is posted once
  from the main thread after the loop, never from the watchdog thread.
- Non-finite numeric results are rejected (`[[unlikely]]` guarded) and `rawValue` is returned —
  and, like a nil/undefined result, counted through `noteTransformError` so the `script.transform`
  problem check names the dataset instead of the wrong-looking value shipping silently (spec
  0088 R1). Expression transforms keep their documented NaN degrade and are not counted.
- **Stream-lane datasets run their transform in the `IO::StreamWorker`, not here (spec 0051).**
  That engine is worker-owned (same safe-lib sandbox, same Safe/Fast mode) and prefers
  `transform_block(samples, info) -> samples`, called ONCE per captured block with the
  dataset's samples; `info` carries exactly `sourceId`, `uniqueId`, `blockNumber`,
  `timestampMs`, `sampleRate`, `count`, `firstSampleIndex` (frozen at ship). A dataset that
  only defines `transform(value)` still works — it is called per sample on the worker, at full
  rate. A failing or watchdog-aborted block falls back to raw samples and counts an error.
- **The stream lane's JS engine now carries its own watchdog (spec 0075 A8).** A `QTimer` on the
  worker thread could no more fire during `QJSValue::call()` than one on the GUI thread could, so
  `StreamProcessor` owns a `JsWatchdog` per engine at `kWatchdogMs` (100). The **block**
  transform runs through `JsWatchdog::call` (one arm/disarm per call); the **per-sample** pass
  arms ONCE for the whole pass and checks `isInterrupted()` per iteration, exactly as the frame
  lane arms once per dataset pass rather than per call. On timeout the block's raw samples are
  re-deinterleaved and published (`restoreRawSamples`) — the source's own values, not the
  half-transformed mixture the abort produced — and `transformTimeoutCount()` increments, logged
  once per worker. That counter is **pulled** on the 1 Hz tick like every other worker counter
  (spec 0033); the lane never signals a timeout. The Lua side is separate and keeps its own
  `QDeadlineTimer` + count hook, and a Lua timeout surfaces as a `pcall` failure counted as a
  transform *error*, not as a timeout, so it does not take the `restoreRawSamples` path. **Fast
  mode installs no hook at all**, by design.
- **An out-of-range channel clears its column** instead of leaving the previous block's samples
  in place, which used to republish stale values as if they were fresh (A12).
- **Editor**: `DatasetTransformEditor` prefills a multiline-comment placeholder when the
  dataset has no transform; `onApply` runs `validateTransform(code, language, error)` which
  returns a `TransformStatus` (`Ok` / `SyntaxError` / `NoFunction`). `SyntaxError` and
  `NoFunction` (the placeholder or any code that doesn't define `transform()`) block
  persistence and keep the dialog open with a warning, so the placeholder never persists.
- **Expression transforms (spec 0060, `transformLanguage == SerialStudio::Expression`).** A
  third mode with no script engine: `DataModel::Expression` (`Scripting/ExpressionTransform.h`)
  compiles one arithmetic expression (`v t n dt`, `+ - * / % ^`, comparisons, `? :`, a fixed
  function set, siblings by Script Alias or `{uniqueId}` / `{aliased name}`, `sample(name, k)` up to
  256) into a flat postfix `Program`; `evaluate()` is a fixed-array stack machine, allocation-
  free, bounded by the program length (`kMaxNodes` 512). One `SlotTable` per source holds the
  latest published value + a history ring for every dataset any expression of that source
  refers to; every dataset publishes its final value into it (`FrameBuilder::applyDatasetValue*`
  behind `if (m_exprEngineForSource) [[unlikely]]`), so a sibling reads "the latest published
  value" — a sibling processed later in dataset order yields the previous frame's value. The
  stream lane runs the same `Runtime::run` in `StreamProcessor::processExpressionChannels`, a
  sample-major second pass after the ordinary channels, publishing per sample, so both lanes
  are bit-identical by construction. Compile errors are `noteTransformError`'d once (dataset
  publishes raw); expression-only projects do not turn on the table-store capture flag.
  `table(name, register)` reads a DataTableStore register **read-only**, resolved to a store
  handle at compile time and read per sample through a thunk on the owning thread; the resolver
  is installed by the frame lane and the editor only, so `table()` on a stream-lane source is a
  compile error ("not available for this source") rather than a cross-thread read.
  `#` runs to end of line as a comment (`#` starts no token, so unlike `//` it cannot collide
  with division). Editor: third combo row, `DataModel::ExpressionHighlighter` (comments, numbers,
  braced titles, built-ins, call names — the JS highlighter coloured keywords this language does
  not have), the template combo is **disabled** for Expression because templates only carry
  `luaCode`/`jsCode`, the placeholder documents the whole language and ends on `v` so the default
  still compiles, and the live test compiles against the project's titles. Note `sample()` takes a
  bare or `{braced}` name, never a quoted string. Benchmark: ungated `HOTPATH_STREAM_EXPR_FPS` in
  the stream phase.

## Data Tables — Central Data Bus

User-facing naming (2026-08-19): the Project Editor section is **Variables**, table entries are
**variables**. Internally everything below keeps the original register/table vocabulary
(`RegisterDef`, `registers` JSON array, `project.dataTable.*` command ids).

- `DataModel::DataTableStore`: flat pre-allocated register store, **no hotpath allocation**.
- **System table `__datasets__`**: auto-generated. Two registers per dataset:
  `raw:<uniqueId>`, `final:<uniqueId>`. Populated by FrameBuilder during parsing **only while
  capture is armed** (spec 0086, `m_captureDatasetValues` in [dataflow.md](dataflow.md) "Cached
  Hotpath Flags"): a parser or transform script that *names* a table helper
  (`TableApiScan::referencesTableApi`, scanned at load/compile time), or a live external user
  holding a `FrameBuilder::TableApiUserLease` (control script, macro, Canvas painter, Live output
  widget, the transform editor's preview). Parser and transform engines install the helper names
  only (`ScriptApiCall::TableApi::NamesOnly`) and never arm; every `injectTableApi*` is paired
  with `releaseTableApiUser()`. `project.dataTable.getValue` is a plain reader and does not arm,
  so a `__datasets__` register read over the API is live only while something in-app reads it.
- **User tables**: defined in project JSON under `"tables"`. Registers are `Constant`
  (read-only at runtime) or `Computed` (writable by transforms, **persists across frames** —
  no automatic per-frame reset). The `defaultValue` is the value at project load only.
  Computed registers are the natural place for filter state, integrators, edge counters,
  and latched flags; for a "clear me each frame" effect, the transform writes the reset
  value explicitly at the top of an early dataset.
- **Transform API** (injected at compile time): `tableGet`, `tableSet`, `datasetGetRaw`,
  `datasetGetFinal`. Lua = C closures; JS = `TableApiBridge` QObject.
- **Thread routing (spec 0051 M5) — one rule, both languages.** The store's single writer is the
  pipeline thread. `DataModel::readTableView` / `writeTableStore` (templates in `DataTable.h`)
  are the *only* definition of how a script reaches it, and both the JS `TableApiBridge` and
  the Lua C closures go through them, carrying the same `DataModel::TableApiContext`
  (`store` + `owner` + `mirror`). Reads: live store when the caller owns it (parser and dataset
  transforms), the GUI-side `DataTableSnapshot` mirror on the GUI thread (painters, editors,
  dialogs), the live store behind `PipelineHost::runOnObjectThread` for any other worker
  (control script, macros, stream-lane transforms). Writes: direct / queued fire-and-forget from the GUI / blocking
  elsewhere. **Never make a GUI-thread read block on the pipeline thread** — the wait spins a
  nested `QEventLoop` that fires the display tick and re-enters the very script that is
  mid-call, and at 26 reads per painter frame it blew the 250 ms watchdog outright.
- **The mirror.** `DataModel::TableSnapshotChannel::publish()` (pipeline, spec 0070) copies the store into a
  4-slot SPSC ring only when `generation`/`writeClock` moved; `FrameBuilder::drainTableSnapshot()` (GUI)
  adopts the newest and requests the next, once per display tick, before `Dashboard::updated()`.
  It is one tick stale by construction, and armed only by `TableSnapshotChannel::noteGuiUser()` — i.e. when a
  script engine is wired up *on the GUI thread*, so pipeline-side transform engines never make
  the builder pay for a snapshot nobody reads.
- **Lua closures: resolve, route, then push.** A `lua_State` belongs to one thread, so no
  `lua_*` call may appear inside a routed lambda — read the arguments, route the pure store
  access, push the result after. This is also why `luaDatasetSelector` runs `luaL_checkinteger`
  up front: its error `longjmp` must unwind the Lua state's own thread, not the pipeline's.
  The interned-pointer fast paths (`getByInternedKey`, `getDataset*ByAliasInterned`) are valid
  **only** on the store thread — they key on raw `lua_State` string pointers, which mean nothing
  across states — so off-thread callers take the QString-keyed lookups instead.
- **Processing order**: group-array then dataset-array. A transform sees raw of ALL datasets,
  final of EARLIER datasets only.
- `TransformDispatch::apply` returns `QVariant` (double or QString). `Dataset` has
  `rawNumericValue`/`rawValue` snapshots and `virtual_` (no frame index — transform-only).

## Control Script — Worker Thread, apiCall Only

The control script runs on a worker thread with apiCall only: `ControlScriptWorker` evaluates
setup()/loop() in its own QJSEngine and installs ONLY `__ss_bridge` (apiCall marshalled to the
GUI thread via `BlockingQueuedConnection`) — never the direct helper bridges (`__ss`,
`__ss_db`, ... wrap main-thread singletons and must not execute off-thread). The SDK prelude
(`app/rcc/api/prelude.js`, embedded into `SerialStudio.js` by `scripts/generate-sdk.py`)
defines control-mode fallbacks that re-route the friendly globals through apiCall:
`notify*` → `notifications.*`, `tableGet`/`tableSet` → `project.dataTable.getValue`/`setValue`
(live store values; `DataTablesHandler`, backed by `FrameBuilder::tableStore()`).
`datasetGetRaw`/`datasetGetFinal` remain parser/transform-only. `io.getLatestFrame` returns
`ageMs` (steady-clock ms since capture) for staleness watchdogs — never compare its monotonic
`timestampMs` against `Date.now()`. A new control-script global must follow the apiCall
fallback pattern; installing a direct bridge on the worker engine is a threading bug. Dataset
transforms re-run only on frame arrival, so table writes made while the device is silent
don't render until the next frame. Two SDK calls close that gap, both running the same
transform-only pass (`reprocessDatasetValues`) over the live frames (per-source frames when
populated, else `m_frame`) and sharing the private `republishFrames(RepublishLane)` helper:
`reprocessFrames()` (`dashboard.reprocess` → `FrameBuilder::reprocessFrames`, the dashboard
lane) runs **synchronously for non-GUI callers** (the control-script worker waits via
`invokeOnBuilderThreadBlocking`; a GUI-thread caller queues the pass and gets `false`) and publishes to `Dashboard::hotpathRxFrame` directly, skipping
the sink fan-out so a synthetic refresh never re-records samples already
exported on arrival; `dashboardTick()` (`dashboard.tick` → `FrameBuilder::dashboardTick`,
the export lane) runs synchronously under the same caller rule: the call seeds the source frames (from the project
template when none has arrived yet, so it works from the very first `loop()`) and runs one
export-lane `republishFrames()` immediately, publishing *through* `BlockPublisher::publish` so a table-driven
control-script simulation both renders and feeds the CSV/MDF4/session/MQTT/API exports (still
gated on `m_anyAsyncSink`). Every tick renders its own frame, so a per-frame control-script
curve (a Lorenz attractor, for example) is not decimated. The `dashboard.tick` response
reports `published`. (Spec 0023 briefly deferred and coalesced this into the UI-timer window;
that was reverted because it jagged per-frame curves. CSV interval-snapshot mode remains the
export-rate bound.)

**Waiting on the user (`ui.window.showMessageBox` with `wait: true`, spec 0120).** Only
`ControlApiMarshaller::dispatch` opens `API::UserWaitScope(true)`. The control script's
setup()/loop() and JS macros (`MacroWorker` shares the marshaller) may block on a modal dialog.
A parser, transform, `onConnect()`, Lua macro (GUI-synchronous through `ScriptApiCall`) or remote
client is refused, because each sits on a path that must not stall. The handler reopens the
scope as false around the modal loop, so a command dispatched inside it never inherits it. Both
bridges (`ControlApiBridge::call`, `MacroApiBridge::call`) disarm their watchdog for every apiCall
and re-arm after, so wait time is never billed and a deadline that passed mid-wait cannot
interrupt the engine in the gap inside `arm()`; the macro bridge re-arms before a stop throws, so a
macro catching it stays bounded. One API box at a time: `UserWaitScope` holds the open box's
closer and the marshaller whose script waits on it, and a second request is refused while it
shows. A stop belongs to one run, not to the worker: `ControlApiMarshaller::stopRun()` ends the
active run, and the owner passes `nextRun()` with each start (the control script through
`start(code, run)`, macros by beginning the run GUI-side before the queue, as their stop flag
does), so a stop is never erased by the next start nor inherited by it. After a stop the
marshaller refuses the run's posted dispatches, every apiCall throws instead of answering,
`delay()` and `deviceWriteAndWait` return early, `cancelWaitingBox(marshaller)` closes that script's box and no other, and the worker ends
the run without a `scriptError` (a stop is not a script error). `ControlScript::shutdown()` with
its box open closes it and returns unlatched; `ModuleManager::onQuit`'s latched `aboutToQuit`
pass re-calls it once the stack has unwound and joins. An automation `ui.automation.key` Escape
closes the box with the cancel answer (`listWindows` reports it as `dialog`), and the modal loop
opens an empty `DispatchPolicyScope` so nothing dispatched inside it inherits the script policy.
A new modal command must gate on the same scope and register a closer.
Enforced: pytest:test_message_box.py::test_static_only_the_script_marshaller_grants_wait,
pytest:test_message_box.py::test_a_stop_mid_api_call_is_no_script_error, ctest:tst_message_box_gate.

**A project's scripts are refused a few commands (spec 0120).** `CommandHandler::execute` (the
only `ICommandExecutor`, used by the parser, transforms, control script and macros) dispatches as
`CommandOrigin::Script` and opens a `DispatchPolicyScope` over `API::ScriptCommandPolicy`, AFTER
the trusted `RemoteDispatchScope` (which would otherwise shadow it). Refused, with an error and no
prompt: extension repository and install/uninstall commands, the licensing mutators,
`ui.automation.click` and `ui.automation.key` (a script that drives the windows does anything a
person can, and the Macros window's Lua keeps `os.execute` with no launch consent because only a
person is meant to type there; the four reading commands and `ui.window.showMessageBox` stay),
`project.open` of any file but the project's own (a dry run included; the opened file's launch
consent would become the open project's, see [io.md](io.md) "Opening a Link"), and
`project.save` to any file but the project's own (checked after the saver's `.ssproj` suffix,
case exact), through `askPath`, or with no project file (both open a Save dialog per call). Remote
clients and the AI assistant keep their
own gates. A script is still trusted for everything else, and the launch consent stays the one
question per project. Enforced: ctest:tst_script_command_policy,
pytest:test_message_box.py::test_static_script_refusals_live_in_one_place.

## Control Script — Per-Connection Lifecycle

The control-script lifecycle is per-connection and force-restarted: `ControlScript`
edge-tracks `shouldRun()` (`m_shouldRun`) and on every rising edge queues stop-then-start, so
each connection gets a fresh engine (top-level state resets, setup() re-runs). `stopWorker()`
always queues the idempotent worker stop even when `m_running` is false — a worker/GUI
desync must never keep an old engine alive across a cycle — and a setup() exception stops
the worker (loop never arms with the GUI showing stopped). `FrameBuilder::onConnectedChanged`
clears `m_latestFrames` on BOTH edges: with the API server on, `m_captureLatestFrame` stays
true across a disconnect, and a stale retained frame would otherwise leak into the next
connection's `io.getLatestFrame`/`newFrame()`. `controlscript.dryRun` compile-checks source
in a throwaway GUI-thread engine (stub `__ss_bridge` + SDK prelude + `JsWatchdog`) without
installing it; `controlscript.getCode`/`setCode` are registry aliases of `get`/`set`. The
agent-facing globals reference is `:/ai/docs/control_script_js.md`
(`meta.fetchScriptingDocs{kind:'control_script_js'}`; allow-lists in
`ContextBuilder::scriptingDocFor` AND the `meta.fetchScriptingDocs` entry in
`ToolDispatcher`'s tool table, dispatched by `AI::MetaToolRunner::runScriptingDocs` (spec 0070), plus
`rcc.qrc`).
