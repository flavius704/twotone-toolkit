#!/usr/bin/env python3
"""Clicks, types and resizes at random, for a while. The program may end by
itself with 0 and is started again; anything else is a fault.

Ends with 76 if Sway itself crashed, which it does now and then when windows
change so quickly. Then check-random.sh starts both again.
Usage: monkey.py SECONDS SEED PROGRAM [ARGUMENT...]"""
import os
import random
import sys
import time

from sway import Program, User, swaymsg, wait_until, window, windows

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
    started = Program(*sys.argv[3:], TT_SCALE=random.choice("112"),
                      TT_OWN_TITLE=random.choice("01"))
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


def server_runs():
    """A crashed one is not collected yet, so it still has a number."""
    try:
        with open(f"/proc/{os.environ['TEST_SERVER']}/stat") as file:
            return file.read().rsplit(")", 1)[1].split()[0] not in "ZX"
    except OSError:
        return False


def stop_if_server_crashed():
    if server_runs():
        return
    # Without a server the program ends with 1. Anything else is its own fault.
    code = program.process.wait(20)
    print(f"Sway crashed after {actions} actions, seed {seed}; the program ended with {code}")
    sys.exit(76 if code in (0, 1) else 1)


def bring_back():
    """Random drags and sizes can leave the window outside the screen, or
    without the keyboard. Then nothing would be tested any more."""
    for place in windows():
        middle = place.x + place.width // 2, place.y + place.height // 2
        if not (0 <= middle[0] < 1280 and 0 <= middle[1] < 800 and place.width >= 150):
            swaymsg("fullscreen", "disable")
            swaymsg("floating", "enable")
            swaymsg("resize", "set", "400", "500")
            swaymsg("move", "position", "300", "100")
        if not any(each.focused for each in windows()):
            swaymsg(f'[title="{place.title}"]', "focus")


def still_listens():
    """The real proof: a key gets an answer. Escape, C and Ctrl+Q end it."""
    user.do("up", "key Escape", "key Escape", "key Escape")
    if window("Calculator"):
        swaymsg('[title="Calculator"]', "focus")
    user.do("key q ctrl")
    end = time.monotonic() + 10
    while program.process.poll() is None and time.monotonic() < end:
        time.sleep(0.02)
    stop_if_server_crashed()
    if program.process.poll() is None:
        sys.exit(f"The program does not listen any more, seed {seed}, {actions} actions")


program = start()
checked = 0
last_check = time.monotonic()
while time.monotonic() < end:
    stop_if_server_crashed()
    if program.process.poll() is not None:
        if program.process.returncode != 0:
            sys.exit(f"ended with {program.process.returncode}, seed {seed}, {actions} actions")
        program = start()
    places = windows()
    if places:
        for _ in range(10):
            act(places)
            actions += 1
        bring_back()
    if time.monotonic() - last_check > 10 and program.process.poll() is None:
        still_listens()
        checked += 1
        last_check = time.monotonic()
stop_if_server_crashed()
if program.process.poll() is None:
    still_listens()
    checked += 1
if program.process.returncode != 0:
    sys.exit(f"ended with {program.process.returncode}, seed {seed}, {actions} actions")
print(f"{actions} actions, {starts} starts, still listened {checked} times, seed {seed}")
