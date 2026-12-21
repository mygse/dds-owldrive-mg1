#!/bin/bash
# Host test of Dyno Owl FS page / key / recording logic (build/src/dyno_app.c, 2026-12-21) with the real recorder
# (dyno_rec.c) and real files in a scratch directory: key handling per page, manual-mode switch, save on end, too
# short, gear change, link lost, list cursor, KEEP, OTHER RUN wrap, pruning, empty list, save failure. Host gcc, no car.
# Prints PASS / FAIL per check; exits non-zero on any failure. Log copy: work/_dynoowl_host.txt
A="$(cd "$(dirname "$0")/.." && pwd)"
OUT="$A/tests/out"; mkdir -p "$OUT"
LOG="$A/tests/out/_dynoowl_host.txt"
SCR=$(mktemp -d)
rm -f "$OUT/dynoowl-app-test"
set -o pipefail
{
  echo "=== compile (gcc, warnings as errors) ==="
  gcc -O2 -std=gnu99 -Wall -Wextra -Werror -Wno-unused-parameter -I "$A/src" -I "$A/src/fullscreen" \
    "$A/src/dyno_app.c" "$A/src/dyno_rec.c" "$A/src/dyno_app_test_main.c" -o "$OUT/dynoowl-app-test"
  rc=$?; echo "gcc rc=$rc"; [ $rc -eq 0 ] || { echo "test rc=1"; exit 1; }
  echo "=== run ==="
  "$OUT/dynoowl-app-test" "$SCR"; rc=$?
  echo "test rc=$rc"
  exit $rc
} 2>&1 | tee "$LOG"
rc=$?
rm -rf "$SCR"
exit $rc
