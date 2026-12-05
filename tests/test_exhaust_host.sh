#!/bin/bash
# Host regression for the Exhaust Flap worker: compile hsfz_core.c + exhaust_flap.c + the driver, run the
# mock DME gateway, assert the exact OEM IOControl bytes per mode + ack/NRC/gateway-down. No car.
A="$(cd "$(dirname "$0")/.." && pwd)"
OUT="$A/tests/out"; mkdir -p "$OUT"
LOG="$A/tests/out/_exhaust_host.txt"
{
  echo "=== compile host test (gcc) ==="
  gcc -O2 -std=gnu11 -Wall -I "$A/src" \
    "$A/src/hsfz_core.c" "$A/src/exhaust_flap.c" "$A/src/exhaust_test_main.c" \
    -o "$OUT/exhaust-test"
  echo "gcc rc=$?"
  if [ -x "$OUT/exhaust-test" ]; then
    echo "=== run mock gateway + worker ==="
    python3 "$A/tests/mock/test_exhaust_gateway.py" "$OUT/exhaust-test"
    echo "test rc=$?"
  fi
} > "$LOG" 2>&1
echo WROTE "$LOG"
