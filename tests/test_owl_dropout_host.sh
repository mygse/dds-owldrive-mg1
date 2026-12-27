#!/bin/bash
# Dropout test of the live readers (package 33, no car): owl_read.c (Tuning Owl, Track Owl menu page, Dyno Owl) and
# trackdeck_data.c (Track Owl full screen) against a mock of the link program that goes silent, answers 'busy', refuses
# identifiers or is slow (tools/test_owl_dropout_gateway.py, about 9 minutes). Log copy: work/_owl_dropout_host.txt
A="$(cd "$(dirname "$0")/.." && pwd)"; S="$A/src"; W=/tmp/owldropout; LOG="$A/tests/out/_owl_dropout_host.txt"; mkdir -p "$W"
F="-O1 -g -std=gnu11 -Wall -Wextra -Wno-unused-parameter -Wno-format-truncation -fsanitize=address,undefined -pthread -I$S"
set -o pipefail
{
  gcc $F "$S/hsfz_core.c" "$S/owl_values.c" "$S/owl_read.c" "$S/owl_read_test_main.c" -o "$W/owl" &&
  gcc $F "$S/hsfz_core.c" "$S/trackdeck_data.c" "$S/trackdeck_test_main.c" -o "$W/td" &&
  python3 -u "$A/tests/mock/test_owl_dropout_gateway.py" "$W/owl" "$W/td"
  rc=$?; echo "test rc=$rc"; exit $rc
} 2>&1 | tee "$LOG"
exit $?
