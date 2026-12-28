#!/usr/bin/env python3
"""Clicks, types and resizes at random, for a while. The program may end by
itself with 0 and is started again; anything else is a fault.
Usage: monkey.py SECONDS SEED PROGRAM [ARGUMENT...]"""
import random
import sys
import time

from sway import Program, User, swaymsg, wait_until, windows

seconds, seed = int(sys.argv[1]), int(sys.argv[2])
random.seed(seed)
user = User()
KEYS = ("Tab Return Escape space Left Right Up Down F10 BackSpace Delete 0 1 2 5 9 plus minus "
        "asterisk slash equal period KP_7 KP_Enter a f h q x").split()
end = time.monotonic() + seconds
starts = actions = 0


def start():
    global starts
    starts += 1
    started = Program(*sys.argv[3:])
    wait_until(lambda: windows() or started.process.poll() is not None, "a window", 20)
    return started


def act(places):
    place = random.choice(places)
    x, y = place.x + random.randint(-15, place.width + 15), \
        place.y + random.randint(-15, place.height + 15)
    what = random.random()
    if what < 0.35:
        user.do(f"move {max(0, x)} {max(0, y)}")
    elif what < 0.55:
        user.do("down", "up")
    elif what < 0.60:
        user.do("down")
    elif what < 0.65:
        user.do("up")
    elif what < 0.93:
        modifiers = random.choice(["", "", "", "", " shift", " alt", " ctrl"])
        user.do(f"key {random.choice(KEYS)}{modifiers}")
    elif what < 0.97:
        swaymsg("resize", "set", str(random.randint(1, 1200)), str(random.randint(1, 780)))
    elif what < 0.985:
        swaymsg("floating", "toggle")
    else:
        swaymsg("fullscreen", "toggle")


program = start()
while time.monotonic() < end:
    if program.process.poll() is not None:
        if program.process.returncode != 0:
            sys.exit(f"ended with {program.process.returncode}, seed {seed}, {actions} actions")
        program = start()
    places = windows()
    if places:
        for _ in range(10):
            act(places)
            actions += 1
if program.process.poll() is None:
    program.process.terminate()
    program.process.wait(10)
print(f"{actions} actions, {starts} starts, seed {seed}")
