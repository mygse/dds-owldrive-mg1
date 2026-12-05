#!/bin/bash
# Host regression for the xDrive live telemetry poller: compile xdrive_live.c + the test driver, run the
# mock DSC/DME gateway, assert the decoded frame (mode/front_nm/rpm/speed/gear). No car.
A="$(cd "$(dirname "$0")/.." && pwd)"
OUT="$A/tests/out"; mkdir -p "$OUT"
LOG="$A/tests/out/_xdrive_live_host.txt"
{
  echo "=== compile host test (gcc + pthread) ==="
  gcc -O2 -std=gnu11 -Wall -pthread -I "$A/src" \
    "$A/src/hsfz_core.c" "$A/src/xdrive_live.c" "$A/src/xdrive_live_test_main.c" \
    -o "$OUT/xdrive-live-test"
  echo "gcc rc=$?"
  if [ -x "$OUT/xdrive-live-test" ]; then
    echo "=== run mock gateway + live poller (~3 s) ==="
    python3 "$A/tests/mock/test_xdrive_live_gateway.py" "$OUT/xdrive-live-test"
    echo "test rc=$?"
  fi
} > "$LOG" 2>&1
echo WROTE
