#!/bin/bash
# Host regression for HealthOwl data layer: compile + run the mock fault-scan test. No car.
A="$(cd "$(dirname "$0")/.." && pwd)"
OUT="$A/tests/out"; mkdir -p "$OUT"
LOG="$A/tests/out/_health_host.txt"
{
  echo "=== compile host test (gcc) ==="
  gcc -O2 -std=gnu11 -Wall -I "$A/src" \
    "$A/src/hsfz_core.c" "$A/src/health_data.c" "$A/src/health_clear.c" "$A/src/health_test_main.c" -o "$OUT/health-test"
  echo "gcc rc=$?"
  if [ -x "$OUT/health-test" ]; then
    echo "=== run mock fault-scan test ==="
    python3 "$A/tests/mock/test_healthdeck_gateway.py" "$OUT/health-test"
    echo "test rc=$?"
  fi
} > "$LOG" 2>&1
echo WROTE
