#!/bin/sh
# A text area with texts of 1, 10 and 100 MB: how long everything takes, and the memory.
# Usage: [NO_WRAP=1] measure-large.sh BUILD [x|wayland] [MEGABYTES...]
set -eu
build=$(cd "$1" && pwd)
server=${2:-x}
[ $# -gt 2 ] && shift 2 || set -- 1 10 100
here=$(cd "$(dirname "$0")/.." && pwd)
work=$(mktemp -d)
trap 'rm -rf "$work"' EXIT INT TERM

python3 - "$work" "$@" <<'END'
import random
import sys

random.seed(3)
words = """the of and a to in is that it was for on are as with they at be this from have or by one
had not but what all were when we there can an your which their said if do will each about how up
out them then many some so these would other into has more like see time could no make than first
been its who now people my made over down only way find use may water long little very after""".split()
text = "\n".join(" ".join(random.choices(words, k=random.randint(0, 22))) for _ in range(20000))
text = (text + "\n")[:1000000].ljust(1000000, "x")
for size in map(int, sys.argv[2:]):
    for name, part in (("lines", text), ("one-line", text.replace("\n", " ")),
                       ("empty-lines", "\n" * 1000000)):
        with open(f"{sys.argv[1]}/{size} MB {name}", "w") as file:
            for _ in range(size):
                file.write(part)
END

echo "Milliseconds: usual/longest of several; memory in MB"
{
    echo "text;first screen;all of it;to the end;type at the end;at the start;in the middle;scroll;resize;count the rest;cut all;paste all;memory"
    for size in "$@"; do
        for name in lines one-line empty-lines; do
            printf '%s;' "$size MB $name"
            sh "$here/tests/with-server.sh" "$server" "$build/tests/large_program" \
                "$work/$size MB $name" | tr ' ' ';'
        done
    done
} | column -t -s ';'
