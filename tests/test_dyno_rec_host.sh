#!/bin/bash
# Host test of the Dyno Owl pull recorder (build/src/dyno_rec.c, 2026-12-21): feeds synthetic pulls and checks every
# start / end / trim rule, the bins and peaks against hand-computed numbers and an independent reference, and the file
# round trip (save, load, list, keep, prune incl. the all-kept case, corrupt / cut files). Host gcc, no car.
# Prints PASS / FAIL per check; exits non-zero on any failure. Log copy: work/_dyno_rec_host.txt
A="$(cd "$(dirname "$0")/.." && pwd)"
OUT="$A/tests/out"; mkdir -p "$OUT"
LOG="$A/tests/out/_dyno_rec_host.txt"
SCR=$(mktemp -d)
rm -f "$OUT/dyno-rec-test"
set -o pipefail
{
  echo "=== compile (gcc, warnings as errors) ==="
  gcc -O2 -std=gnu99 -Wall -Wextra -Werror -Wno-unused-parameter -I "$A/src" \
    "$A/src/dyno_rec.c" "$A/src/dyno_rec_test_main.c" -o "$OUT/dyno-rec-test"
  rc=$?; echo "gcc rc=$rc"; [ $rc -eq 0 ] || { echo "test rc=1"; exit 1; }
  echo "=== run ==="
  "$OUT/dyno-rec-test" "$SCR/runs"; rc=$?
  echo "test rc=$rc"
  exit $rc
} 2>&1 | tee "$LOG"
rc=$?
rm -rf "$SCR"
exit $rc
