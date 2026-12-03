#!/usr/bin/env bash
#
# Serial Studio
# https://serial-studio.com/
#
# Copyright (C) 2020-2026 Alex Spataru
#
# SPDX-License-Identifier: GPL-3.0-or-later OR LicenseRef-SerialStudio-Commercial
#
# Starts and stops one Serial Studio instance for a test leg that needs a launch the main
# suite's instance cannot give it (no consent, a deployment package, a window).
#
#   ci_instance.sh start <label> [app arguments...]
#   ci_instance.sh stop
#
# Reads SS_RUN (the executable). SS_WINDOWED=1 runs the app on a private Xvfb display instead
# of the offscreen platform, for the tests that need a dashboard session; Linux only. Every
# other variable (SERIAL_STUDIO_API_AUTO_CONSENT and the like) reaches the app as the caller
# exported it. The log goes to ss_output_<label>.log and the process id to ss_pid.txt, the
# file the workflow's own stop and hang-capture steps read.
#

set -u

PORT=7777
PID_FILE=ss_pid.txt
XVFB_PID_FILE=ss_xvfb_pid.txt
DISPLAY_ID=":99"

port_open() {
  (echo > "/dev/tcp/127.0.0.1/$PORT") >/dev/null 2>&1
}

wait_port_closed() {
  for _ in $(seq 1 30); do
    port_open || return 0
    sleep 1
  done

  return 1
}

stop_instance() {
  if [ -f "$PID_FILE" ]; then
    PID="$(cat "$PID_FILE")"
    kill "$PID" 2>/dev/null || true
    if ! wait_port_closed; then
      echo "instance $PID kept port $PORT after 30 s; killing it"
      kill -9 "$PID" 2>/dev/null || true
      wait_port_closed || true
    fi
    rm -f "$PID_FILE"
  fi

  if [ -f "$XVFB_PID_FILE" ]; then
    kill "$(cat "$XVFB_PID_FILE")" 2>/dev/null || true
    rm -f "$XVFB_PID_FILE"
  fi
}

start_display() {
  Xvfb "$DISPLAY_ID" -screen 0 1920x1080x24 -nolisten tcp >/dev/null 2>&1 &
  echo $! > "$XVFB_PID_FILE"
  sleep 2
  export DISPLAY="$DISPLAY_ID"
  export QT_QPA_PLATFORM=xcb
  export LIBGL_ALWAYS_SOFTWARE=1
}

start_instance() {
  LABEL="$1"
  shift
  LOG="ss_output_${LABEL}.log"

  if port_open; then
    echo "port $PORT is still held by an earlier instance; stopping it first"
    stop_instance
  fi

  if port_open; then
    echo "::error title=instance ($LABEL)::port $PORT is held by a process this script did not start"
    exit 1
  fi

  # The launch tests choose the test interpreter as the program, and the toolcache it lives in
  # is outside every other root. Resolved, because the app resolves links before it compares
  PYTHON_DIR="$(python -c 'import os, sys; print(os.path.dirname(os.path.realpath(sys.executable)))')"
  case "${OSTYPE:-}" in
    msys*|cygwin*)
      export SERIAL_STUDIO_API_ALLOWED_PATHS="$(cygpath -w "$GITHUB_WORKSPACE");$USERPROFILE;$(cygpath -w "$RUNNER_TEMP");$PYTHON_DIR"
      ;;
    *)
      ulimit -c unlimited || true
      export SERIAL_STUDIO_API_ALLOWED_PATHS="$GITHUB_WORKSPACE:$HOME:/tmp:$RUNNER_TEMP:${TMPDIR:-/tmp}:$PYTHON_DIR"
      ;;
  esac

  export SS_ASSERT_NONFATAL=1
  if [ "${SS_WINDOWED:-}" = "1" ]; then
    # Every earlier instance was ended with kill, which the app counts as a crash; at three it
    # opens the recovery dialog in place of the main window. --reset clears that count and
    # keeps the license
    QT_QPA_PLATFORM=offscreen "$SS_RUN" --reset >/dev/null 2>&1 || true
    start_display
  else
    export QT_QPA_PLATFORM=offscreen
  fi

  "$SS_RUN" "$@" > "$LOG" 2>&1 &
  echo $! > "$PID_FILE"

  for i in $(seq 1 45); do
    if port_open; then
      echo "API server ready ($LABEL, ${i}s)"
      return 0
    fi

    if ! kill -0 "$(cat "$PID_FILE")" 2>/dev/null; then
      break
    fi

    sleep 1
  done

  echo "::error title=instance ($LABEL)::the app never opened port $PORT"
  echo "--- tail of $LOG ---"
  tail -n 60 "$LOG" 2>/dev/null || echo "(no $LOG)"
  stop_instance
  exit 1
}

case "${1:-}" in
  start)
    shift
    [ $# -ge 1 ] || { echo "usage: $0 start <label> [app arguments...]"; exit 2; }
    start_instance "$@"
    ;;
  stop)
    stop_instance
    ;;
  *)
    echo "usage: $0 start <label> [app arguments...] | stop"
    exit 2
    ;;
esac
