#!/bin/bash
# Host regression for Tuning Owl (both versions) on the shared reader (package 29, 2026-12-20). No car.
#  1. tuning_rows_test_main.c: row catalogue (31 entries, 30 = Pedal %), scaling of 0..15 vs the old poller's formulas, saved choices,
#     Change over the longer list, old rows.prefs, full-screen prefs fallback, tr_want masks, knock cells, Knock max.
#  2. tuning_test_main.c + tools/test_tuning_owl_gateway.py: owl_read with the plugins' masks against the mock gateway
#     of tools/test_owl_read_gateway.py -> every row's number / target / min-max / validity, request log, knock page,
#     reset, fallbacks, and the one-shot DID probe (tuning_debug_report, still from tuning_data.c).
# The old poller test (tuning_poll_run, no longer used by the apps) = test_tuning_host.sh.pre_owl.
A="$(cd "$(dirname "$0")/.." && pwd)"
OUT="$A/tests/out"; mkdir -p "$OUT"
LOG="$A/tests/out/_tuning_host.txt"
SCR=/tmp/tuning_rows_test; mkdir -p "$SCR"
rm -f "$OUT/tuning-rows-test" "$OUT/tuning-test"     # never run a stale binary
{
  echo "=== 1. row catalogue unit test (gcc) ==="
  gcc -O2 -std=gnu11 -Wall -Wno-unused-function -I "$A/src" \
    "$A/src/gauge_prefs.c" "$A/src/owl_values.c" "$A/src/tuning_rows_test_main.c" -o "$OUT/tuning-rows-test"
  echo "gcc rc=$?"
  "$OUT/tuning-rows-test" "$SCR"
  echo "rows test rc=$?"
  echo "=== 2. compile reader driver (gcc + pthread) ==="
  gcc -O2 -std=gnu11 -Wall -Wno-unused-function -pthread -I "$A/src" \
    "$A/src/hsfz_core.c" "$A/src/owl_values.c" "$A/src/owl_read.c" "$A/src/tuning_data.c" \
    "$A/src/gauge_prefs.c" "$A/src/tuning_test_main.c" -o "$OUT/tuning-test"
  echo "gcc rc=$?"
  if [ -x "$OUT/tuning-test" ]; then
    echo "=== run mock gateway + shared reader + rows ==="
    python3 "$A/tests/mock/test_tuning_owl_gateway.py" "$OUT/tuning-test"
    echo "test rc=$?"
  fi
} > "$LOG" 2>&1
echo WROTE
