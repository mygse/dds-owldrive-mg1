#!/bin/bash
# No byte above 127 in a printf format of the head-unit programs (test_format_ascii.py says what it follows and what it cannot see).
# Log copy: work/_format_ascii_host.txt
A="$(cd "$(dirname "$0")/.." && pwd)"
cd "$A" || exit 1
python3 tests/test_format_ascii.py --self-test $(ls src/*.c src/*.h src/*.cpp src/most/*.c src/most/*.h src/fullscreen/*.c src/fullscreen/*.h | grep -vE 'test_main|headunit_printf|fs_font_data|fs_img_') 2>&1 | tee "$A/tests/out/_format_ascii_host.txt"
exit "${PIPESTATUS[0]}"
