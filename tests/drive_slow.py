#!/usr/bin/env python3
"""A program that is slow for a moment, in Sway. It is stopped, things happen,
and it goes on. Usage: drive_slow.py CALCULATOR"""
import os
import signal
import sys
import tempfile
import time

from desktop import clock, Program, User, wait_until, windows
from sway import swaymsg
import traffic

user = User()
work = tempfile.TemporaryDirectory()
log = os.path.join(work.name, "log")


def start(count):
    """The only window, or the second one. Each has a log of its own."""
    program = Program("sh", "-c", 'WAYLAND_DEBUG=1 exec "$@" 2> "$0"',
                      log if count == 2 else log + "-other", sys.argv[1], TT_SCALE="1")
    # Its own window: that of a program which has just ended could still be listed.
    wait_until(lambda: '"success": true' in swaymsg(f"[pid={program.process.pid}]", "nop"),
               "a window")
    wait_until(lambda: len(windows()) == count, f"{count} windows")
    return program


def focus(program):
    swaymsg(f"[pid={program.process.pid}]", "focus")
    time.sleep(0.2)


def stop(program):
    os.kill(program.process.pid, signal.SIGSTOP)


def go_on(program):
    os.kill(program.process.pid, signal.SIGCONT)
    time.sleep(0.4)


def menus(since, what):
    return sum(name == what and (name == "get_popup" or thing.startswith("xdg_popup#"))
               for _, thing, name, _ in traffic.messages(log, since))


def pictures(since):
    """The heights of the new pictures."""
    return (int(values[3]) for _, _, name, values in traffic.messages(log, since)
            if name == "create_buffer")


# F10 is pressed, and the user goes to another window before the menu opens. The
# keyboard must work again when they come back.
other = start(1)
for way_back in ("while it is stopped", "before the menu closes", "later", "over Help",
                 "after another menu", "after Sway closed another menu"):
    calculator = start(2)
    swaymsg(f"[pid={other.process.pid}]", "move", "position", "800", "100")
    swaymsg(f"[pid={calculator.process.pid}]", "move", "position", "200", "100")
    # Already inside: Sway gives the keyboard to a window that the pointer enters.
    user.do("move 210 110", "move 211 110")
    focus(calculator)
    if "another menu" in way_back:
        user.do("key F10")
        time.sleep(0.3)
    if way_back == "after another menu":
        user.do("key Escape")
        time.sleep(0.2)
    since = os.path.getsize(log)
    stop(calculator)
    if way_back == "after Sway closed another menu":
        user.click(1000, 300) # in the other window
        time.sleep(0.1)
        user.do("move 210 110", "move 211 110")
        focus(calculator)
    user.do("key F10")
    time.sleep(0.1)
    focus(other)
    if way_back == "while it is stopped":
        focus(calculator)
    if way_back == "over Help": # its menu would take the place of the first one
        user.do("move 270 110", "move 271 110")
    go_on(calculator)
    limit = clock() + 5
    while menus(since, "get_popup") == 0:
        if clock() > limit:
            came = any(name == "key" and values[2:] == ["68", "1"]
                       for _, _, name, values in traffic.messages(log, since))
            sys.exit(f"{way_back}: no menu. F10 {'came' if came else 'did not come'}: {windows()}")
        time.sleep(0.02)
    if way_back not in ("while it is stopped", "later"):
        focus(calculator)
    # The user may return at any time, and then it is too late. So the menu has to
    # be gone before the server has answered to it.
    if way_back != "while it is stopped" and menus(since, "configure") != 0:
        sys.exit(f"{way_back}: the menu was closed too late")
    user.do("key Escape")
    time.sleep(0.2)
    if way_back == "later":
        focus(calculator)
    user.do("key q ctrl")
    if calculator.end() != 0:
        sys.exit(f"{way_back}: the keyboard is lost")
if other.process.poll() is not None:
    sys.exit("The other window got the keys")
other.process.kill()
other.process.wait()

# The same size twice, before the program could draw it.
calculator = start(1)
log += "-other"
swaymsg("floating", "enable")
time.sleep(0.3)
for size in (("600", "500"), ("500", "600")):
    stop(calculator)
    swaymsg("resize", "set", *size)
    time.sleep(0.3)
    swaymsg("fullscreen", "enable")
    swaymsg("fullscreen", "disable")
    time.sleep(0.3)
    go_on(calculator)

# The text of the About box needs more lines in another width, so it needs another height.
# It must not send a picture that is too low first.
swaymsg("floating", "enable")
for size in (("788", "186"), ("900", "150"), ("700", "186"), ("788", "186"), ("900", "150")):
    user.do("key F10", "key Left", "key Return")
    wait_until(lambda: any(each.title.startswith("About") for each in windows()), "the About box")
    time.sleep(0.3)
    since = os.path.getsize(log)
    swaymsg('[title="^About"]', "resize", "set", *size)
    wait_until(lambda: any(True for _ in pictures(since)), "a picture of the About box")
    time.sleep(0.3)
    first = next(pictures(since))
    least = [int(values[1]) for _, _, name, values in traffic.messages(log)
             if name == "set_min_size"][-1]
    if first != least:
        sys.exit(f"The About box: first a picture {first} high, but it needs {least}")
    user.do("key Escape")
    wait_until(lambda: len(windows()) == 1, "the About box is closed")
wrong = traffic.answered_with_old_picture(log)
if wrong:
    sys.exit(f"Agreed to a size and showed another {wrong} times")
user.do("key q ctrl")
if calculator.end() != 0:
    sys.exit("The Calculator did not end well")
