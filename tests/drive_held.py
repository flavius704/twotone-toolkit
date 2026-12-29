#!/usr/bin/env python3
"""A key is held in Sway while the window gets another size, another density, or is
hidden. It has to repeat. For that we ask the server for frames, and asking must not
show the old picture in the new size. Usage: drive_held.py PROGRAM"""
import os
import signal
import sys
import tempfile
import time

from desktop import Program, User, wait_until, windows
from sway import swaymsg
import traffic

user = User()
work = tempfile.TemporaryDirectory()
log = os.path.join(work.name, "log")
program = Program("sh", "-c", 'WAYLAND_DEBUG=1 exec "$@" 2> "$0"', log, sys.argv[1])
wait_until(lambda: len(windows()) == 2, "two windows")


def letters(name):
    """The last number that was said for this window."""
    return next((int(line.split()[1]) for line in reversed(program.read().splitlines())
                 if line.startswith(name)), 0)


def repeats(name, what):
    """The key is down. The first letter comes at once, the third only by repeating."""
    before = letters(name)
    wait_until(lambda: letters(name) >= before + 3, f"{what}: the held key does not repeat")
    user.do("keyup a")
    wrong = traffic.answered_with_old_picture(log)
    if wrong:
        sys.exit(f"{what}: agreed to a size and showed another {wrong} times")


def while_stopped(*commands, hold=True):
    """All of it arrives at once, as in a program that is slow for a moment."""
    os.kill(program.process.pid, signal.SIGSTOP)
    for command in commands:
        swaymsg(*command.split())
        time.sleep(0.3)
    if hold:
        user.do("keydown a")
    os.kill(program.process.pid, signal.SIGCONT)


# One on workspace 1, Two on workspace 2.
swaymsg('[title="^Two$"]', "move", "workspace", "2")
swaymsg("workspace", "1")
swaymsg('[title="^One$"]', "focus")
time.sleep(0.3)

swaymsg("floating", "enable")
time.sleep(0.3)
while_stopped("resize set 640 520")
repeats("One", "another size")

# 1280 x 800 of density 1 has the same pixels as 640 x 400 of density 2.
swaymsg("fullscreen", "enable")
time.sleep(0.5)
while_stopped("output HEADLESS-1 scale 2")
repeats("One", "another density")
swaymsg("output", "HEADLESS-1", "scale", "1")
time.sleep(0.5)
while_stopped("output HEADLESS-1 scale 2", "workspace 2", "workspace 1", hold=False)
time.sleep(0.5)
user.do("keydown a")
repeats("One", "another density and back again")

# A short press, and the program is slow just then. The answer to our request for a
# frame is waiting for it before the news that the key was let go.
for _ in range(20):
    before = letters("One")
    since = time.monotonic()
    user.do("keydown a")
    wait_until(lambda: letters("One") > before, "a letter")
    os.kill(program.process.pid, signal.SIGSTOP)
    if time.monotonic() - since < 0.4:  # otherwise it may repeat already, and rightly so
        break
    user.do("keyup a")
    os.kill(program.process.pid, signal.SIGCONT)
    time.sleep(0.2)
else:
    sys.exit("This computer has too much to do for a short press")
time.sleep(0.2)  # some frames later
user.do("keyup a")
time.sleep(0.7)
os.kill(program.process.pid, signal.SIGCONT)
time.sleep(0.4)
if letters("One") != before + 1:
    sys.exit(f"a short press while the program is slow: {letters('One') - before} letters")

# A hidden window gets no frames. The other one must not wait for those.
user.do("keydown a")
time.sleep(0.1)
swaymsg("workspace", "2")
time.sleep(0.3)
user.do("keyup a", "keydown a")
repeats("Two", "the first window was hidden")

swaymsg('[title="^Two$"]', "kill")
if program.end() != 0:
    sys.exit("The program did not end well")
