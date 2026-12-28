# Code Style & Safety-Critical Rules

`scripts/code-verify.py` enforces this — read its `--check` output, don't re-derive the rules.
The compressed essentials live inline in `CLAUDE.md`; this doc is the full specification.

## Code Style

### Formatting

- 100-column limit, 2-space indent. Pointer/ref binds to type (`int* p`, `const Foo& r`).
- Braces: function bodies on new line, control statements on same line.
- `RemoveBracesLLVM` strips braces from single-statement bodies. `BinPackArguments` /
  `BinPackParameters` = false (one per line when wrapping).
- LF endings everywhere. ASCII-only in user-facing Markdown (CLAUDE.md and code comments
  exempt). Run `clang-format`.

### Naming

| Kind | Convention | Example |
|------|------------|---------|
| Classes / Enums | `CamelCase` | `FrameReader`, `BusType` |
| Functions | `camelCase` | `hotpathRxFrame` |
| Locals / params | `lower_case` | `frame_data` |
| Static vars | `s_lower_case` | `s_devices` |
| Private members | `m_camelCase` | `m_deviceIndex` |
| Public/protected members | `lower_case` | `sourceId` |
<!-- claim-verify off -->
| Constants / constexpr | `kCamelCase` | `kMaxBufferSize` |
<!-- claim-verify on -->
| Macros | `UPPER_CASE` | `BUILD_COMMERCIAL` |

### Control Flow

- **Max 3 nesting levels.** Early returns, early continues, extract functions.
- **No braces on single-statement bodies.** Blank line after a brace-free body on its own line.
- **Guard clauses** over nested error handling.
- **Functions: 40-80 lines target**, hard limit 100. Split bigger work.

```cpp
if (!frame.isValid())
  return;

for (const auto& g : frame.groups())
{
  if (!g.isEnabled())
    continue;

  processGroup(g);
}
```

### C++ Headers

Reference: `core/Devices/IO/Drivers/BluetoothLE.h`. Order: `Q_OBJECT` → `Q_PROPERTY` block
(clang-format off, one attribute per line) → `signals:` → private ctor + deleted copy/move
(singletons) → `public:` (`instance()` first, then `[[nodiscard]]` getters) → `public slots:`
→ `private slots:` → `private:` helpers → `private:` members.

- `[[nodiscard]]` on every non-void return.
- **Never `Q_INVOKABLE void`** — `public slots:`. `Q_INVOKABLE` is for non-void returns only.
- Christmas-tree ordering (shortest-to-longest line) within each block.
- `noexcept` on trivial const getters that only read members.
- **No in-header member init** (`int m_foo = 0;` is forbidden). Use the ctor init list.

### Signals & Connections

- `Q_EMIT`, never bare `emit`.
- `signals:` / `public slots:` / `private slots:` — never `Q_SIGNALS:` / `public Q_SLOTS:`.
- Short `connect()` on one line; long form one arg per line. Never `SIGNAL()` / `SLOT()`.
- Never `disconnect(nullptr)` as the slot — capture the `QMetaObject::Connection` and
  disconnect that.
- Never call `parseFunction.call()` directly on a `QJSEngine` parser — always
  `JsScriptEngine::guardedCall()`.

### Comments & Doxygen

**Code is the spec. Comments label sections; they don't narrate.**

**Headers (.h)** — only two kinds of comments allowed:
1. SPDX banner at top.
2. `/** @brief ... */` directly above every type-level definition: classes, structs, `enum` /
   `enum class`, top-level `typedef`, top-level `using`-aliases. One `@brief` per definition
   — helper structs and payload typedefs need their own, not just the primary class.

No function doxygen above member declarations, no trailing `/**< ... */`, no multi-tag
verbose blocks, no inline `//`. Names + types are the documentation. Exempt from `@brief`:
forward declarations, nested types inside a class body, `using Base::Base;` imports, type
aliases declared inside a function body.

**Source (.cpp)** — every function definition gets a one-line `/** @brief ... */` directly
above it. Ctors, dtors, slots, helpers, every one. No `@param`/`@return`/`@note`. Use 98-dash
`//---` banners for concern groups *between* functions. **No comments inside a function body.**
Functions are capped at 100 lines, so the `@brief` above the function plus self-explanatory code
carry it: a comment that restates or narrates the next line gets deleted, and a load-bearing
*why* is folded up into the `@brief` (lengthen the brief if needed — the brief is the right home
for the why). A genuinely-needed in-body note (a literal lookup table, a derivation, a citation)
stays behind a reviewed `// code-verify off` / `on` fence. `code-verify.py` flags every in-body
comment as `cxx-inbody-comment` (advisory; tree-sitter-located, so the `@brief` above the
function is never caught, and tooling pragmas like `// clang-format`/`// NOLINT`/`// fallthrough`
are skipped). **Forbidden**: inline EOL comments, multi-line `//` prose, `/* ... */` inside
function bodies, restating the code, AI narration ("we", "Note that", tutorial voice, "this used
to...", hedging, bare `TODO`).

**Don't fake the em-dash.** Source and user-facing Markdown are ASCII-only, so the em-dash
glyph (U+2014) is out — but the fix is to *rewrite the sentence*, not to swap in a spaced
double-hyphen ` -- `. `--` as a sentence dash is a mechanical glyph trade that reads like a
robot did the edit; recast with a comma, period, or parentheses instead. The point of
the rule is human, considered prose, not one dash glyph for another. `code-verify.py` flags it
in comments (`comment-dash-substitute`, advisory) and `documentation-verify.py` in docs
(`style-dash-substitute`); `i--`, `--i`, and `//---` banners don't match (the rule needs a
space on both sides). The whole codebase carries baseline `--` debt, so both ship as advisory
— new prose should still clear them.

**CMake: comments live in the banner, never inside the code.** A `CMakeLists.txt` or `.cmake`
file of ours explains itself in the `#---` banner above a block (or a plain comment block
directly above a top-level command). Nothing is commented inside an `if`, `function`, `foreach`
or a command's argument list, and no command carries an end-of-line comment. A why that belongs
to one branch goes into the banner under a short label naming that branch or variable. Not
linted: check with `grep -nE '^[[:space:]]+#' <file>`. Vendored trees under `lib/` are exempt.

### QML

- **Christmas-tree property order** by **total rendered line length** (shortest first).
  `id` first, blank line after.
- **Typography**: `font: Cpp_Misc_CommonFonts.uiFont` etc. Individual `font.*` sub-properties
  only in dashboard widgets that compute dynamic pixel sizes (zoom-dependent).
- **Reactive bindings**: `Q_PROPERTY` + `NOTIFY`. No comma-expression hacks.
- **Enums**: `SerialStudio.BusType`, `ProjectModel.SomeEnum`. Never hardcoded integers.
- **No inline `//` comments mid-statement**; section headers on their own line only.
- **`Cpp_ThemeManager.colors` is a `QQmlPropertyMap`** (spec 0075 G2). The bracket syntax you
  already write (`Cpp_ThemeManager.colors["highlight"]`) is unchanged, but the notify granularity
  is not: the map emits **per key**, so a theme republish that changes three colors re-evaluates
  the bindings that read those three, not every binding in the window. `Misc::syncColorMap()`
  republishes key by key and writes nothing when a key's value did not move, so a no-op
  republish notifies nothing at all. Do not cache the whole map into a local `var` and index that
  — you get one binding on the map object and lose the per-key granularity the type exists for.
- **A `Canvas` does not repaint when the theme changes.** A `Canvas` paints imperatively, so
  nothing re-runs its `onPaint` when a color it read inside `paint()` changes: it needs an
  explicit hook,
  `Connections { target: Cpp_ThemeManager; function onThemeChanged() { canvas.requestPaint() } }`.
  Every `Canvas` that reads a theme color owes one; a separator that stayed light-themed inside a
  dark window is what this rule is made of (G3). The same is true for any imperative drawing
  surface, and it is orthogonal to the per-key notify above: a property binding updates itself, a
  canvas does not.

Font helpers: `uiFont`, `boldUiFont`, `monoFont`, `customUiFont(fraction, bold)`,
`customMonoFont(fraction, bold)`, `widgetFont(fraction, bold)`. Scales: `kScaleSmall=0.85`,
`kScaleNormal=1.0`, `kScaleLarge=1.25`, `kScaleExtraLarge=1.50`.

### Performance

- Hotpaths: zero-copy const refs, `[[likely]]`/`[[unlikely]]`, static-cached singletons.
- **Never allocate on the dashboard path. Never copy a Frame.**
- KMP for single-delimiter; `CircularBuffer::findFirstOfPatterns()` for multi (single-pass,
  stack array ≤8, no heap).
- `constexpr` CRC tables. Profile first.

### Licensing

SPDX headers required: `GPL-3.0-or-later`, `LicenseRef-SerialStudio-Commercial`, or both.
Validate at system boundaries only (API input, file I/O, network). Trust internal data.

### The One Private-Qt Dependency

`app/CMakeLists.txt` links
<!-- claim-verify off -->
**`Qt6::GuiPrivate`**,
<!-- claim-verify on -->
and it is the app target's only private-Qt dependency. It is there for exactly one file: `<rhi/qrhi.h>` lives under Qt's private include
path, and `UI/Widgets/Waterfall/WaterfallRingTexture.cpp` needs it to own a `QRhiTexture` and
upload one scanline per tick instead of a whole image. QRhi is semi-public: source-compatible
within a Qt minor series only, so **a Qt minor upgrade re-checks `WaterfallRingTexture.cpp`**,
and the CMake comment says so at the point of the change. What limits the blast radius is that
the ring texture is not the only path — `WaterfallSpectrogramNodes` falls back to the 64-row
tile path whenever `WaterfallRingTexture::supported()` is false, so a moved API costs performance,
not the widget. Do not add a second private-Qt dependency without the same kind of fallback.

## Safety-Critical Code — NASA Power of Ten

Mission-critical telemetry. Hotpath violations are blockers.

1. **No `goto`/`setjmp`/`longjmp`.** No unbounded recursion — every recursive function has a
   hard depth cap (`FrameParser::parseMultiFrame` ≤2, `JsonValidator` ≤128,
   `Taskbar::findItemByWindowId` ≤3, `ConversionUtils` ≤64).
2. **Loops have fixed upper bounds.** External-data loops use explicit `kMaxIterations`.
   `while(true)` only with a provable termination invariant — document it.
3. **No allocation after init on the hotpath.** No `new`/`make_shared`/`.append()` on the
   dashboard path. Since spec 0055 the block pool draws each published
   `DataBlockPtr` from a fixed-size pool whose columns are sized once at bind (`BlockStager` on
   the frame lane, `StreamProcessor::claimBlockSlot()` on the stream lane), so staging a
   parsed row is a plain store; a slot is free exactly when the pool's shared_ptr is its only
   reference, and the hand-out aliases it (no per-block control block). Don't bypass the pool
   with a direct `std::make_shared<DataBlock>(...)` on the hotpath — that re-introduces a
   per-block heap alloc. Pool exhaustion logs once and drops, so the producer never blocks. The perf-* advisories (`code-verify.py`)
   catch accidental hot-path allocation, regex construction, locking, logging, throwing,
   large by-value params, `shared_ptr` by-value, runtime divide/modulo, `pow()`,
   `dynamic_cast`, virtual calls, large stack buffers, false-sharing, recursion in hot loops.
4. **Functions 40-80 lines, hard limit 100.** Nesting ≤3. Split into helpers.
5. **Assertion density ≥2 per function.** Pre/post-conditions + invariants. Three tiers
   (`core/Core/SSAssert.h`): `SS_ASSERT(cond, action)` — the default; condition evaluates in
   every build, release reports once per site and runs the recovery. `SS_ASSERT_HOTPATH(cond)`
   — per-frame/per-cell kernels only; compiles out under `QT_NO_DEBUG`; admissible exactly
   where SS_ASSUME is (condition restates a guard that provably already ran), never on a
   condition derived from device bytes; pinned to the hotpath TUs by the blocking
   `hotpath-assert-scope` lint. `SS_ASSUME(cond)` — zero-branch kernel spelling, carries an
   optimizer promise. Bare `Q_ASSERT` only inside a `// code-verify off` fence for conditions
   too expensive to evaluate in release. No `assert(true)`.
6. **Smallest scope.** Declare at first use. No function-top var blocks. Anonymous namespaces
   only for true file-locals.
7. **Check return values at system boundaries** (driver/file/network/API). `[[nodiscard]]`
   everywhere. `try_enqueue()` failures must be logged. JS calls go through
   `JsScriptEngine::guardedCall()`, never direct.
8. **Minimal preprocessor.** Only `#include`, `#pragma once`, `#ifdef BUILD_COMMERCIAL` /
   `ENABLE_GRPC`, platform guards. No token pasting, no variadic macros.
9. **No `reinterpret_cast`** except byte-level access (`const uint8_t*`). Prefer
   `std::bit_cast`. No raw function pointers. No `dynamic_cast` on the hotpath — refactor
   to a tag or invariant-checked `static_cast`.
10. **Zero warnings.** `-Wall -Wextra -Wpedantic`, `ENABLE_HARDENING` for production. Fix
    root cause; never suppress without justification.

## The essentials in full

`scripts/code-verify.py` is the contract — read its `--check` output, don't re-derive the
rules. Full spec and the NASA Power of Ten live in
[doc/claude/code-style.md](code-style.md). The handful you need *before* typing:

- **Format**: 100-col, 2-space indent, LF, pointer/ref binds to type (`int* p`). No braces on
  single-statement bodies; blank line after a brace-free body. Max 3 nesting levels (guard
  clauses); functions 40-80 lines, hard limit 100; translation units under 1500 lines
  (`cxx-tu-too-long` — the function cap alone let god TUs accrete a method per feature).
  Run `clang-format`.
- **Headers (.h)**: `Q_OBJECT` → `Q_PROPERTY` → `signals:` → ctor/deleted copy → `public:`
  (`instance()` first) → `public slots:` → `private slots:` → `private:`, Christmas-tree in
  each block. `[[nodiscard]]` on every non-void return. **Never `Q_INVOKABLE void`** (use
  `public slots:`). **No in-header member init** — ctor init list only.
- **Signals**: `Q_EMIT` not `emit`; lowercase `signals:`/`public slots:`; never
  `SIGNAL()`/`SLOT()`. Never `disconnect(nullptr)` as the slot — capture the `Connection`.
- **Comments**: code is the spec; label, don't narrate. **No comments inside a function body**
  (`cxx-inbody-comment`, advisory) — functions are short, so the one-line `/** @brief ... */`
  above the function plus self-explanatory code carry it; fold a load-bearing *why* into the
  `@brief`, or fence a genuinely-needed note with `// code-verify off`. `//---` concern-group
  banners live *between* functions, never inside one. No inline EOL comments, no AI narration.
  Don't fake the em-dash with ` -- ` — rewrite the sentence.
- **Naming**: `CamelCase` types, `camelCase` functions, `lower_case` locals + public members,
  `s_`/`m_`/`k`/`UPPER_CASE` for static/private/constexpr/macro (full table in the sub-doc).
- **Safety-critical (NASA Power of Ten)** — hotpath violations are blockers. The ones that
  bite: no alloc/Frame-copy on the dashboard path; fixed loop bounds + capped recursion;
  assertion density ≥2/function; `[[nodiscard]]` + return checks at every system boundary;
  zero warnings; no `reinterpret_cast`/`dynamic_cast` on the hotpath; SPDX header per file —
  first-party is `GPL-3.0-or-later` (relicensed from `-only`, 2026-07). The repo is
  REUSE-compliant: `REUSE.toml` + `LICENSES/`, `reuse lint` gates in CI.
- **Assertions are `SS_ASSERT(cond, action)`** (`core/Core/SSAssert.h`), not `Q_ASSERT`: the
  condition evaluates in **every** build; debug aborts, release reports once per site and
  runs the recovery `action` instead of the guarded code. Condition side-effect-free and
  cheap; action side-effect-complete, single statement, no top-level comma, never
  `continue`/`break` (use `SS_ASSERT_LOG(cond); if (!(cond)) continue;`). On the
  per-frame/per-cell kernels use `SS_ASSERT_HOTPATH(cond)` instead — see
  [doc/claude/architecture/kernels.md](architecture/kernels.md).
