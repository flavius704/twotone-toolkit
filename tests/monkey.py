#!/usr/bin/env python3
"""Clicks, types and resizes at random, for a while. The program may end by
itself with 0 and is started again; anything else is a fault.

If input has no effect, the traffic shows whether it reached the program. If it
did, that is a fault. If Sway never sent it, it is counted.

Ends with 76 if Sway itself crashed. Then check-random.sh starts both again.
Usage: monkey.py SECONDS SEED PROGRAM [ARGUMENT...]"""
import os
import random
import sys
import tempfile
import time

from sway import at_rest, Program, User, swaymsg, wait_until, window, windows
import traffic

seconds, seed = int(sys.argv[1]), int(sys.argv[2])
random.seed(seed)
user = User()
KEYS = ("Tab Return Escape space Left Right Up Down F10 BackSpace Delete 0 1 2 5 9 plus minus "
        "asterisk slash equal period KP_7 KP_Enter a f h q x").split()
end = time.monotonic() + seconds
starts = actions = checked = 0
scale = own_title = 0
is_down = False
program = None
never_sent = 0
wayland = "WAYLAND_DISPLAY" in os.environ
log = os.path.join(tempfile.mkdtemp(), "log")


def start():
    global starts, scale, own_title
    starts += 1
    scale, own_title = random.choice((1, 1, 2)), random.choice((0, 1))
    command = sys.argv[3:]
    if wayland:
        command = ["sh", "-c", 'WAYLAND_DEBUG=1 exec "$@" 2> "$0"', log, *command]
    started = Program(*command, TT_SCALE=str(scale), TT_OWN_TITLE=str(own_title))
    wait_until(lambda: windows() or started.process.poll() is not None, "a window", 20)
    return started


def button(down):
    """A real button cannot go down twice. Sway loses count then, holds on to
    the pointer, and seems to crash more often."""
    global is_down
    if down != is_down:
        user.do("down" if down else "up")
        is_down = down


def act(places):
    place = random.choice(places)
    x, y = place.x + random.randint(-15, place.width + 15), \
        place.y + random.randint(-15, place.height + 15)
    what = random.random()
    if what < 0.35:
        user.do(f"move {max(0, x)} {max(0, y)}")
    elif what < 0.55:
        button(True)
        button(False)
    elif what < 0.60:
        button(True)
    elif what < 0.65:
        button(False)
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
    if server_runs() or program is None:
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


def show_errors():
    """What the program itself said, without the traffic."""
    if wayland and os.path.exists(log):
        with open(log, errors="replace") as file:
            print("".join([line for line in file if not line.startswith("[")][-60:]))


def failed_with(code):
    show_errors()
    sys.exit(f"ended with {code}, seed {seed}, {actions} actions")


def draws():
    """Whether the program still answers to a new size."""
    since = os.path.getsize(log)
    swaymsg('[title="^Calculator$"]', "fullscreen", "disable")
    swaymsg('[title="^Calculator$"]', "floating", "enable")
    limit = time.monotonic() + 20
    width = 500
    while time.monotonic() < limit:
        width = 1100 - width
        swaymsg('[title="^Calculator$"]', "resize", "set", str(width), "600")
        time.sleep(0.5)
        if traffic.answers_after(log, since):
            return True
    return False


def file_menu():
    """Our own title bar and frame move everything. Wayland only."""
    shift = 1 if own_title and wayland else 0
    return (12 + 2 * shift) * scale, (10 + 30 * shift) * scale


def quit_with_mouse():
    """File, Quit. The window has to lie where the menu fits."""
    for command in (("fullscreen", "disable"), ("floating", "enable"),
                    ("move", "position", "200", "40")):
        swaymsg('[title="^Calculator$"]', *command)
    at_rest()
    place = window("Calculator")
    if place is None:
        return
    x, y = place.x + file_menu()[0], place.y + file_menu()[1]
    user.do(f"move {x + 1} {y}", f"move {x} {y}", "down", "up")
    at_rest()
    y += 40 * scale
    user.do(f"move {x + 1} {y}", f"move {x} {y}", "down", "up")


def still_listens():
    """The real proof: the program ends when it is told to, by turns with the
    keyboard and with the mouse. Escape closes what may be open."""
    global checked, never_sent, program
    swaymsg('[title="^Calculator$"]', "focus")
    button(False)
    user.do("key Escape", "key Escape", "key Escape")
    way = "mouse" if (checked + never_sent) % 2 else "keyboard"
    since = os.path.getsize(log) if wayland else 0
    if way == "mouse":
        quit_with_mouse()
    else:
        swaymsg('[title="^Calculator$"]', "focus")
        user.do("key q ctrl")
    limit = time.monotonic() + 10
    while program.process.poll() is None and time.monotonic() < limit:
        time.sleep(0.02)
    if program.process.poll() is not None:
        checked += 1
        return
    arrived = not wayland or (traffic.key_q_arrived(log, since) if way == "keyboard" else
                              traffic.quit_clicks_arrived(log, since, *file_menu()))
    # A program that hangs reads nothing, so nothing seems to arrive.
    if arrived or not draws():
        sys.exit(f"The {way} has no effect any more, seed {seed}, {actions} actions")
    never_sent += 1
    program.process.kill()
    program.process.wait()
    program = start()


def test():
    global program, actions
    program = start()
    last_check = time.monotonic()
    while time.monotonic() < end:
        if program.process.poll() is not None:
            if program.process.returncode != 0:
                failed_with(program.process.returncode)
            program = start()
        places = windows()
        if places:
            for _ in range(10):
                act(places)
                actions += 1
            bring_back()
        if time.monotonic() - last_check > 10 and program.process.poll() is None:
            still_listens()
            last_check = time.monotonic()
    if program.process.poll() is None:
        still_listens()
    if program.process.poll() not in (None, 0):
        failed_with(program.process.returncode)
    # Then too little would be proved.
    if never_sent > 3 and never_sent * 10 > checked:
        sys.exit(f"Sway did not send the input {never_sent} times, seed {seed}")


try:
    test()
except (SystemExit, ValueError, OSError, AttributeError):
    # Whatever went wrong: if Sway is gone, that is the reason. It may take a
    # moment to die.
    for _ in range(20):
        stop_if_server_crashed()
        time.sleep(0.1)
    raise
print(f"{actions} actions, {starts} starts, still listened {checked} times, "
      f"Sway did not send the input {never_sent} times, seed {seed}")
