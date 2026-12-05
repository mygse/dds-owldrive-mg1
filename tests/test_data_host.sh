#!/bin/bash
# Host regression for the TrackDeck data layer: compile trackdeck_data.c + the test driver, run the
# ramping mock gateway, assert decode + drag-timer results. No car.
A="$(cd "$(dirname "$0")/.." && pwd)"
OUT="$A/tests/out"; mkdir -p "$OUT"
LOG="$A/tests/out/_trackdeck_host.txt"
{
  echo "=== compile host test (gcc + pthread) ==="
  gcc -O2 -std=gnu11 -Wall -pthread -I "$A/src" \
    "$A/src/hsfz_core.c" "$A/src/trackdeck_data.c" "$A/src/trackdeck_test_main.c" \
    -o "$OUT/trackdeck-test"
  echo "gcc rc=$?"
  if [ -x "$OUT/trackdeck-test" ]; then
    echo "=== run mock gateway + poller (~12 s) ==="
    python3 "$A/tests/mock/test_trackdeck_gateway.py" "$OUT/trackdeck-test"
    echo "test rc=$?"
  fi
} > "$LOG" 2>&1
echo WROTE
