#!/bin/sh
# The shared library may show only names that start with tt_.
# Usage: check-exports.sh libtwotone.so
set -eu

# "U" and "w" are names that it needs from others. The linker of some systems adds the last
# ones to every library.
names=$(nm -D "$1" | awk 'NF == 3 && $2 !~ /[Uw]/ { print $NF }' | sed 's/@.*//' |
    grep -v -x -e _init -e _fini -e __bss_start -e _edata -e _end -e __progname -e environ)
echo "$names" | grep -q '^tt_init$' || { echo "tt_init is not exported by $1"; exit 1; }
if echo "$names" | grep -v '^tt_'; then
    echo "The names above must not be visible in $1"
    exit 1
fi
