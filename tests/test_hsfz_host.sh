#!/bin/bash
# Host regression: compile the folded-in HSFZ unit as a PC binary and run the mock-FLM2 test.
A="$(cd "$(dirname "$0")/.." && pwd)"
OUT="$A/tests/out"; mkdir -p "$OUT"
LOG="$A/tests/out/_hsfz_host.txt"
{
  echo "=== compile host test binary (gcc) ==="
  gcc -O2 -std=gnu11 -Wall -I "$A/src" \
    "$A/src/hsfz_core.c" "$A/src/headlight_hsfz.c" "$A/src/headlight_hsfz_main.c" \
    -o "$OUT/headlight-hsfz-host"
  echo "gcc rc=$?"
  if [ -x "$OUT/headlight-hsfz-host" ]; then
    echo "=== run mock-FLM2 HSFZ test ==="
    python3 "$A/tests/mock/test_flm2_gateway.py" "$OUT/headlight-hsfz-host"
    echo "test rc=$?"
  fi
} > "$LOG" 2>&1
echo WROTE
