# Scripts Reference

All scripts in `scripts/` are CWD-independent and write LF endings on every platform. Safe
to run from any directory.

| Script | Role |
|--------|------|
| `sanitize-commit.py` | Top-level driver: chmod (POSIX) → expand-doxygen → clang-format → code-verify --fix → clang-format → singleton-census gate (blocking) → tu-census gate (blocking) → black → documentation-verify → claim-verify gate (blocking) → ledger-verify gate (blocking) → generate-sdk → generate-command-strings → generate-command-safety → generate-property-registry (regen + --check + --check-snapshot) → registry-verify → art-verify → search-index rebuild → spec-0036 corpus-manifest refresh → code-verify --check → changed-file summary. Sanitize only — it never commits or pushes. **Not a per-commit step** (since 2026-11-07): the commit hook `.claude/hooks/commit-sanitize-gate.py` lints the staged files itself; run the whole driver when a generator input changed (`api-schema.json`, `dataset.json`, a command manifest, `command_safety.json`, doc/help) and before a push. The clang-format it uses is pinned in `tests/requirements.txt` and resolved from the wheel in `tests/requirements.lock` (falling back to `PATH`); a version mismatch stops the run rather than restyling the tree, and `--check-format` is the read-only half the CI lint job runs. `--clang-tidy` opts in `clang-tidy-verify.py --changed` right after the second clang-format pass: it prints one summary line, and a missing clang-tidy or compile database prints one line and skips without failing the run. |
| `code-verify.py` | Structural + tone linter for C++/QML/H. **A bare invocation runs `--check`**; `--fix` rewrites in place and is explicit only. `--check` regenerates `.code-report`. Errors block CI; advisories are baseline-debt cleanup. Its own fixture suite is `scripts/tests/test_code_verify.py` (one good/bad sample per rule kind, plus a ratchet that fails when a new kind arrives without one). |
| `syntax-check.py` | Compiler truth for edited C++: clang `-fsyntax-only` through the newest `compile_commands.json` under `build/` (Qt Creator's `.qtc_clangd` counts). Args are files, or `--all-changed`. Exit 0 clean / 1 diagnostics / 2 no database. The one sanctioned compiler invocation; builds nothing. Hook `syntax-on-save.py` runs it per edit. |
| `clang-tidy-verify.py` | Advisory clang-tidy runner over first-party C++ (`core/`, `app/src`, `app/tests`) under the root `.clang-tidy`, which is where the repo's deliberate style is kept off (each disabled check carries its reason). Needs an existing compile database: `--build-dir`, else the first `compile_commands.json` under `build/`; it never configures one. Takes files or `--changed` (working tree plus index, C++ sources only; a header is checked through its includer). Finds clang-tidy via `--clang-tidy`, PATH, or the Qt Creator / LLVM installs. Writes `.tidy-report` in the `.code-report` shape and exits 0 whatever it finds; `--strict` exits 1 on findings and 2 when it could not run. |
| `documentation-verify.py` | Markdown linter for AI-narration / marketing copy. Read-only; writes `.doc-report`. Targets `README.md`, `AGENTS.md`, `doc/help/**`, `examples/**/README.md` (CLAUDE.md is exempt). |
| `term-verify.py` | Terminology gate (spec 0100): one user-facing name per concept. Scans `qsTr`/`tr` literals, `app/rcc/commands/**` titles and tooltips, `doc/help`, `README.md`, example READMEs and `app/rcc/ai/**/*.md` for the banned synonyms in `scripts/term-rules.json`, which also holds the allowed pages (API Reference, Glossary, rename stubs) and line patterns. Code spans and link URLs are masked. Exit 1 on any hit; `--surface` narrows, `--summary` prints counts. CI gates on it in the docs and lint jobs. |
| `commit-shape.py` | Commit-shape gate (`scripts/commit-shape.json`): more than 60 paths needs a `Mechanical:` trailer naming the generator; a commit touching an isolated surface (licensing, the API auth/consent files, `.github/workflows/`) carries only that surface plus its tests and docs, and no trailer lifts that; a `fix(ci)` commit cites the failing run URL (the spec-born split is off: `spec_born_files` is empty, one commit per feature). `--command '<git commit ...>'` judges the index against a shell command (what `.claude/hooks/commit-shape-gate.py` runs on every commit Claude issues, adding the `Co-Authored-By: Claude` requirement; a command that stages and commits in one step is judged against the index plus the worktree, since a PreToolUse hook sees only the index that exists before the command runs), `--staged --message` judges the index, `--range A..B` audits history. Judges shape, never content: both 2026 user-facing failures were a change inside a package too large to read, on a surface nothing exercised. |
| `ledger-verify.py` | Mistakes-ledger ratchet: counts the `doc/claude/common-mistakes.md` rows whose Fix carries no `Codified:` marker or says `not yet`, and `--check` fails when that open count grows past `scripts/ledger-baseline.json`; `--accept` re-seeds after a deliberate decision (a review trigger), `--list` prints the open rows for triage. Gated in `sanitize-commit.py` and the CI lint job. |
| `claim-verify.py` | Claim checker for the AI-facing tier (`CLAUDE.md`, `doc/claude/**` minus specs, `.claude/skills/**`): every backticked repo path, `file:line` citation, Markdown link, `Class::method`, bare camelCase identifier and pinned constant is resolved against the tree. Writes `.claim-report`; blocks only on drift absent from `scripts/claim-baseline.json`. Constants live in `scripts/doc-anchors.json`, bound on both sides — the code pattern must still match and the doc literal must still appear. |
| `expand-doxygen.py` | Rewrites single-line `/** text */` into the canonical 3-line block. |
| `registry-verify.py` | Spec-0028/0036 registry lint: icon tree + command manifests + commercial-guard scan of `app/qml/Commands/` + QML icon render-size + property-manifest rules. Run after touching icons, manifests, or bindings; gated in `sanitize-commit.py`. |
| `icon-packs.py` | Spec-0115 icon packs: `check` (pack layout, fixed categories refused, ids inside the house set, tiers, `pack.json`, coverage gate, mapping and qrc consistency; called by `registry-verify.py`; exits 0 in the public tree, where the house set is private and `art-verify.py` judges the packs), `report [--sheet]` (per-pack fallbacks, a contact sheet through PySide6), `fetch-list` (Icons8 ids still to download, from `doc/claude/specs/0115-icon-packs/icons8-map.csv`), `normalize` (only the pack files git does not track), `compose` (badges and labels for the composite ids), `qrc` (regenerates `iconpacks.qrc`, or with `--art-root` only the pack lines of that checkout's `art.qrc`) and `house-sync` (normalizes only the house-set files git does not track; with `--art-root` it never lists a file `rcc.qrc` already compiles). |
| `art-verify.py` | Spec-0116 public-tree gate: every file in an art folder must appear in `app/rcc/art-provenance.json` with a matching hash and an allowed license. Fails on the Icons8 export signature, a missing `@2x` partner, a wrong pixel size or an unresolved id, and reports the stand-ins (`--require-no-standins` fails on them). Gated in the CI lint job and `sanitize-commit.py`. |
| `basic-art.py` | Spec-0116 generator for the Basic icon theme and the free art tree: renders `doc/art/drawn/` to `@1x`/`@2x` PNGs from `doc/claude/specs/0116-tango-public-icons/art-map.csv`, imports Tabler at a pinned hash for glyphs and badges, and writes `basic.qrc`, `art-free.qrc` and `art-provenance.json` to `--out`. Run by hand; the output is committed. |
| `layer-verify.py` | Layering gate for `core/` (specs 0076/0077): resolves every quoted include under `core/` and `app/`. Every layer is STRICT (`layer-upward` errors on any include outside its allowed lower layers; the ratchet machinery and `scripts/layer-baseline.json` stay, with no edge on them). `cmake-root-violation` parses each `core/<Layer>/CMakeLists.txt` and fails on an include root or a `SerialStudio::` link outside the layer's transitive graph, and on the root list linking partitions to each other. Also fails on a `core/` source owned by no CMake target or more than one (`core-unowned`), a `.cpp`/`.h` pair split across targets (`pair-split`), a CMake source entry that does not exist (`cmake-missing`), and a moved source still listed in `app/CMakeLists.txt` (`moc-double-listed`). `--json` for CI, `--verbose` for the per-edge debt table; exit 1 on any error. Runs in the CI lint job. |
| `generate-command-strings.py` | Manifests -> `core/Ui/UI/CommandStrings.cpp` (lupdate stub, "Commands" context). Hooked into sanitize-commit; `--check` gates drift. |
| `generate-command-safety.py` | `app/rcc/ai/command_safety.json` -> `core/Api/API/CommandSafetyTable.cpp`: the assistant's tiers as a constexpr table so the MCP tool hints read the same fact (spec 0112). Hooked into sanitize-commit; `--check` gates drift; exit 2 names a duplicated, non-ASCII or over-64-character name. |
| `generate-sdk.py` | `app/rcc/api/api-schema.json` -> `app/rcc/api/SerialStudio.js` / `.lua`: namespaced wrappers over the raw `apiCall(method, params)` gateway, committed and bundled. Hooked into sanitize-commit. |
| `generate-property-registry.py` | `app/rcc/properties/dataset.json` -> the four checked-in dataset-registry TUs (descriptor table, serialization, editor form, API appliers), the gRPC field ledger and the typed proto (specs 0036/0037). `--check` gates drift, `--check-snapshot` byte-compares the dataset slice of `api-schema.json`. |
| `generate-material-tiles.py` | Generates the two repeating grain tiles (rows, streaks) behind the brushed-metal theme material (spec 0113). Run by hand. |
| `csv2wav.py` | Rebuilds a WAV from a Serial Studio CSV export (`Elapsed (s)` plus per-sample columns); the audio round-trip test uses it, standalone otherwise. |
| `overlay-add-icon.py` | Stamps the `+` badge onto a base glyph to make an `add-*` editor icon at every tier, deterministically. |
| `tu-cutter.py` | Deterministic god-TU splitter: `inventory <file.cpp>` lists blocks, `cut <file.cpp> <manifest.json>` moves whole blocks verbatim into per-concern TUs and refuses unless they reconstruct the original. |
| `install-qt.sh`, `install-qt.ps1` | Install Qt (`QT_VERSION`, `QT_ARCH`) via the Qt installer with `QT_USERNAME` / `QT_PASSWORD` from the environment; CI and fresh-machine setup. |
| `code_verify_rules.py` | Module, not a CLI: the tree-sitter semantic rules `code-verify.py` imports (flag-only; skipped when tree-sitter is missing). |
| `generate-legacy-icons.py` | icon-map.csv -> `Misc::legacyIconPath()` table mapping pre-0028 icon URLs persisted in user project files. Rerun only if the migration manifest changes. |
| `osv-scan.py` | Supply-chain gate over the vendored trees in [`lib/VERSIONS.json`](../../lib/VERSIONS.json). Two legs: `version-drift` (OSV's `determineversion` hashes the tree and compares the result to the declared version -- blocking) and `upstream-lag` (newest upstream GitHub release vs the declared one -- advisory, `--strict` promotes it). Writes `.osv-report`; `--accept` re-seeds `scripts/osv-baseline.json`. Exit 2 means the check could not run, which is a failure and not a pass. Not run by `sanitize-commit.py`: it needs the network, and the answer changes without a commit. `.github/workflows/supply-chain.yml` runs it weekly and on any PR touching `lib/`. |
| `fuzz/Dockerfile` | The parser-only fuzz build (spec 0131): Clang, three Qt packages and `-DSS_PARSER_ONLY=ON`, which configures the fuzz targets without the application. `docker build` compiles them, `docker run` fuzzes each for `FUZZ_SECONDS` and writes logs and crash inputs to `/out`. The weekly `fuzz` job in `supply-chain.yml` runs exactly this. Commands: [`app/tests/fuzz/README.md`](../../app/tests/fuzz/README.md). |

`scripts/ci/` is a separate tier: the long shell the CI workflow used to inline, one file per
job (gRPC download, GPG identity, AppDir, the glibc-bundled AppImage, deb/rpm, the glibc 2.28 smoke
gate, artifact signing). They are driven by the composite actions under `.github/actions/`, take
every platform difference through environment variables, and are not meant to be run by hand.
`macos-verify-bundle.py` is the one Python member: the universal merge job runs it on the lipo'd
`.app` and fails on any Mach-O slice whose library references do not resolve inside the bundle
(issue #392); `scripts/tests/test_macos_verify_bundle.py` drives it on canned `otool` output.

Suppression: wrap a region in `// code-verify off` / `// code-verify on` (C++ and QML);
`<!-- doc-verify off -->` / `<!-- doc-verify on -->` (Markdown);
`<!-- claim-verify off -->` / `<!-- claim-verify on -->` around a deliberate reference to
something that was deleted. Suppressions are a code-review trigger — fix root cause when
possible.

Seven gates ratchet growth against a checked-in baseline instead of capping absolute size,
and each re-seeds with `--accept`: `code-verify.py --singleton-census`
(`scripts/singleton-census.json`; since spec 0077 it also resolves every `X::instance()` inside
`core/` to the library declaring `X` and fails on any cross-library reach, listing them per
edge), `code-verify.py --tu-census`
(`scripts/tu-census.json`; the gated number is excess over 1500 lines plus the single worst
file, so a split that lowers every piece passes even though it raises the file count),
`code-verify.py --dup-census` (`scripts/dup-census.json`; the gated number is the summed count
of shared 10-line normalized windows over every first-party file pair above 40 -- clone families
are invisible to a per-file linter because each file passes on its own) `claim-verify.py`
(`scripts/claim-baseline.json`), `ledger-verify.py` (`scripts/ledger-baseline.json`; the open rows of
the mistakes ledger), `code-verify.py --clock-census` (`scripts/clock-census.json`;
per-file clock reads in the `core/Storage/` export and recording workers, because the source
owns time and a worker that re-stamps a frame is the spec-0101 defect class) and
`claim-verify.py --context-budget` (`scripts/context-budget.json`; the word count of CLAUDE.md,
which every turn pays for, with the one-hop sub-doc total as an advisory). The tu-census and dup-census trees now walk `core/` too
(spec 0076), alongside `layer-verify.py`'s own core-unowned/upward-include gate. One more mode,
`code-verify.py --bus-census` (`scripts/bus-census.json`, spec 0077), is a structural gate rather
than a ratchet: every `Core::Bus` topic in `Messages.h` must have a publisher and a subscriber,
every `publish<>`/`subscribe<>`/`latest<>` token must name a declared topic, and none may sit in a
hotpath translation unit; `--accept` records the counts. CI runs it in the lint job, and the
`build-core-libraries` job builds the seven `SerialStudio<Layer>` targets alone, in order.

Vendored provenance lives in [`lib/VERSIONS.json`](../../lib/VERSIONS.json): upstream project,
release or commit, and the file inside each tree that asserts it. Update it in the same commit
that bumps a tree. `osv-scan.py` is what keeps that file honest, and `osv-scanner` itself is
deliberately not pointed at `lib/`: OSV has no upstream version index for these C libraries, so
querying it by name and version returns distro package records whose ranges say nothing about an
upstream tree. The measurements behind that are in the script's module docstring.

`.code-report`, `.doc-report`, `.claim-report`, `.osv-report` and `.tidy-report` are the cleanup checklists. If a rule appears as advisory,
that means the existing codebase has baseline debt — new code should still clear it.

## Creditable verification forms

The done-claim hook (`.claude/hooks/claim-check.py`) credits a verification run only when the
command is in a plain form it can read without guessing. A run in any other shape is not
credited, so the claim that it passed is treated as unverified.

The text it judges is the Stop event's `last_assistant_message`; the transcript is written
asynchronously and on most turns has not flushed the final message when Stop fires, so it is
read only for the turn's edits and evidence. A claim is matched on up to three readings of that
text (as written, format and control characters removed, each read as a space), so a zero-width
character inside "done" no longer hides it. Both came from PrimeFoldTools/Andon's advisory of
2026-10-28; the canary hook reads its final text the same way.

Accepted forms:

- `python3 scripts/<verifier>.py ...`, where `code-verify.py` must carry `--check`.
- `pytest ...` and `python3 -m pytest ...`.
- `ctest ...`.
- `<binary> --selftest` and `<binary> --benchmark-hotpath`.
- Optional `NAME=value` prefixes and a leading `cd <path> &&`.
- The redirects `2>&1` and `>/dev/null`.

Refused outright: any `;`, `|`, `||`, `&`, `#`, backtick, `$`, `!`, `exit` or `trap`, a
multi-line command, and an unquoted `*`, `?` or `[`. Also refused are the no-run flags
`--collect-only`, `--co`, `--setup-only` and `--setup-plan`, `ctest -N` and `--show-only`, and
`code-verify.py` with `--fix` or `--accept`, since none of those verifies anything.

The idiom is `cmd 2>&1`, never `| tail`: a pipe hides the exit status of the verifier behind the
status of the filter.

The verifier scripts the hook recognizes, in the order the hook lists them:
code-verify.py, claim-verify.py, sanitize-commit.py, documentation-verify.py, layer-verify.py, registry-verify.py
