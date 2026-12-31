#!/bin/sh
# Runs a program with a CUPS and a printer "test" of its own. Neither has anything to do with
# those of this computer: on Linux there is no network but the computer itself, and /run and
# /etc/cups are empty, so that nothing else can even be found. Elsewhere that is not possible, and
# it only runs if TEST_CUPS=1 says that this is a machine for tests.
# What would go to the printer is kept: $CUPS_ROOT/jobs/1.options and 1.data.
# Programs ask CUPS through its socket, as usual, or with CUPS_BY_PORT=1 through a port. Only then
# does CUPS say correctly where the names of the options are. Otherwise its library tries port 80
# again for each of them, which on the BSDs takes some seconds for every window.
# Usage: with-cups.sh PROGRAM [ARGUMENTS]   77: cannot be tested here
if [ -z "$INSIDE" ] && [ "$(uname)" = Linux ]; then
    unshare -rmn true 2> /dev/null || { echo "No namespaces of our own here"; exit 77; }
    INSIDE=1 IDS="$(id -u) $(id -g)" exec unshare -rmn sh "$0" "$@"
elif [ "$INSIDE" = 1 ]; then
    { mount -t tmpfs none /run && mount -t tmpfs none /etc/cups && ip link set lo up; } || exit 77
    INSIDE=2 exec unshare -U --map-user="${IDS% *}" --map-group="${IDS#* }" sh "$0" "$@"
elif [ -z "$INSIDE" ] && [ "$TEST_CUPS" != 1 ]; then
    echo "Only with TEST_CUPS=1, on a machine for tests"
    exit 77
fi
unset INSIDE IDS DBUS_SESSION_BUS_ADDRESS DBUS_SYSTEM_BUS_ADDRESS
PATH=$PATH:/usr/sbin:/usr/local/sbin:/usr/pkg/sbin
for program in cupsd ippeveprinter lpadmin; do
    command -v $program > /dev/null || { echo "$program is not here"; exit 77; }
done
theirs=$(cups-config --serverbin) && data=$(cups-config --datadir) || exit 77
grep -q '^application/pdf[[:space:]]' "$data"/mime/*.convs 2> /dev/null ||
    { echo "This CUPS has no filter for PDF files"; exit 77; }

root=$(mktemp -d /tmp/twotone-cups-XXXXXX) || exit 1
port=$((20000 + $$ % 10000 * 2)) # and the next one, for CUPS
mkdir -p "$root/bin/backend" "$root/spool/tmp" "$root/cache" "$root/state" "$root/log" \
    "$root/home" "$root/jobs"
for part in daemon filter cgi-bin notifier; do ln -s "$theirs/$part" "$root/bin/$part"; done
# Instead of the usual one, which only root may start.
cat > "$root/bin/backend/ipp" <<END
#!/bin/sh
[ \$# -gt 0 ] || exit 0
cat \$6 > $root/jobs/\$1.data
printf '%s\n' "copies=\$4 \$5" > $root/jobs/\$1.options
END
chmod 755 "$root/bin/backend/ipp"
cat > "$root/cups-files.conf" <<END
ServerRoot $root
ServerBin $root/bin
DataDir $data
CacheDir $root/cache
StateDir $root/state
PidFile $root/state/cupsd.pid
RequestRoot $root/spool
TempDir $root/spool/tmp
AccessLog $root/log/access
ErrorLog $root/log/error
PageLog $root/log/page
User $(id -un)
Group $(id -gn)
SystemGroup $(id -gn)
END
cat > "$root/cupsd.conf" <<END
LogLevel debug
Listen $root/socket
Listen localhost:$((port + 1))
Browsing No
WebInterface No
DefaultAuthType None
<Location />
  Order allow,deny
  Allow all
</Location>
<Policy default>
  <Limit All>
    Order allow,deny
    Allow all
  </Limit>
</Policy>
END
export CUPS_SERVER="$root/socket" HOME="$root/home" CUPS_ROOT="$root" CUPS_SERVERROOT="$root"
[ -z "$CUPS_BY_PORT" ] || CUPS_SERVER=localhost:$((port + 1))

cupsd -f -c "$root/cupsd.conf" -s "$root/cups-files.conf" > "$root/log/out" 2>&1 &
cupsd=$!
ippeveprinter -2 -n localhost -p $port -r off -d "$root/spool" -f application/pdf,image/pwg-raster \
    "Test printer" > "$root/log/printer" 2>&1 &
printer=$!
clean_up() {
    kill $cupsd $printer 2> /dev/null
    wait
    rm -rf "$root"
}
trap 'clean_up; exit 1' INT TERM
patience=100
until lpstat -r > /dev/null 2>&1 &&
    lpadmin -p test -E -v ipp://localhost:$port/ipp/print -m everywhere > "$root/log/admin" 2>&1
do
    patience=$((patience - 1))
    if [ $patience = 0 ]; then
        tail -n 20 "$root"/log/*
        clean_up
        exit 1
    fi
    sleep 0.1
done
CUPS_PRINTER=$printer "$@"
result=$?
[ $result = 0 ] || tail -n 30 "$root/log/error"
clean_up
exit $result
