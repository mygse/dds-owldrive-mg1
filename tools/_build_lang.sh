#!/bin/bash
# Builds every program in one language (en | tr | ru) and audits the result: sizes, __aeabi calls, every import resolved on the head unit.
# Usage: bash build/_build_lang.sh en|tr|ru
mount -t drvfs C: /mnt/c 2>/dev/null; cd /path/to/the/project/build || exit 1
L=${1:?en, tr or ru}; D=""; [ "$L" = en ] || D=/$L
APPS="HealthOwl TuningOwl XDriveOwl ExhaustOwl LaunchOwl TrackOwl SportOwl TuningOwlFS HealthOwlFS XDriveOwlFS SportOwlFS TrackOwlFS DynoOwlFS"
OWL_LANG=$L bash build.sh $APPS diagbridge fsrender || exit 1
B=""; for a in $APPS; do B="$B $a/out$D/lib$a.so"; done
bash audit_imports.sh $B | awk '{print $1,$2,$3,$4,$5}'; rc=${PIPESTATUS[0]}
# the drawing program also needs libscreen.so.1, which the audit does not know: nothing beyond the English program's imports is allowed
und() { llvm-readelf-18 --dyn-syms -W "$1" | awk '$7=="UND"{sub(/@.*/,"",$8); print $8}' | sort -u; }
N=$(comm -13 <(und fs/out/fsrender) <(und fs/out$D/fsrender) | tr '\n' ' '); echo "fsrender: imports not in the English program: ${N:-none}"; [ -z "$N" ] || rc=1
echo "audit $L rc=$rc"; exit $rc
