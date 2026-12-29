#!/usr/bin/env python3
"""The same example in several languages is used in the same way, and has to show the same
pixels. The two first windows of the manual, too, open and close.
Usage: drive_examples.py HELLO HELLO COUNTDOWN PROGRAM..., where a name that ends with .py is
started with this Python."""
import sys
import time

from desktop import Program, Screen, User, at_rest, wait_until, windows
from sway import swaymsg

user = User()


def command(path):
    return [sys.executable, path] if path.endswith(".py") else [path]


def picture():
    place = windows()[0]
    return Screen().part(place.x, place.y, place.width, place.height)


def changed(before, what):
    """Waits for another picture, and then until it stays."""
    wait_until(lambda: picture() != before, what)
    last = picture()
    while True:
        time.sleep(0.1)
        now = picture()
        if now == last:
            return now
        last = now


def write(word):
    user.do(*(f"key {letter}" for letter in word), "key Return")


def click(x, y):
    """From the left and the top, or if negative from the right and the bottom."""
    place = windows()[0]
    x += place.x + (place.width if x < 0 else 0)
    y += place.y + (place.height if y < 0 else 0)
    user.do(f"move {x + 1} {y}", f"move {x} {y}", "down", "up")


def shopping(path):
    """The pictures of all steps."""
    program = Program(*command(path), TT_SCALE="1")
    wait_until(windows, "a window")
    at_rest()
    user.do("key F5")  # Sway can lose the first key of a new keyboard
    time.sleep(0.3)
    seen = [picture()]

    def step(what, act, *values):
        act(*values)
        seen.append(changed(seen[-1], f"{path}: {what}"))

    step("milk", write, "milk")
    step("eggs", write, "eggs")
    two = seen[-1]
    step("bread", write, "bread")
    step("a row is chosen", click, 40, 186)
    step("it is removed", user.do, "key Delete")
    step("back in the field", click, 40, 60)
    if seen[-1] != two:
        sys.exit(f"{path}: two things and one that was removed are not two things")
    step("text", user.do, "key t", "key e", "key a")
    step("the button", click, -40, 60)
    user.do("key q ctrl")
    if program.end() != 0:
        sys.exit(f"{path} did not end well")
    wait_until(lambda: not windows(), "the window to close")
    return seen


def countdown(path):
    program = Program(*command(path), TT_SCALE="1")
    wait_until(windows, "a window")
    at_rest()
    first = picture()
    later = changed(first, "the clock to go on")
    changed(later, "the clock to go on again")
    # The first second after it can be short, so that nobody sees the 60.
    click(-40, -30)
    wait_until(lambda: picture() in (first, later), "the start again")
    swaymsg("[title=.]", "kill")
    if program.end() != 0:
        sys.exit(f"{path} did not end well")


def hello(path):
    program = Program(*command(path), TT_SCALE="1")
    wait_until(windows, "a window")
    at_rest()
    seen = picture()
    click(-40, -30)
    if program.end() != 0:
        sys.exit(f"{path} did not end well")
    wait_until(lambda: not windows(), "the window to close")
    return seen


if len(sys.argv) < 6:
    sys.exit(__doc__)
if hello(sys.argv[1]) != hello(sys.argv[2]):
    sys.exit("The first window of the manual looks different in Python")
examples = [(path, shopping(path)) for path in sys.argv[4:]]
for path, seen in examples[1:]:
    for number, (one, other) in enumerate(zip(examples[0][1], seen)):
        if one != other:
            sys.exit(f"{path} looks different from {examples[0][0]} in step {number}")
countdown(sys.argv[3])
print(f"{len(examples)} programs look the same in {len(examples[0][1])} steps")
