#!/bin/sh
# Installs into an empty directory. The samplers have to run from there, with the
# library beside them and not the one in the build directory, and their names, .desktop
# files and icons have to fit together.
# Usage: check-install.sh CMAKE BUILD-DIRECTORY
set -eu

place=$(mktemp -d "${TMPDIR:-/tmp}/twotone.XXXXXX")
# CMake notes there what it installed. Keep the list of a real installation.
manifest=$2/install_manifest.txt
[ ! -e "$manifest" ] || cp "$manifest" "$place/manifest"
finish() {
    rm -f "$manifest"
    [ ! -e "$place/manifest" ] || cp "$place/manifest" "$manifest"
    rm -rf "$place"
}
trap finish EXIT
# Not "--prefix $place": whoever makes a package may have given whole paths for some folders,
# and only DESTDIR moves those, too.
DESTDIR=$place "$1" --install "$2" --prefix / > "$place/log"

[ "$("$place/bin/twotone-calculator-sampler" --test '0.1+0.2=')" = 0.3 ] ||
    { echo "It does not run"; exit 1; }
for id in twotone-calculator-sampler twotone-parts-sampler; do
    if ! ldd "$place/bin/$id" | grep 'libtwotone' | grep -q "$place"; then
        echo "$id uses another library:"
        ldd "$place/bin/$id"
        exit 1
    fi
    desktop=$place/share/applications/$id.desktop
    for key in Exec Icon StartupWMClass; do
        grep -qx "$key=$id" "$desktop" || { echo "$key of $id does not fit"; exit 1; }
    done
    for size in 16 22 24 32 48 64 128 256; do
        [ -s "$place/share/icons/hicolor/${size}x$size/apps/$id.png" ] ||
            { echo "No icon of size $size for $id"; exit 1; }
    done
    if command -v desktop-file-validate > /dev/null; then desktop-file-validate "$desktop"; fi
done
