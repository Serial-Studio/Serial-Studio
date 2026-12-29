# Per-Dataset Value Transform (Lua)

LuaJIT (Lua 5.1 syntax and semantics) mirror of the JS transform API. Use Lua
when your team is Lua-fluent or when you want closure-captured local state
semantics. Absent: `//`, the bitwise operators `& | ~ << >>` (use
`bit.band`/`bit.bor`/`bit.lshift`/`bit.rshift`), `string.pack`/`unpack`, `utf8`,
`table.move`, `math.tointeger`, and `os` (no `os.time`/`os.clock`; use
`info.timestampMs` for time).
(When the project's opt-in `changeDrivenTransforms` property is on, a computed
dataset's transform is skipped on a frame where none of the table
variables/datasets it reads changed; input discovery is automatic.)

## Contract

```lua
function transform(value)
  return value
end
```

- `value` is a Lua number (or string for string datasets).
- Return a finite number (or a string, which is used as the value). NaN/Inf
  and `nil`, table or boolean returns fall back to the raw value and record
  a "transform returned NaN" / "transform returned no value" error.
- `params` is a global in the transform's chunk environment: the dataset's
  parameter map (a table of name -> value), e.g. `params.gain`.

## Computed vs regular datasets

Set `virtual: true` on the dataset **only** when the transform has no
parser-supplied `value`, i.e. its output is built purely from peers,
tables, or constants (e.g. `Power = Voltage * Current`). A transform
that USES `value` (unit conversion like `km/h = m/s * 3.6`, EMA
smoothing, calibration, deadband) stays a regular dataset. Rule of thumb: if
the body references the `value` argument, leave `virtual` alone.

## Isolation

Each dataset's chunk is loaded with its own per-dataset environment table
(a `setfenv`-style chunk environment; LuaJIT has no `_ENV`), so even globals — including `function transform` —
are private per dataset; top-level `local` declarations are additionally
chunk-private. Two datasets that define `local ema = 0` get independent
state, even though the Lua state itself is shared across the source.

```lua
local ema = 0
local alpha = 0.2

function transform(value)
  ema = alpha * value + (1 - alpha) * ema
  return ema
end
```

## Notifications (Pro)

`notify`, `notifyInfo`, `notifyWarning`, `notifyCritical` and `notifyClear` (with
the `Info`/`Warning`/`Critical` constants) are Pro-only. Without a Pro license or
trial the Lua calls are silent no-ops (one warning is logged per session).

## Shared-table API

Functions injected into the Lua state:

```lua
tableGet(tableName, registerName)      -- -> number | string
tableSet(tableName, registerName, v)    -- user tables only
tableHandle(tableName, registerName)    -- -> handle (number), or -1; resolve ONCE at load
tableHandleMany(tableName, registers)   -- -> table of handles
tableGetH(handle)                       -- read by handle (fast path; no name lookup)
tableSetH(handle, v)                    -- write by handle (computed variables only)
datasetGetRaw(uniqueId | "alias")       -- raw value, this frame
datasetGetFinal(uniqueId | "alias")     -- final value of an earlier dataset
checksum(algorithm, data)               -- digest as a byte string, wire order; data = string | table of bytes
checksumHex(algorithm, data)            -- same digest as lowercase hex
checksumAlgorithms()                    -- {"XOR-8", "MOD-256", "CRC-8", "CRC-16", "CRC-16-MODBUS", ...}
```

Both take **either** a numeric `uniqueId` **or** a string `alias`: a string arg
is ALWAYS an alias, a number ALWAYS a uniqueId (no coercion). Unknown alias
returns `nil` with a one-time warning, like an unknown `uniqueId`. An alias is
an optional, unique, user-set name from the Project Editor; it survives
`uniqueId` renumbering and mirrors as `__datasets__` variables `raw:<alias>` /
`final:<alias>`. The `datasetGetRaw("dt_ms")` example below reads a peer by alias.

Naming any of these helpers (`tableGet`, `tableSet`, `tableHandle`, `tableHandleMany`, `tableGetH`,
`tableSetH`, `datasetGetRaw`, `datasetGetFinal`) anywhere in a transform, the shared library, or a
parser script is what switches on the per-frame `raw:`/`final:` mirror; a project that names none
of them skips it entirely, and a helper name assembled at runtime (`_G["table" .. "Get"]`) is not
detected.

For a transform that hits the same variables every call, resolve handles once in a top-level
local and use `tableGetH`/`tableSetH` instead of the name-keyed calls. A stale handle (after a
table-definition edit) is a safe no-op; the script re-resolves on its next load.

A table inside folders is addressed by its full path: parent folder titles
joined with `/`, then the table name (`"Telemetry/BMS/State"`). A top-level
table is just its bare name. The same string is the `table` argument to the
`project.dataTable.*` API commands, and `project.dataTable.list` reports each
table's `path`. The path uses folder *titles*, so moving or renaming a folder
changes it (and stales any handle resolved against the old path).

User-table variables are either `Constant` (immutable, set at project
load) or `Computed` (writable from transforms). Computed variables hold
the last value written **indefinitely**; there is no per-frame reset.
That's what makes them the natural place for filter state, integrators,
edge counters, and latched flags. The variable's `defaultValue` is the
starting value at project load, not a recurring reset.

## Compatibility shim (LuaCompat)

Same shim as the parser API:

- `math.log10(x)` and `math.pow(a, b)` aliases.
- Full `bit32` library.
- `unpack(t)` for `table.unpack(t)`.

## Console logging

Same API as the parser: `print(...)` plus `console.log/debug/info/warn/error`
all land in the application console (`error` always raises an app
notification; `warn` notifies only when *Route warnings to notifications*
is enabled, off by default); script log lines are also mirrored to stdout
by the application's message handler. Transforms run on every frame for
every dataset — latch or rate-limit logging with a local flag, and remove it
from shipped projects.

## Examples

### EMA smoothing

```lua
local ema = 0
local alpha = 0.2

function transform(value)
  ema = alpha * value + (1 - alpha) * ema
  return ema
end
```

### Calibration

```lua
function transform(value)
  local offset = tableGet("Calibration", "offset")
  local scale  = tableGet("Calibration", "scale")
  return (value - offset) * scale
end
```

### Cross-dataset compute

```lua
function transform(dx)
  local dt = datasetGetRaw("dt_ms")
  if dt and dt > 0 then
    return (dx / dt) * 1000
  end
  return 0
end
```

### Hysteresis

```lua
local last = 0
local threshold = 0.05

function transform(value)
  if math.abs(value - last) >= threshold then
    last = value
  end
  return last
end
```

### Running integrator via Computed variable

```lua
-- Computed variable Trip.litresUsed (defaultValue 0) persists across
-- frames, so the running total accumulates session-long.
function transform(litresPerHour, info)
  if not info then return tableGet("Trip", "litresUsed") or 0 end

  local prevTs = tableGet("Trip", "lastTsMs") or info.timestampMs
  local dtMs   = info.timestampMs - prevTs
  tableSet("Trip", "lastTsMs", info.timestampMs)

  local delta = (litresPerHour / 3600.0) * (dtMs / 1000.0)
  local total = (tableGet("Trip", "litresUsed") or 0) + delta
  tableSet("Trip", "litresUsed", total)
  return total
end
```

## Performance

Lua is fast at the call boundary. Avoid `string.format` in the hot path,
avoid `pcall` unless you expect failures, and prefer arithmetic
to table lookups when you can.

## Frame metadata: second `info` argument

```lua
function transform(value, info)
  -- info.frameNumber : integer, per-source counter (1-based, monotonic)
  -- info.sourceId    : integer
  -- info.timestampMs : integer, monotonic ms (steady clock, NOT wall clock)
end
```

Existing one-arg transforms keep working unchanged (Lua ignores extra args).
`timestampMs` is a monotonic counter; use it for deltas, not absolute time.

```lua
local lastTs = 0
function transform(v, info)
  if info.timestampMs - lastTs >= 100 then
    lastTs = info.timestampMs
    deviceWrite("PING\n")
  end
  return v
end
```

## Firing project actions: `actionFire()`

```lua
actionFire(actionId) -> { ok = true } | { ok = false, error = "..." }
```

Triggers an existing project Action by its stable `actionId` (NOT its
index). Reuses the action's prebuilt payload, encoding, and timer mode.
Calls are logged `[actionFire] id=N index=M ok`.

## Device output: `deviceWrite()`

```lua
deviceWrite(data, sourceId?) -> { ok = true } | { ok = false, error = "..." }
```

- `data` is a Lua string (8-bit clean).
- `sourceId` is optional; default is the source the dataset belongs to.
- Synchronous, fire-and-forget. Does not throw. Calls are logged as
  `[deviceWrite] source=N bytes=M written=K`, at most one line a second per
  source: a later line ends in `(+N more)` for the calls it stands for.

Use for **closed-loop control**: compute a setpoint from a sensor value and
push it back to the device on the same frame.

```lua
local kp = 4.0
function transform(temperature)
  local sp = tableGet("Control", "setpoint") or 25.0
  local pwm = math.max(0, math.min(255, kp * (sp - temperature) + 128))
  deviceWrite(string.format("PWM=%d\n", math.floor(pwm + 0.5)))
  return temperature
end
```

Transforms run on every frame, so be conservative: latch repeated actions
with a local flag, or rate-limit with a counter, to avoid saturating the
link.

## Dashboard controls

Seven UI helpers, all returning `{ ok = true }` or `{ ok = false, error = "..." }`. None of them log. Latch with a local flag so each call fires once per state transition, not every frame.

```lua
clearPlots()                          -- wipe plot/multiplot/FFT/GPS/3D/waterfall
setPlotPoints(n)                      -- horizontal sample window (n >= 1)
setTerminalVisible(visible)           -- bool
setNotificationLogVisible(visible)    -- bool
setClockVisible(visible)              -- bool
setStopwatchVisible(visible)          -- bool
setActiveWorkspace(idOrName)          -- workspaceId (int >= 1000) OR title
```

Example: any reading at the device's reboot sentinel value (>= 9999) wipes the plot history so the new boot draws cleanly.

```lua
function transform(value)
  if value >= 9999 then
    clearPlots()
    return 0
  end
  return value
end
```

These affect the active dashboard window only. They do NOT modify the project file or the user's persisted preferences.

## Errors

A Lua error logs a watchdog warning and the raw value is used. Returning
`nil`, a table or a boolean (or NaN/Inf) falls back to the raw value and records
a transform error; a string return is accepted as the value. Don't rely on
errors for control flow.
