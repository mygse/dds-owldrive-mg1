#!/bin/bash
# Host regression for the hsfz_core connect path (slow-gateway fix). No car.
A="$(cd "$(dirname "$0")/.." && pwd)"
OUT="$A/tests/out"; mkdir -p "$OUT"
BIN="$OUT/hsfz-connect-test"
echo "=== compile (gcc) ==="
gcc -O2 -std=gnu11 -Wall -I "$A/src" \
  "$A/src/hsfz_core.c" "$A/src/hsfz_connect_test_main.c" \
  -o "$BIN"
echo "gcc rc=$?"
if [ -x "$BIN" ]; then
  echo "=== run ==="
  "$BIN"
  echo "test rc=$?"
fi
