#!/bin/sh
# The shared library may show only names that start with tt_.
# Usage: check-exports.sh libtwotone.so
set -eu

names=$(nm -D --defined-only "$1" | awk '{ print $NF }' | sed 's/@.*//')
echo "$names" | grep -q '^tt_init$' || { echo "tt_init is not exported by $1"; exit 1; }
if echo "$names" | grep -v '^tt_'; then
    echo "The names above must not be visible in $1"
    exit 1
fi
