#!/bin/bash
# Run every host test (Linux or WSL: gcc + python3). No car needed: simulated control units answer the requests.
cd "$(dirname "$0")" || exit 1
mkdir -p out; bad=0
for t in test_health_host.sh test_tuning_host.sh test_xdrive_host.sh test_xdrive_live_host.sh test_exhaust_host.sh test_launch_host.sh test_data_host.sh test_trackdial_host.sh test_hsfz_host.sh test_connect_host.sh test_sport_host.sh test_compat_host.sh test_owl_read_host.sh test_owl_dropout_host.sh test_dyno_rec_host.sh test_dynoowl_host.sh test_health_clear_host.sh test_owl_pause_host.sh test_format_ascii_host.sh test_fs_font_host.sh; do
  rm -f out/_*.txt
  bash "$t" > "out/$t.console" 2>&1
  cat out/_*.txt >> "out/$t.console" 2>/dev/null
  if grep -qs '^ *FAIL \|CHECK(S) FAILED\|[1-9][0-9]* FAILED\|^FAILED\|\(gcc\|test\) rc=[1-9]' "out/$t.console"; then r=FAIL; bad=1; else r=pass; fi
  printf "%-30s %s\n" "$t" "$r"
done
echo "Details: tests/out/"
exit $bad
