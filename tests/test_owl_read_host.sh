#!/bin/bash
# Host regression for the shared reader owl_read (package 29): compile hsfz_core.c + owl_values.c + owl_read.c +
# the driver with host gcc, run the python mock gateway (tools/test_owl_read_gateway.py) which logs every request
# and asserts decodes, fallbacks, wanted-only requests, min/max, freshness, extras and read-only. No car.
# Prints PASS / FAIL per check; exits non-zero on any failure. Log copy: work/_owl_read_host.txt
A="$(cd "$(dirname "$0")/.." && pwd)"
OUT="$A/tests/out"; mkdir -p "$OUT"
LOG="$A/tests/out/_owl_read_host.txt"
set -o pipefail
{
  echo "=== compile host test (gcc + pthread) ==="
  gcc -O2 -std=gnu11 -Wall -Wextra -Wno-unused-parameter -pthread -I "$A/src" \
    "$A/src/hsfz_core.c" "$A/src/owl_values.c" "$A/src/owl_read.c" "$A/src/owl_read_test_main.c" \
    -o "$OUT/owl-read-test"
  rc=$?; echo "gcc rc=$rc"
  [ $rc -eq 0 ] || exit 1
  echo "=== run mock gateway + reader ==="
  python3 "$A/tests/mock/test_owl_read_gateway.py" "$OUT/owl-read-test"
  rc=$?; echo "test rc=$rc"
  exit $rc
} 2>&1 | tee "$LOG"
exit $?
