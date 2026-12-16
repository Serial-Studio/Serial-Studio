# Project Basics: sources, groups, datasets, actions

A Serial Studio project is the bundle of configuration the dashboard
needs to interpret data from one or more devices.

## The four nouns

- **Source**: one connected device. Identified by sourceId. Has a bus
  type (UART, Network, BLE, ...), bus-specific config (port, baud,
  host), and its own frame parser. A project can have multiple sources;
  `sourceId = 0` is the default.
- **Group**: a logical bundle of related datasets, with a display widget
  type (DataGrid, MultiPlot, Accelerometer, GPS, Canvas, ...). One
  group → one tile-shape on the dashboard.
- **Dataset**: one channel of incoming numeric (or string) data. Maps
  one position in the parser's output array. Has visualization options
  (plot, FFT, bar, gauge, compass, waterfall, meter) as bit flags. Lights are
  not a dataset option: put the dataset in a group with `widgetType` 11 (LEDPanel).
- **Action**: a button on the toolbar that transmits a fixed payload.
  Optional repeat-on-timer.

## The relationships

```
Project
├── sources[]            (one or more connected devices)
│   └── frameParser      (per-source JS or Lua script)
├── groups[]             (visualization bundles)
│   └── datasets[]       (per-channel data)
│       └── transformCode (optional, runs after parse)
├── actions[]            (toolbar buttons)
├── workspaces[]         (dashboard tabs; pin widgets here)
└── tables[]             (data-bus variables; central state)
```

## Before you read further: `project.batch` exists

If the user's task involves editing more than ~5 datasets/groups/widgets,
or creating an array of similar datasets, **scroll to the "Bulk edits"
section now**. `project.batch` and `project.dataset.addMany` are the
canonical answers, and using them up-front saves an entire conversation
turn over discovering them after a 30-call sequence stalls. Before the
first use, call `meta.describeCommand{name: "project.batch"}`. That
call keeps you from inventing parameter names.

## Listing the project

The model's most-used reads:

```
project.snapshot        // PREFERRED for broad context: sources, groups +
                        // datasets, workspaces summary, shared-tables summary
                        // -- one round trip. Pass verbose=true for parser
                        // code + source-level frame settings.
project.getStatus       // top-level: title, modified, mode, counts
project.group.list      // every group + datasetSummary + compatibleWidgetTypes
project.dataset.list    // every dataset across all groups
project.source.list     // every source with bus + parser info
project.workspace.list  // every dashboard tab
project.dataTable.list  // every user-defined shared table
project.validate        // semantic consistency check
meta.snapshot           // composite across ALL subsystems (io + dashboard +
                        // project); broader than project.snapshot
```

For a SPECIFIC dataset, prefer the resolvers over walking the tree:
```
project.dataset.getByPath { path: "Group/Dataset" }
project.dataset.getByPath { path: "Source/Group/Dataset" }
project.dataset.getByTitle { title: "...", groupId?, sourceId? }
project.dataset.getByUniqueId { uniqueId: ... }
```

The `uniqueId` parameter also accepts a string dataset **alias** (a JSON
string is treated as an alias, a JSON number as a `uniqueId`) — on
`getByUniqueId`, `project.dataset.move`, and `assistant.dataset.resolve`. An
alias is an optional, unique, user-owned name set via
`project.dataset.update { alias: "..." }` (empty string clears it); it is
separate from `uniqueId` and survives `uniqueId` renumbering. Aliases come
from the user/editor — don't invent them.

`group.list` is denser than `dataset.list`: it shows groups and a
summary of each dataset (title, units, uniqueId, etc.). Use it when
you need group-level metadata; use `project.snapshot` when you need
the whole picture in one shot.

## Identifiers: what's stable, what's not

- `sourceId`, `groupId`, `datasetId`, `actionId`, `widgetId`,
  `workspaceId`: integer ids assigned on creation. **Stable until a
  reorder/move/duplicate/delete.** `project.dataset.move` /
  `project.group.move` renumber adjacent items; cache nothing across
  those calls.
- `uniqueId` (on datasets): OPAQUE runtime handle used by
  `datasetGetRaw/datasetGetFinal` and the system `__datasets__` table.
  Read it from `project.dataset.getByPath`, `project.dataset.list`, or
  `project.snapshot`. **Don't compute it.** It's allocated from a
  persisted project-level counter at creation and stays stable across
  reorders and moves; never derive it arithmetically.
- `index` (on datasets): the position in the parser's output array.
  1-based. The user sets this; the parser's `parse(frame)[i]` maps to
  the dataset whose `index` is `i + 1`. **Patchable** via
  `project.dataset.update {index: N}`. Bulk renumbering (e.g. compacting
  40 datasets to indexes 1..40) should go through `project.batch` to
  avoid per-call autosave restarts.

## Operation modes

The dashboard has three operation modes (`AppState::operationMode`):

- **0 = ProjectFile**: the normal one. Project loaded from a `.ssproj`
  file, full editor + dashboard.
- **1 = ConsoleOnly**: terminal-only. Frame parser bypassed; raw bytes
  go straight to the console. No dashboard. Good for raw-protocol
  debugging.
- **2 = QuickPlot**: line-based input (CR/LF/CRLF); the line format is detected
  from the first numeric line (comma, semicolon, tab or space separated values,
  name:value pairs, unit suffixes, one-line JSON; a /* */ wrapper is removed; text
  lines are ignored). Auto-generates groups, datasets and widgets. No project file
  until Save as Project, which writes one with the matching Built-In template.
  Good for one-shot prototyping.

Mode is sticky (persisted to QSettings). Switch with
`dashboard.setOperationMode{mode}`, which applies at once. Loading,
saving or generating a project (`project.open`, a save, an importer's
generated project) also requests ProjectFile, but only applies it at
once while disconnected: while a device is connected or connecting the
switch waits until the link drops, so the running session keeps its
mode. Check `dashboard.getStatus` for the current mode, and call
`dashboard.setOperationMode{mode: 0}` when the switch must happen now.

## Device declarations

A device running the SerialStudio firmware library can declare its own
dashboard: one line starting `#ss` plus a wire-version digit (`#ss1{...}`),
sent at power-up and whenever the app's `#ss?` request arrives (the request is the
Preferences > Plotting switch Ask Devices for Their Dashboard, off by default). In Quick Plot
it replaces format detection and builds the groups and datasets; Save as
Project writes them out. The keys inside it are project keys (a dataset's
`title`, `units`, `widget`, `plotMin`, ...), so a declared dashboard is edited
with the same `project.*` commands as any other. In Project File mode a
differing declaration only raises a notification; the user decides with the
Use Device Dashboard button (`project.declaration.adopt`, always confirmed,
refused with unsaved changes unless `discardChanges` is true) or Keep Project
(`project.declaration.keep`), and `project.declaration.get` reports the last
declaration. Call it a
declaration, never a manifest or a descriptor.

## The checkpoint loop

Successful mutating AI tool calls schedule a debounced checkpoint (~1s),
recoverable through `assistant.restore`. The project file on disk changes
only on `project.save` or when the user saves. The runtime skips the
checkpoint for read-only Safe tools, meta tools, and explicit project
lifecycle commands such as `project.save`, `project.new`, and
`project.open`.

- Don't call `project.save{}` after every edit inside a batch; call it
  once when the user asks for their work to be saved.
- Do call `project.save{filePath: "..."}` when the user wants Save As.
- New/empty projects without a file path cannot be saved until the user
  or `project.save{filePath}` gives them one.

## Bulk edits: STOP. Use `project.batch` / `project.dataset.addMany`.

**This is the #1 thing LLMs miss in this codebase.** Read this section
even if you skip the rest. The triggers below are not suggestions.
Treat them as required pre-flight checks.

### When you MUST use a batch endpoint

Before you issue a 2nd similar mutation in the same turn, ask: "is the
3rd one going to look like this too?" If yes, batch from the start.

- Renaming, retyping, retitling, or reindexing more than ~5
  datasets/groups/widgets in one logical edit -> `project.batch`.
- Creating 5+ similar datasets (sensor array, channel bank, multi-axis
  IMU) -> `project.dataset.addMany`. Do NOT loop `project.dataset.add`.
- Compacting/renumbering 10+ dataset `index` fields -> `project.batch`.
- Applying transforms / units / ranges to many datasets -> `project.batch`.
- "Convert all of these to gauges", "set min/max on every one of them",
  "rename everything matching pattern X" -> `project.batch`.

40 sequential `project.dataset.update` calls is 40 round-trips AND 40
autosave-debounce restarts. The batch endpoints collapse that into ONE
suspended-autosave window.

### `project.batch`: exact shape

The parameter is `ops` (NOT `commands`, NOT `mutations`, NOT `requests`).
Each op is `{command: string, params: object}`. Both fields are
required. If you only have `{command, ...}` with params spread at the
top level, the op is rejected.

```json
{
  "ops": [
    {
      "command": "project.dataset.update",
      "params": { "groupId": 0, "datasetId": 0, "title": "LED 1", "index": 1 }
    },
    {
      "command": "project.dataset.update",
      "params": { "groupId": 0, "datasetId": 1, "title": "LED 2", "index": 2 }
    }
  ],
  "stopOnError": false
}
```

Returns:
```json
{
  "results": [
    { "index": 0, "command": "...", "success": true,  "result": {...} },
    { "index": 1, "command": "...", "success": false, "error": {...} }
  ],
  "total": 2, "succeeded": 1, "failed": 1, "aborted": false
}
```

### How a batch is approved

A batch is approved as one call, and it takes the tier of its strictest op:

- The approval card lists every op, so the user sees exactly what will run.
- If any op is blocked for you (licensing, `system.*`, or a device command while "Allow
  device control" is off), the whole batch is refused before anything runs, and the
  reply names that op. Remove it and send the rest.
- If any op always needs the user's click, the batch does too, even with auto-approve on.
- An op cannot be `project.batch` or `assistant.project.bulkApply`. Batches do not nest.

Keep batches to edits of one kind. Put a delete or a project load in a separate call
so the user can approve it on its own.

### `project.dataset.addMany`: exact shape

```json
{
  "groupId":      0,
  "count":        40,
  "options":      0,
  "titlePattern": "LED {n}",
  "startNumber":  1,
  "startIndex":   1
}
```
For lights, first create the group with `project.group.add {title: "Status",
widgetType: 11}` (LEDPanel) and use the returned `groupId`; every dataset in an
LEDPanel group is a light, so `options` stays 0.

`options` accepts the bitfield (1=Plot, 2=FFT, 4=Bar, 8=Gauge, 16=Compass,
64=Waterfall, 128=Meter; 32 enables nothing) or an array of slugs (`["plot","fft"]`).
`titlePattern` substitutes `{n}` with `startNumber + i` and `{i}` with
the 0-based loop counter. Returns `{count, created: [{groupId,
datasetId, title, index, uniqueId}, ...]}`. Capture those `datasetId`s
before the next call if you need to keep editing them.

### Constraints

- NOT transactional. Already-applied ops are NOT rolled back on later
  failures. `stopOnError: true` aborts on first failure but does not
  undo. Treat as a save-suspend wrapper, not a database transaction.
- Nested batches rejected: `command: "project.batch"` inside ops is an
  immediate error.
- Hard cap **1024** ops per `project.batch` call. Split larger workloads.
- A batch you run leaves its edits in memory, so `autoSaveMode` normally
  reads `"unsaved"`. That is not a failure: don't retry, and don't call
  `project.save` unless the user asked to save. Never tell the user the
  file was saved unless `autoSaveMode` is `"flushed"`.
- `"blocked"` means another program changed the project file. Tell the
  user and let them choose: `project.save` overwrites that version,
  `project.open` with the same path loads it and drops the edits.
- Read `result.warnings` on every per-op result. `unknown_field`
  warnings mean the misnamed keys were silently dropped. See
  `api_semantics` for the unknown-field protocol.

If you would otherwise issue more than ~5 sequential mutations in a
turn: STOP. Open a `project.batch` instead. The latency and
turn-budget savings are dramatic.

## Settings that look project-shaped but live elsewhere

A few things you might look for under `project.*` live under other
scopes because they're dashboard-wide preferences, not project state:

| Setting                       | Command                                                                  |
|-------------------------------|--------------------------------------------------------------------------|
| Plot time range (visible window per series) | `dashboard.setTimeRange{seconds}` (alias: `project.dashboard.setTimeRange`) |
| Theme                         | No JSON-API command; user-set in Settings (or the `--theme` CLI flag)     |
| Operation mode                | `dashboard.setOperationMode`                                              |
| Console terminal display      | `console.set*`                                                            |

If the user asks for "more history on the plot" or "a longer plot
window", call `dashboard.setTimeRange` (or its `project.dashboard.setTimeRange`
alias; they delegate to the same handler). The seconds value is
saved per-project and restored on load.

## Glossary: terms that look interchangeable but aren't

These are the pairs and triples that LLMs (and humans) routinely
conflate. Memorize them once.

### Dataset identifiers

| Term         | Range            | Set by    | Used for                                      |
|--------------|------------------|-----------|-----------------------------------------------|
| `datasetId`  | per-group, 0..N  | API auto  | CRUD: `dataset.update / delete / setOptions`  |
| `index`      | 1-based int      | User      | Position in `parse(frame)` output array       |
| `uniqueId`   | global int       | Allocated, persisted | OPAQUE stable handle for `datasetGetRaw / Final`, xAxisId, workspace refs |

**Treat `uniqueId` as opaque.** It's allocated once from the project's
`nextUniqueId` counter when a dataset or group is created, duplicated,
or imported, and then persisted in the project JSON. Reordering,
renaming, retyping, or moving a dataset between sources does NOT
change it, so references like `xAxisId` and workspace
`WidgetRef.groupId` survive reorders.

The legacy `sourceId*1_000_000 + groupId*10_000 + datasetId` formula
is only used as a one-shot back-fill when loading projects from before
this scheme. Don't compute it; read it from
`assistant.dataset.resolve`, `project.dataset.getByPath {path:
"Group/Dataset"}`, `project.dataset.getByTitle`, or
`project.snapshot`. Duplicates always get a fresh `uniqueId`.

Workspace IDs live in a separate range, always `>= 1000`.

### Numeric ranges on a dataset

A single dataset can carry **three independent min/max pairs**, each
driving a different surface. They do NOT cascade: setting one does not
affect any other. Always define the pair(s) for every visualization
you enable on a dataset, otherwise the matching widget renders against
a default 0/0 range and looks empty / collapsed / max'd out.

| Range pair (file/response key) | API write-form (`dataset.update`) | Drives                                                                                                          |
|--------------------------------|-----------------------------------|-----------------------------------------------------------------------------------------------------------------|
| `plotMin` / `plotMax`          | `pltMin` / `pltMax`               | Y-axis on Plot / MultiPlot                                                                                      |
| `widgetMin` / `widgetMax`      | `wgtMin` / `wgtMax`               | Gauge dial, Bar fill, Compass dial, Meter arc (Compass is fixed 0–360 and ignores these). Bar/Gauge/Meter also use these to size the digital-page value box on the two-page swipe view. |
| `fftMin` / `fftMax`            | `fftMin` / `fftMax`               | Expected raw input range, used to normalize the time-domain signal to [-1, +1] before windowing + FFT. NOT a dB axis (the dB Y-axis on FFT/Waterfall widgets is fixed). |

**Naming asymmetry (read side only).** Project files (`.ssproj`) and API
responses (`project.dataset.getByPath`, `project.snapshot`) use the FULL
form `plotMin` / `widgetMin`. `project.dataset.update` takes the
abbreviated `pltMin` / `wgtMin` form and also accepts the full form as a
declared alias, so a response object round-trips back through `update`
unchanged. Prefer the abbreviated names (they are the canonical ones in
the command's typed schema) and still read `result.warnings`: a
`code: "unknown_field"` entry lists keys the API did not recognize (a
genuine typo, not one of the aliases). A success without warnings means
the update applied. After any write, verify via `dataset.getByPath` that
the response shows the new values under the full key names.
`fftMin` / `fftMax` are the same in both directions. `api_semantics`
carries the full alias list.

A gauge that runs 0–360 (`wgtMin`/`wgtMax`) might still want the
underlying plot Y-axis at −50…+50 (`pltMin`/`pltMax`): set both. See
the `dashboard_layout` skill for which widget needs which pair, the
verify-after-update rule, and full recipes.

### Value formatting: `displayFormat` vs `decimalPoints`

Two dataset fields shape **how a numeric value is rendered** — neither
changes the stored value or what transforms compute. They overlap and
are easy to confuse. Both use their FULL key name on read AND write (no
abbreviation footgun like min/max).

| Field           | Type / default | Accepts                                                        | Affects                                                                 |
|-----------------|----------------|---------------------------------------------------------------|------------------------------------------------------------------------|
| `displayFormat` | string, `"0d"` | `"auto"`, `"0d"`..`"3d"`, `"sci"`, `"hex"`, `"bin"`, printf `"%.Nf"` / `"%.Ne"` | Tick labels **and** the digital value on analog widgets (Bar/Gauge/Meter). The DataGrid reads only `"hex"` / `"bin"`. |
| `decimalPoints` | int, `-1`      | `-1` (auto) or `0`..`15` fixed places                          | The DataGrid value column; and when `>= 0` it **overrides** `displayFormat` on the Bar/Gauge/Meter value and tick labels too. |

`displayFormat` is the richer **tick/label notation** control: precision
*or* notation, scoped to the analog widgets. `"auto"` defers to the
dashboard's range-driven formatter; `"0d"`..`"3d"` force 0–3 fixed
places; `"sci"` is scientific with 2 places; printf `"%.Nf"` / `"%.Ne"`
take an explicit precision. The DataGrid does **not** read it.

`decimalPoints` is the plain **fixed-decimal-places** override. Its
primary home is the DataGrid value column (`-1` = auto, range-driven).
But when set `>= 0` it also wins over `displayFormat` on the analog
widgets — exact fixed places on the digital readout, the same places
with trailing zeros trimmed on tick labels. `-1` hands formatting back
to `displayFormat` (analog) / the range-driven default (DataGrid).

**The difference in one line:** `displayFormat` = how analog *ticks and
value* are styled (supports scientific/printf, DataGrid ignores it);
`decimalPoints` = a fixed-places override that drives the *DataGrid*
column and, when set, supersedes `displayFormat` everywhere. So: a
gauge whose tick labels should read `1.5k`-style auto but whose big
number wants exactly 3 places → leave `displayFormat: "auto"` and set
`decimalPoints: 3`. A DataGrid column that wants 2 places → set
`decimalPoints: 2` (`displayFormat` would do nothing there).

Both are settable via `project.dataset.update` and read back under the
same names; verify with `dataset.getByPath` after writing.

`"hex"` / `"bin"` render the rounded value as `0xFF` / `0b1010`: two's
complement zero-padded to `formatWidth` when a fixed-point or bit-field
`format` declares one, minimal digits with a sign otherwise. Unlike the
decimal choices they also reach the DataGrid, captions and extensions.

### Value decoders and labels (`format*`, `labels`)

Reach for these BEFORE writing a transform: they are declarative, they
keep the dataset numeric, and they are not Pro content (a transform is).

| Field                          | Meaning                                                              |
|--------------------------------|----------------------------------------------------------------------|
| `format`                       | `0` none, `1` fixed point, `2` bit field, `3` scale                  |
| `formatWidth`, `formatSigned`  | Fixed point / bit field: raw width (1..64, default 16), two's compl. |
| `formatFractionBits`           | Fixed point: raw / 2^N, N below `formatWidth` (Q15 = 16, signed, 15) |
| `formatBitOffset`, `formatBitWidth` | Bit field: N bits from bit K, never sign-extended               |
| `formatScale`, `formatOffset`  | Scale: `raw * formatScale + formatOffset`                            |
| `labels`, `labelsDefault`      | `[{value, text}]` integer keys; catch-all text for unlisted values   |

The decoder runs on the parsed value before the transform (on a computed
dataset, on the transform's result). Labels only change text: plots,
alarms and exports keep the number, and the live frame carries `label`
beside `value`. A status-word LED is a bit-field dataset per bit, all on
the same `index`. Prefer `project.dataset.setLabels` for the table: it
refuses a non-integer `value` instead of dropping the row.

### Frame detection enum (`frameDetection` field)

```
0 = EndDelimiterOnly      most common; e.g. line-based `\n`
1 = StartAndEndDelimiter  bracketed frames; e.g. `$...;`
2 = NoDelimiters          driver chunk = frame; for COBS / protobuf /
                           fixed-size or self-framing binary
3 = StartDelimiterOnly    sync word at the head; next sync ends the frame
4 = FixedLength           exactly `frameLength` bytes; optional header rule
                           (`frameHeaderMask`/`frameHeaderValue`) and body rule
                           (`frameBodyMask`/`frameBodyValue`), mask 0 = off
```

When the required delimiter for the chosen mode is empty, extraction
silently downgrades to NoDelimiters. Setting `frameStart: ""` while
leaving `frameDetection` at 1 or 3 is almost always wrong; flip
detection too.

### Decoder method enum (`decoderMethod` / `decoder` field)

```
0 = PlainText     UTF-8 text frames -- parse() receives QString::fromUtf8(bytes)
1 = Hexadecimal   hex-encoded string of the bytes
2 = Base64        base64-encoded string of the bytes
3 = Binary        raw bytes -- 1-indexed table in Lua, length-keyed in JS
```

Picking PlainText (0) for a binary protocol replaces every non-UTF-8
byte with `U+FFFD` and loses the original. COBS, Modbus, protobuf,
custom binary: ALL need `decoderMethod: 3`. For ASCII / NMEA /
CSV / AT-commands keep `decoderMethod: 0`. Hex and Base64 are
narrow choices for devices that already emit encoded payloads.

See the `frame_parsers` skill for the full pipeline picture and the
`project.frameParser.dryRun` shape that lets you exercise extraction
+ decoder + parser end-to-end before pushing code.

### Constant vs Computed variables (Variables tables)

| Kind       | Lifetime       | Writable at runtime?                      | Use for                                                |
|------------|----------------|-------------------------------------------|--------------------------------------------------------|
| Constant   | Whole session  | NO (project-static; `tableSet` no-ops)    | Calibration coefficients, thresholds, gains            |
| Computed   | Whole session  | YES via `tableSet`                        | Filter/integrator state, latched flags, cross-frame totals |

Computed variables hold the last value written **indefinitely**; there
is no per-frame reset. The `defaultValue` is the starting value at
project load only. If you want a Computed variable to start each frame
at a known value, write that value yourself with `tableSet` at the top
of an early transform. For per-dataset state isolated from other
datasets, a top-level upvalue in the transform script is still the
lightest option (see the `transforms` skill).

`project.dataTable.get { name }` returns each variable's `type` field
(`"Constant"` or `"Computed"`) along with its current value. Read it
when you need to know the kind without inspecting the raw project
JSON.

### Computed datasets: auto-detected on save

A computed dataset has no slot in the parser's output array; its value
comes entirely from its `transformCode` (typically reading peers via
`datasetGetRaw / datasetGetFinal` / `tableGet`). Set `virtual: true`
on creation, OR write a transform whose body never references `value`
(the save path auto-flags those as computed). Explicit setting is
still recommended for clarity.

### Reordering: move endpoints

`project.dataset.move { uniqueId, newPosition }` and
`project.group.move { groupId, newPosition }` reorder in place.
Workspace refs re-anchor automatically. A move renumbers `datasetId` /
`groupId` only; **uniqueIds survive reorders**. Read fresh positional
ids from the response or a follow-up snapshot before issuing more
datasetId/groupId-keyed calls.

### Schema version metadata (already in every saved project)

Every `.ssproj` file carries three root-level keys stamped by Serial
Studio at save time:

| Key                        | Meaning                                              |
|----------------------------|------------------------------------------------------|
| `schemaVersion`            | Project file format version (currently 3)            |
| `writerVersion`            | Serial Studio version that wrote this file           |
| `writerVersionAtCreation`  | Serial Studio version that originally created it     |

Use `project.getStatus` to see them on the loaded project. Older
Serial Studio versions ignore unknown keys, so a 3.4 project still
loads in 3.2 with any 3.4-only fields silently dropped.

### widgetType depends on context

Don't conflate these; they live in different namespaces:

| Where you see it             | Type                                              |
|------------------------------|---------------------------------------------------|
| `project.group.add{widgetType}` | GroupWidget enum (group SHAPE, e.g. DataGrid, MultiPlot) |
| `project.dataset.options` bit  | DatasetOption bitflag (per-dataset visualisation) |
| `project.workspace.addWidget{widgetType}` | DashboardWidget enum (the rendered tile) |

`dashboard_layout` skill has the full mapping; `api_semantics` has the
identity rules.

## Templates as starting points

For typed projects (IMU, GPS, scope, telemetry, MQTT subscriber), prefer
`project.template.apply{templateId}` over building from scratch. List
the catalog with `project.template.list`. After applying, narrate what
landed and offer to customize.
