<!--
SPDX-FileCopyrightText: 2020-2025 Alex Spataru
SPDX-License-Identifier: GPL-3.0-or-later OR LicenseRef-SerialStudio-Commercial
-->

# Fuzz targets

Each target is one `.cpp` next to this file defining

```cpp
extern "C" int LLVMFuzzerTestOneInput(const uint8_t *data, size_t size);
```

and is registered from `app/tests/CMakeLists.txt`:

```cmake
ss_add_fuzz_target(fuzz_<subject>
  SOURCES fuzz/fuzz_<subject>.cpp
          ${SS_APP_SRC}/<the production TUs it parses with>
  LIBS    Qt6::Core
)
```

Seeds live in `corpus/fuzz_<subject>/`, one file per input. The directory must exist and hold at
least one seed, and every crash a target has ever found belongs in it: the corpus is what turns a
fuzz target into a regression test.

`ENABLE_FUZZERS` is OFF in every default configure. With it off the helper builds the same entry
point behind `CorpusReplayMain.cpp`, a `QTest` that replays every seed, so the target compiles and
the corpus runs under `ctest` on toolchains that have no libFuzzer. With it on (Clang only, and
composable with `DEBUG_SANITIZER`) the helper builds a real libFuzzer binary, and `ctest` replays
the corpus through it with `-runs=0`.

```bash
# corpus tier, any toolchain
ctest --test-dir build/unit-ci -R '^fuzz_' --output-on-failure

# real fuzzing
cmake -B build/fuzz -G Ninja -DSS_BUILD_TESTS=ON -DENABLE_FUZZERS=ON -DDEBUG_SANITIZER=ON \
  -DCMAKE_C_COMPILER=clang -DCMAKE_CXX_COMPILER=clang++ -DCMAKE_BUILD_TYPE=Debug
cmake --build build/fuzz --target ss_unit_tests
./build/fuzz/app/tests/fuzz_<subject> app/tests/fuzz/corpus/fuzz_<subject>
```

## The parser targets

Four targets cover what a device or a project file reaches first (spec 0131):

| Target | Parses | Checks beyond a crash |
|--------|--------|-----------------------|
| `fuzz_frame_reader` | A byte stream, under a frame configuration taken from the input | The same stream fed whole and in small chunks yields the same frames; under No Delimiters, a CAN-framed reader returns every byte and cuts only whole bus frames |
| `fuzz_native_parser` | One frame, through the Built-In template the first two bytes select | The allocation-free path stays inside the scratch it was given |
| `fuzz_line_format` | One Quick Plot line | Fields stay inside the line; a detected format tokenizes to the same count |
| `fuzz_frame_json` | A project file | A project that reads also reloads, and from the first save on, saving and loading changes nothing |

A `fuzz_native_parser` seed starts with the 16-bit FNV-1a fold of the template id, low byte
first, so a seed keeps its template when the registry changes.

## The weekly run and the container

`.github/workflows/supply-chain.yml` fuzzes every target for five minutes each Monday, under ASan
and UBSan, and opens or comments on one issue titled "Weekly fuzz run failed" when a target finds
something. The run uses the container below, which builds only the fuzz targets
(`-DSS_PARSER_ONLY=ON`: no application, no QML, no Qt account, no license key):

```bash
docker build -f scripts/fuzz/Dockerfile -t serial-studio-fuzz .
docker run --rm -v "$PWD/fuzz-out:/out" serial-studio-fuzz
```

`fuzz-out/` receives one log per target and every input that crashed one; in CI it is the
`fuzz-out` artifact of the run. `-e FUZZ_SECONDS=60` changes the time per target.

## When a target finds something

1. Copy the crashing input into `corpus/<target>/` under a name that says what it is.
2. Run `ctest -R '^<target>$'`: it fails on any toolchain until the defect is fixed.
3. Fix the defect in its own change and keep the seed.
