# Architecture — Startup, Composition Root & AppState

> Part of the architecture corpus ([index](../architecture.md)). Read this file in full
> before touching ModuleManager, AppState, operation modes, singleton construction, or the
> updater. The ctor-closure rules are also summarized in CLAUDE.md under
> "Startup & Composition Root — Non-Negotiable".

## Composition Root & Construction Order (ModuleManager)

`Misc::ModuleManager` is the composition root in all but name. `initializeQmlInterface` starts the
timers, wires everything through `setupCrossModuleConnections()` (an ordered run of
`setupExternalConnections()` calls followed by `restoreLastProject()`), installs the message
handler, registers the `Cpp_*` QML context properties, then loads `main.qml`. Three standing
invariants hold it together:

- **All `setupExternalConnections()` run before `restoreLastProject()`.** Every module's wiring
  runs before `restoreLastProject()` inside `setupCrossModuleConnections`; a module that reacts
  to project load must have its wiring in place first. `restoreLastProject` is no longer the
  literal last call — `checkForUpdatesOnStartup`, a few late connects, the
  `MirrorPublisher`/`MirrorSession` construction (spec 0040) and `relocateProcessingObjects()`
  follow it. The widget-extension `rescan()` runs BEFORE it.
- **Context properties come after wiring, before the QML load.** `registerCoreContextProperties` /
  `registerCommercialContextProperties` / `registerAppMetadataProperties` run after
  `setupCrossModuleConnections()` and before `registerImageProvidersAndLoadQml` (`m_engine.load`),
  so QML never binds a half-wired object.
- **`qInstallMessageHandler(MessageHandler)` runs only after `Console::Handler` and
  `NotificationCenter` exist.** `MessageHandler` reaches both on the first warning **from any
  thread**, and since spec 0039 neither `instance()` constructs anything: each reads the pointer
  the `SessionContext` bound at adoption (spec 0077 T66) and `qFatal`s with its own name when the
  module has not been adopted yet. So a warning emitted before the composition root reached those two slots
  is not a late off-thread construction any more, it is an immediate named abort. Installing the
  handler after `setupCrossModuleConnections` is what keeps that impossible.

- **`SessionContext::current()` is first reached as the opening statement of
  `instantiateCoreModules()` (spec 0039 M2)** — the composition root takes `auto& ctx =
  SessionContext::current()` before the pinned order runs and adopts the nine owned modules
  inline as each constructs. A class that takes the context by injection can therefore never be
  constructed before the context exists. See "Session Context" below for the ownership contract.

**Known pre-order exemption (found 2026-08-28, pre-existing):** `ModuleManager` holds
`NativeWindow` by value, so its ctor runs before `instantiateCoreModules()` and reaches
`ThemeManager::instance()`, whose ctor pulls `WorkspaceManager` and `Translator` — those three
construct ahead of the pinned sequence on every platform. Benign today (order-independent
leaves), but it means a ctor init-list capture inside ThemeManager/NativeWindow cannot rely on
the pinned order; treat those files as pre-root code.

**Pinned instantiation order** (the topological order the modules must construct in, verbatim from
`instantiateCoreModules()`): the Core service set first (`Translator`, `TimerEvents`,
`WorkspaceManager`, `IconRegistry`, each reaching only Qt, bound as `Core::services()` by
`bootstrapCoreServices()`, which `main.cpp` already ran right after `QApplication`), then
[`MachineID`, `Polar`, `OfflineLicense`, `Trial`, commercial], `CommonFonts`,
`NotificationCenter`, `Misc::ProblemCenter`, `Misc::ConnectionDiagnostics`, `ThemeManager`,
`ExtensionManager`, `ControlScript`, **`ProjectModel` before `AppState`**, `FrameBuilder`,
`IO::PipelineHost`, `FrameParser` (the Pipeline module set binds here, spec 0077),
`IO::ConnectionManager`, `Console::Handler`, `API::Server`, `CSV::Player`, `MDF4::Player`,
[`Sessions::Player`, `Sessions::Export`, `Sessions::DatabaseManager`, `MQTT::Publisher`,
commercial], `CSV::Export`, `MDF4::Export`, `Console::Export`, `UI::WidgetExtensions`, and
`UI::Dashboard` **last** (its ctor takes the connection manager and reads the Pipeline set; the
handler context binds right after it).

Two entries in that list carry their own reason to sit where they do:

- **`ProblemCenter` (spec 0033) is registered right after `NotificationCenter`** — it forwards
  aggregate findings there, and its own ctor is inert (no polling, no counter reads, no singleton
  reach), so it is safe this early. `ConnectionDiagnostics` (spec 0035) follows it for the same
  reason and because the diagnostics runner reports through the problem center. Both get their
  wiring later, in the `setupExternalConnections()` block.
- **The commercial licensing block is the FIRST thing built after `Translator`** (spec 0042), and
  `OfflineLicense` and `Trial` are therefore also ahead of `restoreLastProject()`: their ctors install
  the `CommercialToken`, and anything that bakes `SerialStudio::activated()` into derived state at load
  time (auto workspaces, driver lists, dashboard layout) reads a fallback value if the token
  arrives late. Late or async activation still needs a `Polar::activatedChanged` hook — the
  pinning fixes the startup path only (2026-07-09: Plot3D degraded to MultiPlot on
  offline-activated machines). `activatedChanged` fires only on real token-validity transitions
  (`Polar::notifyEntitlementMaybeChanged()`, 2026-08-04) — redundant emissions used to loop
  live-device rebuilds. Consumer inventory:
  [../specs/0042-license-token-hardening/consumers.md](../specs/0042-license-token-hardening/consumers.md).
  Spec 0128 restored the launch wall that spec 0092 removed: in a commercial, non-runtime,
  non-activated launch `main.qml` `continueBoot()` shows `Dialogs/Welcome.qml` instead of the main
  window (first run: Start Free Trial / Enter License Key / quit; trial running: days remaining, silenced by
  `App/hideWelcomeDialog` until the last day; expired: every launch). The dialog picks its page
  only after `Trial.busy` settles, so a version bump never flashes "expired" before the
  per-version renewal. Without an entitlement the official build refuses every connect
  (`ConnectRefusal::NoLicense`, see [io.md](io.md)). A refused Pro gesture still raises
  `Core::License::requestProFeature` (handler: `Licensing::TrialGate`, a `ModuleManager`-owned
  member wired in `wireTrialGate()` AFTER `restoreLastProject()` so a boot restore never prompts;
  it shows nothing at launch), and `Trial` runs a 60 s date-rollover
  check so mid-session expiry re-publishes license state like any other transition. A GPL GUI
  root installs its own handler and the remote-dispatch probe at the same point
  (`Misc::ProFeatureNotice::install()`, in `app/src/Misc/ProFeatureNotice.cpp`): a notice with a
  link to the official build, silent when headless or remote-dispatched; without it every
  `Core::License::activated()` gate in a GPL build refuses with no feedback, because
  `Core::License::set()` is only ever called under `BUILD_COMMERCIAL`. Both handlers append
  `Misc::ProFeatureNotice::contentDetail()` for the `Core::License::kProContentFeature` intent
  (spec 0094), which names the transforms and tables that refused the connect.
  Three shapes of that block are worth naming because a QML binding reads them at paint rate:
  **`Licensing::MonotonicClock::now()` persists its anti-rewind floor at most once a minute**
  (`kPersistIntervalMs`, 60000; in between, the cached floor still catches a rewind, so the
  guarantee is unchanged while a property read costs no `QSettings` access at all);
  `Trial::daysRemaining()` is cached against the current date and invalidated on every expiry
  move; and `Polar::requestFinished(ok, reason)` is emitted exactly once per
  activate/deactivate on every path, including the pre-flight refusals, so `--activate` /
  `--deactivate` can wait on a verdict instead of a timeout. A **refused** deactivation no longer
  clears the local cache: only `deactivated == true` does.

**The `ProjectModel`-before-`AppState` rule kills a live hazard.** `AppState`'s ctor takes
`ProjectModel::instance()` unconditionally in its init list (AppState.cpp), so with the wrong order
ProjectModel would be constructed *inside* AppState's ctor on every machine. `ProjectModel`'s ctor
then calls `newJsonFile()`, which emits `groupsChanged` while AppState is still mid-init (the fenced
comment above the `newJsonFile()` call in ProjectModel's ctor exists for exactly this reason).
Constructing ProjectModel first keeps that edge out of AppState's ctor.

**The list above is machine-checked.** `scripts/doc-anchors.json` carries an `ordered` anchor,
`composition-root-order`, that extracts every construction site out of `instantiateCoreModules()`
and requires this paragraph to name them in the same sequence; `claim-verify.py` fails on a
reorder. The seven singletons whose last namespace segment is `Player` or `Export` are excluded
from the ordered capture because the doc-side match keys on that last segment alone and cannot
tell `CSV::Export` from `Console::Export`; the two companion anchors
(`composition-root-players`, `composition-root-exports`) pin their presence instead. Keep the
whole list inside one paragraph: the anchor's doc scope ends at the first blank line.

`ModuleManager::instantiateCoreModules()` (private, reached only through `composeSession()`)
enforces this order directly in code: it force-constructs every core singleton in the pinned
sequence above (ProjectModel before AppState; the four-entry commercial licensing block and the
session/MQTT block under `BUILD_COMMERCIAL`; Dashboard last), replacing the old
settings-dependent lazy first-use order. Spec `doc/claude/specs/0001-composition-root/` keeps the
ctor-edge proof; spec `0039-session-context/ctor-proof.md` re-runs it for the `SessionContext`
publication line.

**The pinned order creates a protected surface: everything reachable from ProjectModel's ctor
(`newJsonFile()`, `watchProjectFile()`, `scheduleAutoSave()`, `ControlScript::setCode`) runs
BEFORE AppState and Dashboard exist.** In 2026-07 a reach from that closure recursed the Meyers
guard and aborted at startup (`__cxa_guard_acquire detected recursive initialization`, 2026-07-07).
That class is closed for the adopted modules: since spec 0039 each is adopted after construction and
its `instance()` fails by name before adoption, and since spec 0095 the message says why
(`Core::ModuleConstruction`: still under construction, not yet constructed in the pinned order and
which constructor reached it, or outside a session). The residual hazard is a function-static
singleton (`ControlScript::instance()` and the other non-adopted ones), which the singleton
census counts (`static-cache` bucket; `code-verify.py --singleton-census --check` fails on growth).
`scheduleAutoSave()` is safe only because the empty-`m_filePath` early-return precedes its AppState
read, and `ControlScript::setCode("")` is a no-op at construction (equal code returns early).
**Re-run the ctor-edge proof when a module ctor closure gains a new function-static singleton
reach** (census-visible), not on every edit to the closure.

**MMCSS coexistence contract (Windows).** Registering the main thread with MMCSS
(`AvSetMmThreadCharacteristics`) **before the Qt message handler is installed** — or treating
the `QThread::start` priority warning it triggers as a real failure — is a mistake. Qt's default
`QThread::InheritPriority` reads the creator's raw priority (MMCSS-managed ~25, not a
`THREAD_PRIORITY_*` constant) and feeds it back to `SetThreadPriority`, which rejects it — the
thread still starts and lands at NORMAL, **its exact pre-MMCSS inherited value**, so the failure
is benign; explicit priorities (named constants, e.g. `Audio.cpp` `setPriority(HighestPriority)`)
are unaffected. The contract: register only via
`Platform::AppPlatform::registerIngestThreadWithMmcss()`, called AFTER `qInstallMessageHandler`
(ModuleManager) so the targeted filter eats the warning, and never start a QThread expecting it
to inherit the boosted band.

**The band is per thread, so each acquisition thread registers itself (spec 0075 N2).** A
`QThread` never inherits the characteristic, and a process-wide "already registered" guard would
let the first caller silence every later one, so `AppPlatform`'s latch is `thread_local` and
`AppPlatform::mmcssRegisteredOnCurrentThread()` reports it. The composition root no longer calls
the registration itself: `ModuleManager` calls `IO::PipelineHost::registerIngestThread()`, still
immediately after `qInstallMessageHandler`, which posts the registration onto the pipeline thread
with a plain `Qt::QueuedConnection` (never a blocking GUI-to-pipeline wait, never a per-frame
hop), and each `IO::StreamWorker` posts the same call onto its own event loop next to
`compileEngines`. `PipelineHost` itself lives on the GUI thread, so the post goes through
`m_frameBuilder` and is skipped entirely while `m_frameBuilder->thread()` is not the pipeline
thread: the headless and benchmark bootstraps never call `relocateProcessingObjects()`, so they
register nothing and the benchmark keeps its own direct call on the thread it drives.

**Two roles, two profiles, one latch.** `registerIngestThreadWithMmcss()` claims "Pro Audio" for a
thread whose missed deadline is a dropped measurement (the pipeline, the stream workers);
`registerRenderThreadWithMmcss()` claims "Games" for the GUI thread, so another process cannot cost
the user frames, and `ModuleManager` calls it on the GUI thread beside the pipeline post. The
renderer gets "Games" rather than "Pro Audio" on purpose: a 60 Hz repaint in the audio band starves
every other process on a small machine, including our own acquisition. Both go through the one
`thread_local` latch, so a thread cannot change profile underneath itself. On macOS the equivalent
already exists and is unrelated to MMCSS: Performance Mode pins the main thread to
`QOS_CLASS_USER_INTERACTIVE`. `tst_mmcss_registration` pins the per-thread latch and the two-role
contract (it runs on every platform: the latch is recorded everywhere, only the Windows API behind
it is skipped).

## Session Context (spec 0039)

`SessionContext` (`app/src/SessionContext.h`) is the session/application ownership split: a
plain non-QObject, non-copyable class holding ten `unique_ptr` slots — the message bus plus nine
modules: AppState, `UI::Dashboard`, `Console::Handler`, `FrameParser`, `FrameBuilder`,
`ProjectModel`, `IO::PipelineHost`, `IO::ConnectionManager`, `NotificationCenter`. `sealed()` tests
all ten. Those classes have private
ctors with `friend class ::SessionContext`; the composition root constructs them via
`SessionContext::create<T>()` and `adopt*()` inside `instantiateCoreModules()`. The contract:

- **Ctor and dtor stay empty.** Constructing a module inside the `SessionContext` ctor
  re-enters the `current()` Meyers guard from that module's own ctor and aborts
  (`__cxa_guard_acquire` recursive init). Construction lives in `instantiateCoreModules()` only.
- **INV-4: adopted addresses never change.** ~60 QML context properties hold raw pointers to
  the owned modules; a slot, once filled, keeps its address for the session. The tree-wide
  `static auto& x = X::instance();` cache and every `m_x(X::instance())` ctor capture rest on
  exactly this, and on there being one session per process: a second session would leave both
  pointing at the dead one, so neither idiom may outlive INV-4 (spec 0075, K7).
- **INV-5: the only exit from a filled slot is `shutdown()`.** `adopt*()` asserts the slot is
  empty and the pointer non-null; there is no re-adopt.
- **INV-6: `shutdown()` runs while `qApp` is alive, after the QML engine dies** (`main.cpp`,
  plus the benchmark harness). Never move it into a destructor or atexit path — that
  reinstates the `__cxa_finalize` teardown-crash class. `shutdown()` releases the Dashboard first, then
  `FrameParser`, `Console::Handler`, `ConnectionManager`, `PipelineHost`, `FrameBuilder`,
  AppState, `ProjectModel`, `NotificationCenter`, the bus last (not the exact reverse of the
  pinned order: `FrameParser` resets right after the Dashboard); update the two in lockstep.
- **Never call `SessionContext::current()` from a method body.** The one sanctioned site is the
  composition root: `adopt*()` binds the module's private `s_instance` (`bindInstance()`) and
  `shutdown()` clears it before each release, so the nine `instance()` accessors read a pointer
  and no library includes `SessionContext.h` (spec 0077 T66). The `arch-session-context-bypass` advisory and the singleton-census gate
  (`scripts/singleton-census.json` baseline; `code-verify.py --singleton-census --check` fails
  on any increase) hold the line — don't add new `instance()` reach or a casual fourth pilot.
- **Root-bound module sets (spec 0077 T71/T72).** A library never reaches another library's
  singleton: it reads one of three reference sets the root binds inside `instantiateCoreModules()`
  and clears at the end of `shutdown()`. `Core::services()` (bus, `Translator`, `TimerEvents`,
  `WorkspaceManager`, `IconRegistry`) binds in `ModuleManager::bootstrapCoreServices()`, called
  from `main.cpp` right after `QApplication` (the CLI's self-tests and the theme override construct
  Ui singletons that read it before the pinned order runs); it adopts the bus and constructs the
  four Core singletons, each reaching only Qt, and the pinned order finds it done. `DataModel::pipelineModules()` (AppState, ProjectModel,
  FrameBuilder, FrameParser, ControlScript, PipelineHost, NotificationCenter) binds right after
  `FrameParser` is adopted, which is why `FrameParser` now follows `PipelineHost` in the pinned
  order and precedes every Storage, Api and Ui construction. `API::handlerContext()` (the
  connection manager, the dashboard's frame surface, the command registry and server, the players,
  exports and the historian) binds right after `Dashboard`. `Dashboard` and `Console::Handler` take
  the connection manager by constructor; a reach before a set is bound is a named fatal.
- **Concrete-reference pilots** (spec 0077 T66 retired the `SessionContext&` ctors):
  `Misc::BackupManager`, `DataModel::ProtoImporter` and `DataModel::DBCImporter` take
  `ProjectModel&`; `API::MirrorPublisher` / `API::MirrorSession` (spec 0040) take the dashboard,
  project, app state (and connection manager) their `instance()` resolves from the adopted
  modules.

**The frame pipeline moves threads as the last wiring step (spec 0051 M3).**
`setupCrossModuleConnections()` ends with `IO::PipelineHost::relocateProcessingObjects()`,
which `moveToThread`s `FrameBuilder` and `FrameParser` onto the processing thread. Everything
before it — `restoreLastProject()`, the initial `readCode()`, every `setupExternalConnections`
— therefore runs same-thread, and only steady-state traffic crosses the boundary. The headless
and benchmark bootstraps call `composeSession()` without
`setupCrossModuleConnections()`, so they stay single-threaded by construction (which is why
the spec-0044 verifier and `--benchmark-hotpath` measure the same pipeline they always did).
The pipeline thread is joined in `stopFrameConsumerWorkers()` **before**
`SessionContext::shutdown()` frees the modules, with `prepareShutdown()` queued ahead of the
quit so Lua states and QJSEngines die on the thread that owns them.

**Every composition root goes through `ModuleManager::composeSession(BindMode)`** (spec 0095),
which runs `instantiateCoreModules()` and then `bindInterfaces()`. Both are private, so a root
cannot construct without choosing a bind mode; the schema dump's `BindMode::SchemaOnly` is the one
explicit exemption, because it publishes nothing. Construction wires nothing, and since spec 0075 the publish path
holds its pipeline as a bound pointer (`BlockPublisher::Sinks::pipeline`) rather than reaching
`IO::PipelineHost::instance()` per block; since spec 0077 the sinks are bound the same way, as
`DataModel::IBlockSink*`, and the device router's raw taps as `IO::IRawByteTap*`.
`bindInterfaces()` is the one list of all three (`FrameBuilder::bindBlockSinks()`,
`ConnectionManager::bindRawTaps()`, `PipelineHost::setRawFrameTap()`), shared by the GUI root,
`setupHeadlessSessionConnections()` and `--benchmark-hotpath`; `FrameBuilder::
setupExternalConnections()` then only wires each bound sink's `sinkActivityChanged` edge into the
cached any-async-sink flag. Skipping the bind publishes through a null host: the benchmark
segfaulted on its first flushed block for exactly that reason.

M3 (a real second session) is not started; everything above is single-context with session
id 0. Ctor-edge proofs: `0039-session-context/ctor-proof.md` (M1) and `ctor-proof-m2.md`
(M2 ownership).

## Startup Trace (spec 0137)

`Core::StartupTrace` (`core/Core/StartupTrace.h`) times the launch so a slow start names its own
stage. It is a namespace of free functions over file-scope statics, not a singleton: opening a
stage from a module constructor adds no `instance()` reach and no census entry.

- **Lifetime.** `main()` calls `begin()` unless the run is the benchmark or an early-exit CLI
  flag, so those start no watchdog thread. `runApplication()` holds a scope guard that calls
  `finish()` on every return; the `cli.process()` exits and the shortcut-verification exit call
  `cancel()` first, because they end without a window. Qt's parser leaves through `exit()` on a
  bad option, which skips the guard, so `begin()` registers an `atexit` hook that ends the
  recording and the report mutex is never destroyed: the watchdog cannot touch a dead static.
- **Stages.** `step("name")` in `main.cpp` marks sequential stages; `Scope stage("name")` nests
  inside them from `WorkspaceManager`, `CommonFonts`, `ThemeManager`, the `HID` and `USB`
  constructors, `AudioDeviceCatalog::enumerate()`, `ExtensionInstaller::reload()`,
  `WidgetExtensions::rescan()` and `AppState::restoreLastProject()`. Names are string literals
  (the table stores the pointer). Off the launching thread or after `finish()` a scope records
  nothing, so those functions stay free to call later. Never open one on the frame pipeline.
- **End of the start.** `armStartupFinish()` ends it at the first `frameSwapped` of a window that
  exists when the event loop starts, or on a 2 s timer when nothing draws (0 when headless). The
  timer path calls `finishAtOpenStep()`, so the wait for a frame is not counted as startup time.
- **Evidence.** Past 10 s (`SS_STARTUP_STALL_MS` overrides) the watchdog writes
  `startup-<timestamp>.txt` under `AppLocalDataLocation/Diagnostics` while the launch is still
  stuck, naming the open stage; on macOS it also starts `/usr/bin/sample` on the process, saved
  beside the report as `.sample.txt`. `finish()` rewrites the report with final durations
  (atomic save, so the stuck one survives a failed write). Each write prunes to five reports.
  The folder is never the workspace, which may be the thing that is stuck. Known gap: a modal
  prompt during the launch counts as startup time, since nothing cancels the recording for it.
- **Surfacing.** `Misc::StartupCheckers` registers `startup.slow` and
  `startup.workspace-fallback`. It takes the Problem Center by reference instead of reaching
  `instance()`, and `startupFinished()` requests one run only after a slow or fallback start.
  A workspace change re-runs the center only while the fallback warning is listed.

## AppState — Single Source of Truth

`AppState` (`Cpp_AppState`) owns `operationMode`, `projectFilePath`, `frameConfig`.

- `operationMode` persists to QSettings; everything else reacts to `operationModeChanged()`.
- `frameConfig` is derived from mode + project source[0]; emits `frameConfigChanged(config)`.
- Init order: all `setupExternalConnections()` first, then `restoreLastProject()`.
- `setOperationMode()` guard-returns if unchanged.

## Operation Modes

| Mode | Delimiters | CSV delim | JS parser | Dashboard |
|------|-----------|-----------|-----------|-----------|
| ProjectFile (0) | Per-source | Via JS | Yes | Yes |
| ConsoleOnly (1) | None (short-circuits) | N/A | No | No |
| QuickPlot (2) | Line-based (CR/LF/CRLF) | Comma | No | Yes |

ConsoleOnly (replaced DeviceSendsJSON, 2026-04) bypasses CircularBuffer + queue;
`FrameBuilder::hotpathRxFrame` is a no-op; raw bytes reach the terminal via
`DeviceManager::rawDataReceived`.

## Packaging-Aware Updater

`ModuleManager::configureUpdater()` resolves the QSimpleUpdater
appcast key (repo-root `updates.json`) in three tiers: the CI-stamped `ss-config.json`
(`packageType` + `arch`) read from `applicationDirPath()` (macOS also `../Resources`), then
runtime probing (`APPIMAGE` env var on Linux; `GetCurrentPackageFullName` on Windows so a
Store install is never offered the MSI), then the legacy per-OS keys. `windows-msix` is
open-url-only (Store owns updates). Three things must stay in sync: the CI stamp steps
(one per package; the Linux ones live in `scripts/ci/linux-create-appimage.sh` and
`scripts/ci/linux-native-packages.sh` -- deb/rpm are two separate ldnp runs -- while the macOS
stamp, before codesign, and the Windows portable/MSIX stamps stay inline in `ci.yml`, and MSI
goes through `-DSS_PACKAGE_TYPE` in `app/CMakeLists.txt`), the key table in `ModuleManager.cpp`,
and the `updates.json` keys (shape pinned by `tests/unit/test_updates_manifest.py`). Dev builds have
no stamp and keep today's behavior.
