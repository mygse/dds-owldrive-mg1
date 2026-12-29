#!/bin/bash
# Fonts of the full-screen drawing program per language (English, Turkish, Russian): glyphs, code pages, upper(), text widths.
# Host gcc + Python (Pillow), no car. Reads work/app_i18n/texts.json for the width check.
A="$(cd "$(dirname "$0")/.." && pwd)"; F=$A/src/fullscreen; T=/tmp/fsfonttest; rm -rf "$T"; mkdir -p "$T"; rc=0
FLAGS="-O1 -g -std=gnu99 -Wall -Wextra -Wno-unused-parameter -Wno-sign-compare -fsanitize=address,undefined -I$F"
REST="$F/fs_light.c $F/fs_health.c $F/fs_draw.c $F/fs_img_xdrive.c $F/fs_img_logo.c"
for OWL_LANG in en tr ru; do
  . "$F/fs_lang.sh"
  gcc $FS_DEF $FLAGS "$F/fs_font_main.c" $REST "$F/$FS_FONT" -o "$T/font$FS_SUF" || { echo "$FS_LANG compile FAILED"; rc=1; continue; }
  python3 "$F/fs_font_check.py" texts $FS_LANG "$T/$FS_LANG.txt" && "$T/font$FS_SUF" dump "$T/$FS_LANG.txt" > "$T/$FS_LANG.dump" \
    && python3 "$F/fs_font_check.py" check $FS_LANG "$T/$FS_LANG.dump" "$T/$FS_LANG.txt" || { echo "$FS_LANG FAILED"; rc=1; }
done
# a program of one language must not link with the data of another
if gcc -DOWL_LANG=1 -c -I"$F" "$F/fs_font_data_ru.c" -o "$T/x.o" 2>/dev/null || gcc -DOWL_LANG=1 $FLAGS "$F/fs_font_main.c" $REST "$F/fs_font_data.c" -o "$T/x" 2>/dev/null
then echo "wrong font data accepted: FAILED"; rc=1; else echo "wrong font data is refused"; fi
[ $rc -eq 0 ] && echo "ALL CHECKS PASSED"
echo "test rc=$rc"; exit $rc
