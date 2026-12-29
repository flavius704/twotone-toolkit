#!/bin/sh
# Installs the library into an empty directory, as a stranger would, and builds each example
# there with the very command that is written at its beginning. Then drive_examples.py uses
# them all. Runs in with-server.sh.
# Usage: check-examples.sh CMAKE BUILD-DIRECTORY PYTHON COMPILER
set -eu

cmake=$1
build=$2
python=$3
compiler=$4
here=$(cd "$(dirname "$0")" && pwd)
place=$(mktemp -d "${TMPDIR:-/tmp}/twotone.XXXXXX")
# Python would leave its __pycache__ in the repository.
export PYTHONDONTWRITEBYTECODE=1
manifest=$build/install_manifest.txt
finish() {
    rm -f "$manifest"
    [ ! -e "$place/manifest" ] || cp "$place/manifest" "$manifest"
    rm -rf "$place"
}
# CMake notes there what it installed. Keep the list of a real installation.
[ ! -e "$manifest" ] || cp "$manifest" "$place/manifest"
trap finish EXIT
# As in check-install.sh: DESTDIR also moves folders that were given as whole paths.
DESTDIR=$place "$cmake" --install "$build" --prefix / > "$place/log"

PKG_CONFIG_PATH=$(dirname "$(find "$place" -name twotone.pc)")
LD_LIBRARY_PATH=$(dirname "$PKG_CONFIG_PATH")
export PKG_CONFIG_PATH LD_LIBRARY_PATH
manual=$(find "$place" -name manual.md)
examples=$(dirname "$(find "$place" -name shopping.c)")
[ -n "$manual" ] && [ -d "$examples" ] || { echo "The manual or the examples are missing"; exit 1; }

programs=""
for language in c cpp rs; do
    source=$examples/shopping.$language
    command=$(awk '/^(\/\/| \*) +(cc|c\+\+|rustc) / { sub(/^[^a-z]+/, ""); print; exit }' "$source")
    if ! command -v "${command%% *}" > /dev/null; then
        echo "No ${command%% *} here: shopping.$language is not tested"
        continue
    fi
    mkdir "$place/$language"
    cp "$source" "$place/$language"
    (cd "$place/$language" && eval "$command")
    programs="$programs $place/$language/shopping"
done

mkdir "$place/manual"
"$python" "$here/check_manual.py" "$compiler" "$(find "$place" -name twotone.h)" "$manual" \
    "$place/manual"
cp "$examples/twotone.py" "$place/manual"
# From chapter 2 of the manual.
(cd "$place/manual" && cc hello.c -o hello $(pkg-config --cflags --libs twotone))

# shellcheck disable=SC2086 # several names
"$python" "$here/drive_examples.py" "$place/manual/hello" "$place/manual/hello.py" \
    "$examples/countdown.py" $programs "$examples/shopping.py"
