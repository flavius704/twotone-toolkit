#!/bin/sh
# Everything that has to pass before a merge. Stops at the first fault.
# Usage: tools/check-all.sh [directory for the builds]
set -eu

root=$(cd "$(dirname "$0")/.." && pwd)
work=${1:-$root/build-checks}
mkdir -p "$work"

# What fontconfig keeps is not our fault, see there.
LSAN_OPTIONS=suppressions=$root/tests/leaks.txt
export LSAN_OPTIONS

# Without them, that example is left out of its test, and only its log says so.
for compiler in c++ rustc; do
    command -v $compiler > /dev/null || { echo "$compiler is needed for the examples"; exit 1; }
done

say() { printf '\n== %s\n' "$*"; }

# The builds do not depend on each other, so they run side by side. Each one
# leaves a file "passed" behind; a build without it failed.
build_and_test() { # name, cmake options...
    name=$1
    shift
    rm -f "$work/$name.passed"
    cmake -S "$root" -B "$work/$name" -DTWOTONE_WERROR=ON \
        -DTWOTONE_TEST_MOUNTS=ON "$@" > "$work/$name.log" 2>&1 &&
        cmake --build "$work/$name" -j 2 >> "$work/$name.log" 2>&1 &&
        ctest --test-dir "$work/$name" --output-on-failure -LE server >> "$work/$name.log" 2>&1 &&
        touch "$work/$name.passed"
}

# These do not depend on the builds below and run beside them.
sh "$root/tools/check-no-float.sh" > "$work/no-float.log" 2>&1 &
no_float=$!
sh "$root/tools/check-no-float.sh" "$root/tests/planted_double.c" > "$work/planted.log" 2>&1 &
planted=$!
sh "$root/tools/check-no-float.sh" "$root/tests/planted_atomic.c" \
    > "$work/planted-atomic.log" 2>&1 &
planted_atomic=$!
(cd "$root" && python3 tools/convert-font.py third_party/terminus-font |
    cmp - src/font_table.c) > "$work/font.log" 2>&1 &
font=$!

say "Builds and tests"
pids=""
builds="sanitizers"
for compiler in gcc clang; do
    build_and_test "$compiler-both" -DCMAKE_C_COMPILER=$compiler &
    pids="$pids $!"
    build_and_test "$compiler-x" -DCMAKE_C_COMPILER=$compiler -DTWOTONE_WAYLAND=OFF &
    pids="$pids $!"
    build_and_test "$compiler-wayland" -DCMAKE_C_COMPILER=$compiler -DTWOTONE_X=OFF &
    pids="$pids $!"
    build_and_test "$compiler-x-plain" -DCMAKE_C_COMPILER=$compiler \
        -DTWOTONE_WAYLAND=OFF -DTWOTONE_TRUETYPE=OFF -DTWOTONE_CUPS=OFF &
    pids="$pids $!"
    builds="$builds $compiler-both $compiler-x $compiler-wayland $compiler-x-plain"
done
# Their manual advises -O1. Without it they mostly measure how slow the compiler's own code is,
# and tests of "the program never stands still" would need longer limits.
build_and_test sanitizers -DCMAKE_C_COMPILER=gcc -DCMAKE_BUILD_TYPE=Debug \
    "-DCMAKE_C_FLAGS=-O1 -fsanitize=address,undefined -fno-sanitize-recover=all" \
    "-DCMAKE_SHARED_LINKER_FLAGS=-fsanitize=address,undefined" &
pids="$pids $!"
for pid in $pids; do wait "$pid" || true; done
for name in $builds; do
    if [ ! -e "$work/$name.passed" ]; then
        cat "$work/$name.log"
        echo "$name failed"
        exit 1
    fi
    printf '%-18s %s\n' "$name" "$(grep 'tests passed' "$work/$name.log" | tail -1)"
    if grep 'Skipped' "$work/$name.log"; then echo "Not everything was tested"; exit 1; fi
done

# Without fasm CMake leaves it out, and all its tests with it.
if [ ! -x "$work/gcc-both/demo/calculator-fasm" ]; then
    echo "The Calculator in fasm was not built. Is fasm in the PATH?"
    exit 1
fi
for section in text rodata; do
    bytes=$(size -A -d "$work/gcc-both/demo/calculator-fasm.o" |
        awk -v name=".$section" '$1 == name { print $2 }')
    if ! grep -q " $bytes bytes" "$root/README.md"; then
        echo "The README has another size than $bytes bytes for .$section of the Calculator"
        exit 1
    fi
done

# After the builds, so that the machine is not overloaded: some of these tests
# measure how often a program wakes up. clang gets no round of its own; what
# differs between compilers is tested above.
say "Tests with a display server"
server_builds="sanitizers gcc-x-plain gcc-wayland"
pids=""
for name in $server_builds; do
    ctest --test-dir "$work/$name" --output-on-failure -L server -j 2 \
        > "$work/$name.server" 2>&1 &
    pids="$pids $!"
done
for pid in $pids; do wait "$pid" || true; done
for name in $server_builds; do
    if ! grep -q '100% tests passed' "$work/$name.server"; then
        cat "$work/$name.server"
        exit 1
    fi
    printf '%-18s %s\n' "$name" "$(grep 'tests passed' "$work/$name.server")"
    # A missing server must not look like success.
    if grep 'Skipped' "$work/$name.server"; then echo "Not everything was tested"; exit 1; fi
    # This one is not even built where mounts are forbidden.
    grep -q ' test_mounts_' "$work/$name.server" ||
        { echo "$name: the lists of mounted disks were not tested"; exit 1; }
    # A test that leaves out a part of itself, for want of a program, says so.
    if grep -h 'Not tested' "$work/$name/Testing/Temporary/LastTest.log"; then exit 1; fi
    # Known (docs/known-limits.md), but nobody should have to look for it.
    grep -h 'not shown by Sway' "$work/$name/Testing/Temporary/LastTest.log" || true
done

say "Neither X nor Wayland: must be refused"
if cmake -S "$root" -B "$work/neither" -DTWOTONE_X=OFF -DTWOTONE_WAYLAND=OFF \
    > "$work/neither.log" 2>&1; then
    echo "It was accepted"
    exit 1
fi
grep -A1 'TwoTone needs a display server' "$work/neither.log"

say "What the libraries need"
needed() { objdump -p "$work/$1/libtwotone.so" | awk '/NEEDED/ { print $2 }' | tr '\n' ' '; }
echo "X only:       $(needed gcc-x-plain)"
echo "Wayland only: $(needed gcc-wayland)"
if needed gcc-x-plain | grep -E 'wayland|xkbcommon|freetype|fontconfig'; then exit 1; fi
if needed gcc-wayland | grep 'libX'; then exit 1; fi
for name in $builds; do
    [ "$name" = sanitizers ] && continue # they bring their own
    if needed "$name" | tr ' ' '\n' |
        grep -vE '^(libX11|libwayland-client|libxkbcommon|libc)\.so|^$'; then
        echo "$name needs more than it should"
        exit 1
    fi
done

say "X and Wayland code stay in their carriers"
if grep -nE '#include <(X11|wayland|xkbcommon)' "$root"/src/*.[ch] |
    grep -vE '/carrier_(x|wayland)\.c:'; then exit 1; fi
if grep -nE 'wayland-|xkbcommon' "$root"/src/carrier_x.c; then exit 1; fi
if grep -n 'X11/' "$root"/src/carrier_wayland.c; then exit 1; fi
echo "yes"

say "The font table is what the converter makes"
wait $font || { cat "$work/font.log"; exit 1; }
echo "yes"

say "No floating point"
if wait $no_float; then cat "$work/no-float.log"; else cat "$work/no-float.log"; exit 1; fi

say "Planted faults must be noticed, each for its own reason"
if wait $planted; then
    echo "The planted double was not noticed"
    exit 1
fi
# Any other failure must not count as success.
for evidence in 'planted_double\.c:[0-9]+:double ' 'planted_double\.c.*error: SSE register' \
    'planted_double\.c\.o: +U __muldf3'; do
    grep -m1 -E "$evidence" "$work/planted.log" ||
        { cat "$work/planted.log"; echo "Missing: $evidence"; exit 1; }
done
if wait $planted_atomic; then
    echo "The planted atomic was not noticed"
    exit 1
fi
grep -m1 -E 'planted_atomic\.c:[0-9]+:.*__atomic_store_n' "$work/planted-atomic.log" ||
    { cat "$work/planted-atomic.log"; echo "Missing: __atomic_store_n"; exit 1; }

say "All checks passed"
