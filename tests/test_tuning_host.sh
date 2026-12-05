#!/bin/bash
# Host regression for the TuningOwl data layer: compile hsfz_core.c + tuning_data.c + the driver,
# run the mock gateway, assert the MG1 target/actual decode + min/max + reset. No car.
A="$(cd "$(dirname "$0")/.." && pwd)"
OUT="$A/tests/out"; mkdir -p "$OUT"
LOG="$A/tests/out/_tuning_host.txt"
{
  echo "=== compile host test (gcc + pthread) ==="
  gcc -O2 -std=gnu11 -Wall -pthread -I "$A/src" \
    "$A/src/hsfz_core.c" "$A/src/tuning_data.c" "$A/src/tuning_test_main.c" \
    -o "$OUT/tuning-test"
  echo "gcc rc=$?"
  if [ -x "$OUT/tuning-test" ]; then
    echo "=== run mock gateway + poller ==="
    python3 "$A/tests/mock/test_tuningdeck_gateway.py" "$OUT/tuning-test"
    echo "test rc=$?"
  fi
} > "$LOG" 2>&1
echo WROTE
