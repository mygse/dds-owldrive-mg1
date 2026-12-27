#!/bin/bash
# Host tests of package 34 for Health Owl and the link program (no car):
#   1 clear core        : allow list, standstill check, every answer, busy / moving / lost / old link program, 1 / 10 / 25 units (simulated clock)
#   2 pages and touch   : every key and touch area of every page, double taps, menu-page texts
#   3 end to end        : real data layer <-> real link program (host build) <-> simulated car (tools/test_health_clear_gateway.py, ~6 minutes)
# Usage: test_health_clear_host.sh [fast]      Log copy: work/_health_clear_host.txt
A="$(cd "$(dirname "$0")/.." && pwd)"; S="$A/src"; W=/tmp/healthclear; LOG="$A/tests/out/_health_clear_host.txt"; mkdir -p "$W"
F="-O1 -g -std=gnu99 -Wall -Wextra -Werror -Wno-misleading-indentation -Wno-format-truncation -fsanitize=address,undefined -I$S -I$A/src/fullscreen"
B="-O2 -std=gnu11 -Wall -Wextra -pthread -DMOST_HOST"
bridge() { gcc $B -I"$1" -I"$1/most" -I"$1/most/fake" "$1/diagbridge.c" "$1/most/most_link.c" "$1/most/dsi_client.c" "$1/most/most_proto.c" "$1/most/dsi_bind.c" \
             "$1/most/fake/fake_dsi.c" "$1/most/fake/fake_dme.c" "$1/most/fake/fake_bridge_env.c" -o "$2"; }
set -o pipefail
{
  rc=0
  gcc $F "$S/health_clear.c" "$A/src/health_clear_test_main.c" -o "$W/core" && "$W/core" || rc=1
  gcc $F "$S/health_app.c" "$S/health_clear.c" "$A/src/health_app_test_main.c" -o "$W/app" && "$W/app" || rc=1
  if [ "$1" != fast ] && [ -d "$S/most/fake" ]; then
    OLDSRC="$A/tests/out/bak_pkg34/src"; OLD="-"      # the link program of the package before, when its sources are here
    [ -d "$OLDSRC" ] && OLD="$W/diagbridge-old" && bridge "$OLDSRC" "$OLD"
    gcc -O1 -g -std=gnu99 -Wall -Wextra -Wno-format-truncation -fsanitize=address,undefined -pthread -I"$S" -I"$A/src/fullscreen" "$S/health_e2e_main.c" "$S/health_data.c" "$S/health_clear.c" "$S/health_app.c" "$S/hsfz_core.c" -o "$W/health-e2e" \
      && bridge "$S" "$W/diagbridge-host" \
      && python3 -u "$A/tests/mock/test_health_clear_gateway.py" "$W/health-e2e" "$W/diagbridge-host" "$OLD" || rc=1
  fi
  echo "test rc=$rc"; exit $rc
} 2>&1 | tee "$LOG"
exit $?
