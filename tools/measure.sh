#!/bin/sh
# The numbers for docs/measurements.md, on a build for X only. The same options as in each
# milestone: with TrueType, which the library only loads when a program asks for a font.
# Usage: tools/measure.sh [SECONDS_IDLE]
set -eu

root=$(cd "$(dirname "$0")/.." && pwd)
work=$root/build-measure
mkdir -p "$work"
cmake -S "$root" -B "$work" -DCMAKE_BUILD_TYPE=Release -DCMAKE_C_FLAGS= \
    -DTWOTONE_WAYLAND=OFF > "$work/log.txt"
cmake --build "$work" -j 4 >> "$work/log.txt"

strip -o "$work/stripped.so" "$work/libtwotone.so"
whole=$(stat -c %s "$work/stripped.so")
font=$(nm -S --defined-only "$work/libtwotone.so" | awk '{print $2, $4}' |
    while read -r size name; do
        case $name in tti_font_* | *_table | *_glyphs | *_bits | *_codes) echo $((0x$size)) ;; esac
    done | awk '{sum += $1} END {print sum + 0}')
echo "libtwotone.so, stripped: $whole bytes, of which font data $font"
echo "without font data: $((whole - font)) bytes"
echo "lines without font data and tests:"
(cd "$root" && cat $(ls src/*.[ch] include/*.h | grep -v font_table) | wc -l)
echo "the Calculator in C: $(cat "$root"/demo/calculator.c "$root"/demo/engine.[ch] | wc -l) lines," \
    "$(strip -o "$work/calculator" "$work/demo/twotone-calculator-sampler" && stat -c %s "$work/calculator") bytes"
for program in twotone-calculator-sampler twotone-parts-sampler; do
    echo "$program:"
    sh "$root/tests/with-server.sh" x "$work/tests/measure" "${1:-60}" "$work/demo/$program"
done
