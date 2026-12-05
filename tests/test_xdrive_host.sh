#!/bin/bash
# Host regression for the FINAL XDriveOwl worker: compile hsfz_core.c + xdrive_g30.c + the driver,
# run the mock DSC/DME/EGS gateway, assert capability/control/readback/gating/confirmation. No car.
A="$(cd "$(dirname "$0")/.." && pwd)"
OUT="$A/tests/out"; mkdir -p "$OUT"
LOG="$A/tests/out/_xdrive_host.txt"
{
  echo "=== compile host test (gcc) ==="
  gcc -O2 -std=gnu11 -Wall -I "$A/src" \
    "$A/src/hsfz_core.c" "$A/src/xdrive_g30.c" "$A/src/xdrive_test_main.c" \
    -o "$OUT/xdrive-test"
  echo "gcc rc=$?"
  if [ -x "$OUT/xdrive-test" ]; then
    echo "=== run mock gateway + worker (12 scenarios) ==="
    python3 "$A/tests/mock/test_xdrivecontrol_gateway.py" "$OUT/xdrive-test"
    echo "test rc=$?"
  fi
} > "$LOG" 2>&1
echo WROTE "$LOG"
