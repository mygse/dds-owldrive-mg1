#!/bin/bash
# Host regression for the Sport Owl data layer: compile hsfz_core.c + sport_data.c + the driver, run the mock
# gateway, assert the decode and the grouped-read behaviour (answered / refused / silent / partial). No car.
A="$(cd "$(dirname "$0")/.." && pwd)"
OUT="$A/tests/out"; mkdir -p "$OUT"
LOG="$A/tests/out/_sport_host.txt"
{
  echo "=== compile host test (gcc + pthread) ==="
  gcc -O2 -std=gnu11 -Wall -pthread -I "$A/src" \
    "$A/src/hsfz_core.c" "$A/src/sport_data.c" "$A/src/sport_test_main.c" \
    -o "$OUT/sport-test"
  echo "gcc rc=$?"
  if [ -x "$OUT/sport-test" ]; then
    echo "=== run mock gateway + poller ==="
    python3 "$A/tests/mock/test_sport_gateway.py" "$OUT/sport-test"
    echo "test rc=$?"
  fi
} > "$LOG" 2>&1
echo WROTE
