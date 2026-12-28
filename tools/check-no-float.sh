#!/bin/sh
# HANDOFF section 9: no floating point and no atomics in our code.
#
#   check-no-float.sh          checks the library
#   check-no-float.sh FILE.c   builds FILE.c into the library first
#
# On x86-64 the compiler itself refuses floating point. For i386 it quietly
# calls helper functions instead, so we look for those in the object files.
set -eu

root=$(cd "$(dirname "$0")/.." && pwd)
work=$(mktemp -d)
trap 'rm -rf "$work"' EXIT
extra=${1:-}
result=0

build() { # directory, compiler flags
    cmake -S "$root" -B "$work/$1" -DCMAKE_C_COMPILER=gcc -DCMAKE_C_FLAGS="$2" \
        -DTWOTONE_TESTS=OFF -DTWOTONE_TRUETYPE=OFF -DTWOTONE_EXTRA_SOURCE="$extra" \
        > "$work/$1.log" 2>&1 &&
    cmake --build "$work/$1" --target twotone_objects >> "$work/$1.log" 2>&1
}

build i386 "-m32 -march=i386 -mgeneral-regs-only" &
i386=$!
if build x86-64 "-mgeneral-regs-only"; then
    echo "x86-64: no floating point"
else
    grep -E 'error|Error' "$work/x86-64.log" || cat "$work/x86-64.log"
    echo "x86-64: the build without floating point failed"
    result=1
fi

if wait $i386; then
    objects=$(find "$work/i386" -name '*.o')
    [ -n "$objects" ] || { echo "i386: no object files found"; exit 1; }
    # The helpers are named after what they do and their types: __muldf3,
    # __floatsidf, __fixsfsi and so on. sf, df, xf and tf are the float types.
    # shellcheck disable=SC2086
    if nm -A -u $objects | grep -E ' __[a-z]+([sdxt]f[a-z]*[0-9]?|_fetch.*)$| __(atomic|sync)_'; then
        echo "i386: the calls above are floating point or atomic helpers"
        result=1
    else
        echo "i386: no helper calls for floating point or atomics"
    fi
else
    cat "$work/i386.log"
    echo "i386: the build failed"
    result=1
fi
exit $result
