#!/bin/bash
# Host tests of the self-pause (package 34, no car): the real owl_pause.h, every "start of iDrive" is its own process with
# twenty plugins. Record, counting rule, RESUME, damaged / missing / read-only files, power cuts, number of writes, and the rule
# beside BMW's own crash counter. Log copy: work/_owl_pause_host.txt
A="$(cd "$(dirname "$0")/.." && pwd)"; S="$A/src"; W=/tmp/owlpause; LOG="$A/tests/out/_owl_pause_host.txt"; rm -rf "$W"; mkdir -p "$W/d"
set -o pipefail
{
  gcc -O1 -g -std=gnu99 -Wall -Wextra -Werror -Wno-misleading-indentation -Wno-format-truncation -fsanitize=address,undefined -pthread -I"$S" "$A/src/owl_pause_test_main.c" -o "$W/t" && "$W/t" "$W/d"
  rc=$?; echo "test rc=$rc"; exit $rc
} 2>&1 | tee "$LOG"
exit $?
