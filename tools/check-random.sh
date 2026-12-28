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
export TEST_INJECT

pids=""
run() { # name, server, command...
    name=$1
    shift
    sh "$root/tests/with-server.sh" "$@" > "$work/$name.txt" 2>&1 &
    pids="$pids $name:$!"
}
run calls-x x "$work/tests/random_program" "$seed" "$seconds"
run calls-wayland wayland "$work/tests/random_program" "$((seed + 1))" "$seconds"
run user-x xwayland python3 "$root/tests/monkey.py" "$seconds" "$seed" "$work/demo/calculator"
run user-wayland wayland python3 "$root/tests/monkey.py" "$seconds" "$seed" \
    "$work/demo/calculator"
result=0
for each in $pids; do
    if wait "${each#*:}"; then
        echo "${each%:*}: $(tail -1 "$work/${each%:*}.txt")"
    else
        cat "$work/${each%:*}.txt"
        echo "${each%:*} failed, seed $seed"
        result=1
    fi
done
exit $result
