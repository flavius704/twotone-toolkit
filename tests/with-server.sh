#!/bin/sh
# Runs a command with a display server of its own, without a screen.
#
#   with-server.sh x COMMAND...         an X server (Xvfb), no window manager
#   with-server.sh wayland COMMAND...   Sway
#   with-server.sh xwayland COMMAND...  Sway, but the toolkit uses X
#
# Ends with 77 if the server is not installed: CTest shows that as "skipped".
# The process number of the server is in TEST_SERVER.
set -eu

kind=$1
shift
work=$(mktemp -d "${TMPDIR:-/tmp}/twotone.XXXXXX")
server=
command=
watcher=
gone() { # process number, seconds: waits, and returns 1 if it is still there
    tries=$(($2 * 20))
    while kill -0 "$1" 2> /dev/null; do
        tries=$((tries - 1))
        [ $tries -gt 0 ] || return 1
        sleep 0.05
    done
}
finish() {
    trap '' INT TERM HUP
    # Still running only if we were stopped. It has to end its own programs.
    if [ -n "$command" ] && kill "$command" 2> /dev/null; then
        gone "$command" 5 || kill -KILL "$command" 2> /dev/null || true
    fi
    [ -z "$watcher" ] || kill "$watcher" 2> /dev/null || true
    if [ -n "$server" ]; then
        kill "$server" 2> /dev/null || true
        wait "$server" 2> /dev/null || true
    fi
    rm -rf "$work"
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

unset DISPLAY WAYLAND_DISPLAY WAYLAND_SOCKET TT_SCALE TT_BACKEND || true

if [ "$kind" = x ]; then
    command -v Xvfb > /dev/null || exit 77
    Xvfb -displayfd 3 -screen 0 "${TEST_SCREEN:-1280x800x24}" -nolisten tcp -noreset \
        3> "$work/ready" > "$work/log" 2>&1 &
    server=$!
    wait_for "$work/ready"
    DISPLAY=:$(cat "$work/ready")
    export DISPLAY
else
    command -v sway > /dev/null || exit 77
    chmod 700 "$work"
    cat > "$work/config" << END
xwayland $([ "$kind" = xwayland ] && echo force || echo disable)
output HEADLESS-1 resolution 1280x800
default_border none
for_window [app_id=".*"] floating enable
for_window [class=".*"] floating enable
exec sh -c 'echo "\$WAYLAND_DISPLAY \$DISPLAY \$SWAYSOCK" > $work/ready.part; mv $work/ready.part $work/ready'
END
    XDG_RUNTIME_DIR=$work WLR_BACKENDS=headless WLR_RENDERER=pixman WLR_LIBINPUT_NO_DEVICES=1 \
        sway -c "$work/config" > "$work/log" 2>&1 &
    server=$!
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
result=0
# In the background, because the shell handles a signal only when it does not
# wait for a command in the foreground.
"$@" <&0 &
command=$!
# If whoever started us is killed, nobody tells us.
while kill -0 "$PPID" 2> /dev/null; do sleep 1; done > /dev/null 2>&1 && kill $$ &
watcher=$!
wait "$command" || result=$?
command=
exit $result
