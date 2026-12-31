#!/bin/sh
# No floating point, atomics or inline assembler in our code.
# The same goes for the Calculator.
#
#   check-no-float.sh          checks the library
#   check-no-float.sh FILE.c   builds FILE.c into the library first
#
# No single test sees everything, so there are three:
# - The words in the sources. Atomics and inline assembler often leave no trace
#   in an object file.
# - The compiler: on x86-64 it refuses most floating point, but not all. It also
#   warns about numbers like 1.5, which it may work out itself. Those with a
#   letter at the end, like 1.5f, are found in the sources.
# - The object files, on x86-64 and i386: instead of refusing, the compiler can
#   quietly call helper functions, and those have names.
set -eu

root=$(cd "$(dirname "$0")/.." && pwd)
work=$(mktemp -d)
trap 'rm -rf "$work"' EXIT
extra=${1:-}
result=0

build() { # directory, compiler flags
    cmake -S "$root" -B "$work/$1" -DCMAKE_C_COMPILER=gcc -DCMAKE_C_FLAGS="$2 -Wunsuffixed-float-constants" \
        -DTWOTONE_TESTS=OFF \
        -DTWOTONE_EXTRA_SOURCE="$root/demo/engine.c;$root/demo/calculator.c${extra:+;$extra}" \
        > "$work/$1.log" 2>&1 &&
    cmake --build "$work/$1" --target twotone_objects >> "$work/$1.log" 2>&1
}

words='float|double|_Complex|_Float[0-9]+x?|__float(80|128)|_Decimal[0-9]+'
words="$words|asm|__asm|__asm__|_Atomic"
parts='math\.h|stdatomic|__atomic_|__sync_|__builtin_ia32|([a-z]mm|x86)intrin\.h|arm_neon\.h'
# %f and so on, inside a text. Two percent signs are only a sign.
formats='"([^"%]|%[^"])*%([0-9]+[$])?[-+ #0-9.*'"'"']*[lL]?[aAeEfFgG]'

# grep ends with 1 if it found nothing, and with 2 if it could not read a file.
# A file that was not read is not clean.
search() {
    grep -n "$@" "$root"/src/*.[ch] "$root"/include/*.h "$root"/demo/*.[ch] ${extra:+"$extra"} && return
    [ $? = 1 ] || echo "(a file could not be read)"
}
numbers='(^|[^0-9a-zA-Z_.])([0-9]+\.[0-9]*|\.[0-9]+|[0-9]+[eE][-+]?[0-9]+)([eE][-+]?[0-9]+)?[fFlLdD]'
numbers="$numbers|0[xX][0-9a-fA-F.]+[pP][-+]?[0-9]"
found=$(search -wE "$words" 2>&1; search -E "$parts|$formats|$numbers" 2>&1)
if [ -n "$found" ]; then
    echo "$found"
    echo "sources: the lines above use something that is not allowed"
    result=1
else
    echo "sources: no floating point, atomics or inline assembler"
fi

# The helpers are named after what they do and their types: __muldf3,
# __floatsidf, __fixsfsi and so on. sf, df, xf and tf are the float types.
check_helpers() { # directory
    objects=$(find "$work/$1" -name '*.o')
    [ -n "$objects" ] || { echo "$1: no object files found"; result=1; return; }
    # shellcheck disable=SC2086
    if nm -A -u $objects | grep -E ' __[a-z]+[sdxt]f[a-z]*[0-9]?$| __(atomic|sync|bid|dpd)_'; then
        echo "$1: the calls above are floating point or atomic helpers"
        result=1
    else
        echo "$1: no helper calls for floating point or atomics"
    fi
}

build i386 "-m32 -march=i386 -mgeneral-regs-only" &
i386=$!
if build x86-64 "-mgeneral-regs-only"; then
    check_helpers x86-64
else
    grep -E 'error|Error' "$work/x86-64.log" || cat "$work/x86-64.log"
    echo "x86-64: the build without floating point failed"
    result=1
fi
if wait $i386; then
    check_helpers i386
else
    cat "$work/i386.log"
    echo "i386: the build failed"
    result=1
fi
exit $result
