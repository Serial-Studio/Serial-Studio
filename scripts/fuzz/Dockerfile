# syntax=docker/dockerfile:1
#
# SPDX-FileCopyrightText: 2020-2026 Alex Spataru
# SPDX-License-Identifier: GPL-3.0-or-later OR LicenseRef-SerialStudio-Commercial
#
# Builds every fuzz target from a plain clone and runs them (spec 0131). From the repository root:
#
#   docker build -f scripts/fuzz/Dockerfile -t serial-studio-fuzz .
#   docker run --rm -v "$PWD/fuzz-out:/out" serial-studio-fuzz
#
# The build is the parser-only configure: no application, no QML, three Qt packages, no account
# and no license key. /out receives one log per target and any input that crashed one.
# FUZZ_SECONDS (default 300) is the time each target gets.
#

FROM ubuntu:24.04

ARG QT_VERSION=6.11.2
ENV DEBIAN_FRONTEND=noninteractive

RUN apt-get update && apt-get install -y \
      clang lld cmake ninja-build python3-pip ca-certificates \
      zlib1g-dev libexpat1-dev libgl1-mesa-dev libegl1-mesa-dev libxkbcommon-dev \
      libfontconfig1-dev libfreetype-dev libglib2.0-dev libdbus-1-dev libx11-dev \
    && rm -rf /var/lib/apt/lists/*

#
# qtbase and qtdeclarative come with the base install; qt5compat is the one add-on a target links
#
RUN pip install --break-system-packages aqtinstall \
    && aqt install-qt linux desktop ${QT_VERSION} linux_gcc_64 -m qt5compat -O /opt/qt

COPY . /src

#
# ASan and UBSan with libFuzzer, as the sanitizer leg of ci.yml configures them. mimalloc is off
# because it and ASan cannot both own malloc; OPC UA is off because no target links its stack.
#
RUN cmake -G Ninja -S /src -B /build \
      -DCMAKE_PREFIX_PATH=/opt/qt/${QT_VERSION}/gcc_64 \
      -DCMAKE_C_COMPILER=clang \
      -DCMAKE_CXX_COMPILER=clang++ \
      -DCMAKE_BUILD_TYPE=Debug \
      -DSS_PARSER_ONLY=ON \
      -DENABLE_FUZZERS=ON \
      -DDEBUG_SANITIZER=ON \
      -DSS_USE_MIMALLOC=OFF \
      -DSS_ENABLE_OPCUA=OFF \
      -DWITH_WEBENGINE=OFF \
      -DUSE_SYSTEM_ZLIB=ON \
      -DUSE_SYSTEM_EXPAT=ON \
      -DCMAKE_EXE_LINKER_FLAGS=-fuse-ld=lld \
      -DSS_SANITIZER_DEBUG_LEVEL=-gline-tables-only \
    && cmake --build /build --target ss_unit_tests

#
# One target per core. A target that finds something exits non-zero, which xargs turns into a
# failing run; the others still get their full time.
#
COPY --chmod=755 <<'EOF' /usr/local/bin/run-fuzz
#!/bin/bash
set -u
mkdir -p /out
find /build/app/tests -maxdepth 1 -type f -name 'fuzz_*' | sort \
  | xargs -P "$(nproc)" -I{} bash -c '
      name=$(basename {})
      mkdir -p "/tmp/corpus/$name"
      {} -max_total_time="$FUZZ_SECONDS" -artifact_prefix="/out/$name-" \
        "/tmp/corpus/$name" "/src/app/tests/fuzz/corpus/$name" > "/out/$name.log" 2>&1 \
        || { echo "FAILED: $name (see /out/$name.log)"; exit 1; }
      echo "ok: $name"'
EOF

ENV FUZZ_SECONDS=300
ENV LD_LIBRARY_PATH=/opt/qt/${QT_VERSION}/gcc_64/lib
ENV ASAN_OPTIONS=detect_leaks=0:abort_on_error=1
ENV UBSAN_OPTIONS=print_stacktrace=1:halt_on_error=1

CMD ["run-fuzz"]
