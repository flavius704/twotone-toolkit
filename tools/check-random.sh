#!/bin/sh
# Random calls, clicks, keys and sizes, under the sanitizers. For a milestone it
# runs for an hour. Usage: tools/check-random.sh SECONDS [SEED]
set -eu

root=$(cd "$(dirname "$0")/.." && pwd)
work=$root/build-random
mkdir -p "$work"
seconds=$1
seed=${2:-$(date +%s)}
cmake -S "$root" -B "$work" -DCMAKE_BUILD_TYPE=Debug \
    "-DCMAKE_C_FLAGS=-O1 -fsanitize=address,undefined -fno-sanitize-recover=all" \
    "-DCMAKE_SHARED_LINKER_FLAGS=-fsanitize=address,undefined" > "$work/log.txt"
cmake --build "$work" -j 4 >> "$work/log.txt"
TEST_INJECT=$work/tests/inject
mkdir -p "$work/kept" # the traffic of failures
KEEP_LOGS=$work/kept
# A number of their own, to tell them from a program that lost its server.
ASAN_OPTIONS=exitcode=86:handle_abort=1 # and where it was when it took too long
UBSAN_OPTIONS=exitcode=86
LSAN_OPTIONS=suppressions=$root/tests/leaks.txt
export LSAN_OPTIONS TEST_INJECT KEEP_LOGS ASAN_OPTIONS UBSAN_OPTIONS

pids=""
stop_all() {
    trap '' INT TERM HUP
    for each in $pids; do kill "${each#*:}" 2> /dev/null || true; done
    wait
    exit 1
}
trap stop_all INT TERM HUP
run() { # name, server, command...
    name=$1
    shift
    sh "$root/tests/with-server.sh" "$@" > "$work/$name.txt" 2>&1 &
    pids="$pids $name:$!"
}
run calls-x x env "TT_PRINT_HELPER=$root/tests/bad_helper.sh" "$work/tests/random_program" "$seed" "$seconds"
run calls-wayland wayland env "TT_PRINT_HELPER=$root/tests/bad_helper.sh" "$work/tests/random_program" "$((seed + 1))" "$seconds"
# If Sway itself crashes, that must be said, and the time still has to be used up.
user() { # server, seed, program
    pids=""
    trap stop_all INT TERM HUP # a subshell forgets it
    end=$(($(date +%s) + seconds))
    crashes=0
    while [ "$(date +%s)" -lt "$end" ]; do
        code=0
        sh "$root/tests/with-server.sh" "$1" python3 "$root/tests/monkey.py" \
            $((end - $(date +%s))) $(($2 + crashes)) "$3" &
        child=$!
        pids="user:$child"
        # If the script itself is killed, this subshell would go on.
        while kill -0 $$; do sleep 1; done > /dev/null 2>&1 && kill $child &
        watcher=$!
        pids="user:$child watcher:$watcher" # stop_all waits for both
        wait $child || code=$?
        kill $watcher 2> /dev/null || true
        [ $code = 0 ] && break
        [ $code = 76 ] || return 1
        crashes=$((crashes + 1))
    done
    echo "done; Sway itself crashed $crashes times"
}
# Both versions of the Calculator get their turn, if fasm is there.
calculator=$work/demo/twotone-calculator-sampler
other=$work/demo/calculator-fasm
[ -x "$other" ] || other=$calculator
user xwayland "$seed" "$other" > "$work/user-x.txt" 2>&1 &
pids="$pids user-x:$!"
user wayland "$((seed + 1))" "$calculator" > "$work/user-wayland.txt" 2>&1 &
pids="$pids user-wayland:$!"
result=0
for each in $pids; do
    if wait "${each#*:}"; then
        echo "${each%:*}: $(grep -v '^Sway crashed' "$work/${each%:*}.txt" | tail -2 | tr '\n' ' ')"
    else
        cat "$work/${each%:*}.txt"
        echo "${each%:*} failed, seed $seed"
        result=1
    fi
done
exit $result
