#!/bin/sh
# The numbers for docs/measurements.md. After the size, a build for X only, with the same options as
# in each milestone: with TrueType, which the library only loads when a program asks for a font.
# Usage: tools/measure.sh [SECONDS_IDLE]
set -eu

root=$(cd "$(dirname "$0")/.." && pwd)
work=$root/build-measure
mkdir -p "$work" "$work-small"

# The goal for the size: everything is in it, built to be small, the whole file.
cmake -S "$root" -B "$work-small" -DCMAKE_BUILD_TYPE=MinSizeRel -DCMAKE_C_FLAGS= \
    > "$work-small/log.txt"
cmake --build "$work-small" -j 4 --target twotone >> "$work-small/log.txt"
strip -o "$work-small/stripped.so" "$work-small/libtwotone.so"
echo "libtwotone.so, X and Wayland, MinSizeRel, stripped:" \
    "$(stat -c %s "$work-small/stripped.so") bytes, the goal is under $((600 * 1024))"

cmake -S "$root" -B "$work" -DCMAKE_BUILD_TYPE=Release -DCMAKE_C_FLAGS= \
    -DTWOTONE_WAYLAND=OFF > "$work/log.txt"
cmake --build "$work" -j 4 >> "$work/log.txt"

strip -o "$work/stripped.so" "$work/libtwotone.so"
whole=$(stat -c %s "$work/stripped.so")
font=$(nm -S --defined-only "$work/libtwotone.so" | awk '{print $2, $4}' |
    while read -r size name; do
        case $name in tti_font_* | *_table | *_glyphs | *_bits | *_codes) echo $((0x$size)) ;; esac
    done | awk '{sum += $1} END {print sum + 0}')
echo "libtwotone.so, X only, Release, stripped: $whole bytes, of which font data $font"
echo "without font data: $((whole - font)) bytes"
echo "lines without font data and tests:"
(cd "$root" && cat $(ls src/*.[ch] include/*.h | grep -v font_table) | wc -l)
echo "the Calculator in C: $(cat "$root"/demo/calculator.c "$root"/demo/engine.[ch] | wc -l) lines," \
    "$(strip -o "$work/calculator" "$work/demo/twotone-calculator-sampler" && stat -c %s "$work/calculator") bytes"
for program in twotone-calculator-sampler twotone-parts-sampler; do
    echo "$program:"
    sh "$root/tests/with-server.sh" x "$work/tests/measure" "${1:-60}" "$work/demo/$program"
done
