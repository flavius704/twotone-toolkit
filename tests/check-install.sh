#!/bin/sh
# Installs into an empty directory. The Calculator has to run from there, with the
# library beside it and not the one in the build directory, and its name, .desktop
# file and icons have to fit together.
# Usage: check-install.sh CMAKE BUILD-DIRECTORY
set -eu

place=$(mktemp -d "${TMPDIR:-/tmp}/twotone.XXXXXX")
trap 'rm -rf "$place"' EXIT
"$1" --install "$2" --prefix "$place" > "$place/log"

id=twotone-calculator-sampler
[ "$("$place/bin/$id" --test '0.1+0.2=')" = 0.3 ] || { echo "It does not run"; exit 1; }
if ! ldd "$place/bin/$id" | grep 'libtwotone' | grep -q "$place"; then
    echo "It uses another library:"
    ldd "$place/bin/$id"
    exit 1
fi
desktop=$place/share/applications/$id.desktop
for key in Exec Icon StartupWMClass; do
    grep -qx "$key=$id" "$desktop" || { echo "$key does not fit"; exit 1; }
done
for size in 16 22 24 32 48 64 128 256; do
    [ -s "$place/share/icons/hicolor/${size}x$size/apps/$id.png" ] ||
        { echo "No icon of size $size"; exit 1; }
done
if command -v desktop-file-validate > /dev/null; then desktop-file-validate "$desktop"; fi
