#!/bin/sh
# Runs a command with a display server of its own, without a screen.
#
#   with-server.sh x COMMAND...         an X server (Xvfb), no window manager
#   with-server.sh icewm COMMAND...     the same with the window manager IceWM
#   with-server.sh twm COMMAND...       the same with twm, which knows no modern hints
#   with-server.sh wayland COMMAND...   Sway
#   with-server.sh xwayland COMMAND...  Sway, but the toolkit uses X
#
# Ends with 77 if the server is not installed: CTest shows that as "skipped".
# The process number of the server is in TEST_SERVER.
set -eu

kind=$1
shift
# No test may print, or even ask, with the CUPS of this computer. Those that need the helper say
# which one, and with-cups.sh has a CUPS of its own.
export TT_PRINT_HELPER="${TT_PRINT_HELPER:-/nowhere/twotone-print}"
export CUPS_SERVER="${CUPS_SERVER:-/nowhere/cups.sock}"
manager=
case $kind in
icewm | twm)
    manager=$kind
    kind=x
    ;;
esac
# The name of a socket has 103 letters at most, and Sway needs about 45 of them.
place=${TMPDIR:-/tmp}
[ ${#place} -le 55 ] || place=/tmp
work=$(mktemp -d "$place/twotone.XXXXXX")
server=
managing=
command=
watcher=
claim=
end() { # process number: asks, and after 5 seconds no longer asks
    kill "$1" 2> /dev/null || return 0
    (
        tries=50
        while [ $tries -gt 0 ] && kill -0 "$1"; do
            tries=$((tries - 1))
            sleep 0.1
        done
        kill -KILL "$1"
    ) > /dev/null 2>&1 &
    wait "$1" 2> /dev/null || true
    kill $! 2> /dev/null || true
}
clean() {
    # A server that was killed leaves these. Only ours: its number is in the lock.
    number=${DISPLAY#:}
    if [ -n "$number" ] && [ "$(tr -d ' ' 2> /dev/null < "/tmp/.X$number-lock")" = "$server" ]; then
        rm -f "/tmp/.X$number-lock" "/tmp/.X11-unix/X$number"
    fi
    [ -z "$claim" ] || rmdir "$claim" 2> /dev/null || true
    rm -rf "$work"
}
finish() {
    trap '' INT TERM HUP
    # Still running only if we were stopped. It has to end its own programs.
    [ -z "$command" ] || end "$command"
    [ -z "$managing" ] || end "$managing"
    [ -z "$server" ] || end "$server"
    # Not earlier: we may still be killed while we wait for the others.
    [ -z "$watcher" ] || kill "$watcher" 2> /dev/null || true
    clean
}
# If whoever started us is killed, nobody tells us, but we get another parent. If
# we are killed ourselves, somebody has to clean up. So this runs beside us from
# the beginning, and finds the numbers of the others in files.
watch() {
    set +e # most of these may be gone already
    while [ "$(ps -o ppid= -p $$ | tr -d ' \n')" = "$PPID" ]; do sleep 1; done
    kill $$ # if we live, we end the others, and then this
    while kill -0 $$; do sleep 1; done
    server=$(cat "$work/server")
    command=$(cat "$work/command")
    [ "$kind" = x ] && DISPLAY=:$(cat "$work/ready")
    [ -z "$command" ] || kill "$command"
    sleep 2
    [ -z "$server" ] || kill "$server"
    sleep 1
    [ -z "$command" ] || kill -KILL "$command"
    [ -z "$server" ] || kill -KILL "$server"
    clean
}
trap finish EXIT
trap 'exit 1' INT TERM HUP

wait_for() { # file
    tries=0
    while [ ! -s "$1" ]; do
        tries=$((tries + 1))
        if [ $tries -gt 200 ] || ! kill -0 "$server" 2> /dev/null; then
            echo "The server did not start:"
            cat "$work/log"
            exit 1
        fi
        sleep 0.05
    done
}

unset DISPLAY WAYLAND_DISPLAY WAYLAND_SOCKET SWAYSOCK TT_SCALE TT_BACKEND TT_COLOURS || true
unset TEST_MANAGER TEST_MANAGER_NAME || true
unset SESSION_MANAGER || true # or our window managers register with the desktop of the user
DISPLAY=
if [ "$kind" = x ]; then
    # Some servers would all take the number 0, and each the place of the one before.
    number=100
    until claim=/tmp/twotone-display-$number && [ ! -e "/tmp/.X11-unix/X$number" ] &&
        [ ! -e "/tmp/.X$number-lock" ] && mkdir "$claim" 2> /dev/null; do
        number=$((number + 1))
        [ $number -lt 1000 ] || { echo "No number is free for a server"; exit 1; }
    done
fi
watch > /dev/null 2>&1 < /dev/null &
watcher=$!

if [ "$kind" = x ]; then
    for program in Xvfb $manager ${manager:+setxkbmap}; do
        command -v "$program" > /dev/null || exit 77
    done
    # If two servers make this at the same time, one of them gives up.
    mkdir -m 1777 /tmp/.X11-unix 2> /dev/null || true
    Xvfb ":$number" -displayfd 3 -screen 0 "${TEST_SCREEN:-1280x800x24}" -nolisten tcp -noreset \
        3> "$work/ready" > "$work/log" 2>&1 &
    server=$!
    echo $server > "$work/server"
    wait_for "$work/ready"
    DISPLAY=:$(cat "$work/ready")
    export DISPLAY
    if [ -n "$manager" ]; then
        # Its own settings, not those of the user. A task bar would take room from the windows,
        # and for a moment IceWM shows the number of the workspace over them.
        mkdir "$work/icewm"
        printf 'ShowTaskBar=0\nShowWorkspaceStatus=0\n' > "$work/icewm/preferences"
        printf 'NoDefaults\nNoGrabServer\nRandomPlacement\n' > "$work/twmrc"
        case $manager in
        icewm) ICEWM_PRIVCFG=$work/icewm icewm --splash= > "$work/log-manager" 2>&1 & ;;
        twm) twm -f "$work/twmrc" > "$work/log-manager" 2>&1 & ;;
        esac
        managing=$!
        export TEST_MANAGER="$managing" TEST_MANAGER_NAME="$manager"
    fi
else
    command -v sway > /dev/null || exit 77
    chmod 700 "$work"
    cat > "$work/config" << END
xwayland $([ "$kind" = xwayland ] && echo force || echo disable)
output HEADLESS-1 resolution 1280x800
default_border none
focus_on_window_activation focus
for_window [app_id=".*"] floating enable
for_window [class=".*"] floating enable
exec sh -c 'echo "\$WAYLAND_DISPLAY \$DISPLAY \$SWAYSOCK" > $work/ready.part; mv $work/ready.part $work/ready'
END
    XDG_RUNTIME_DIR=$work WLR_BACKENDS=headless WLR_RENDERER=pixman WLR_LIBINPUT_NO_DEVICES=1 \
        sway -c "$work/config" > "$work/log" 2>&1 &
    server=$!
    echo $server > "$work/server"
    wait_for "$work/ready"
    export XDG_RUNTIME_DIR="$work"
    if [ "$kind" = xwayland ]; then
        read -r TEST_WAYLAND DISPLAY SWAYSOCK < "$work/ready"
        export DISPLAY
    else
        read -r WAYLAND_DISPLAY SWAYSOCK < "$work/ready"
        TEST_WAYLAND=$WAYLAND_DISPLAY
        export WAYLAND_DISPLAY
    fi
    export SWAYSOCK TEST_WAYLAND
fi
export TEST_SERVER="$server"
# Not that of the user, also with an X server.
export XDG_RUNTIME_DIR="$work"
export XDG_CONFIG_HOME="$work/settings" # nobody's: there are none
export LC_ALL=C # or texts are sorted differently on each computer; some tests set their own
result=0
# In the background, because the shell handles a signal only when it does not
# wait for a command in the foreground.
# Some shells give it an empty input unless we say otherwise.
if (exec 3<&0) 2> /dev/null; then exec 3<&0; else exec 3< /dev/null; fi
"$@" <&3 3<&- &
command=$!
echo $command > "$work/command"
exec 3<&-
wait "$command" || result=$?
command=
exit $result
