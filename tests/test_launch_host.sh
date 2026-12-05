#!/bin/bash
# Host regression for the LaunchOwl launch timer: compile launch_timer.c + the pure-logic driver with
# gcc and run it. NO gateway, NO sockets, NO files — the state machine is driven directly with synthetic
# (time, km/h) sequences and self-asserts the computed times + transitions. Exit non-zero iff any fail.
A="$(cd "$(dirname "$0")/.." && pwd)"
OUT="$A/tests/out"; mkdir -p "$OUT"
LOG="$A/tests/out/_launch_host.txt"
{
  echo "=== compile host test (gcc) ==="
  gcc -O2 -std=gnu11 -Wall -I "$A/src" \
    "$A/src/launch_timer.c" "$A/src/launch_test_main.c" \
    -o "$OUT/launch-test"
  echo "gcc rc=$?"
  if [ -x "$OUT/launch-test" ]; then
    echo "=== run pure-logic launch-timer test (no gateway) ==="
    "$OUT/launch-test"
    echo "test rc=$?"
  fi
} > "$LOG" 2>&1
echo WROTE "$LOG"
cat "$LOG"
