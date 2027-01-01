#!/usr/bin/env python3
"""Clicks, types and resizes at random, for a while. The program may end by
itself with 0 and is started again; anything else is a fault.

Input without effect is a fault, with two exceptions for the mouse. While Sway
asks for two sizes by turns, the window jumps and no click can hit. That is counted, and the
traffic is kept. And for programs that use X, Sway can lose a press, or not show a menu. That
counts only if the X server says so, and then the second try has to work.
Whether we showed the right pictures is checked all the time.

Ends with 76 if Sway itself crashed. Then check-random.sh starts both again.
Usage: monkey.py SECONDS SEED PROGRAM [ARGUMENT...]"""
import os
import random
import re
import shutil
import subprocess
import sys
import tempfile
import time

from desktop import at_rest, clock, processor_time, Program, Screen, User, wait_until, window, \
    windows
from sway import has_stuck_button, is_drawn_in_x, IS_XWAYLAND, menus_in_x, swaymsg
import traffic

seconds, seed = int(sys.argv[1]), int(sys.argv[2])
random.seed(seed)
user = User()
KEYS = ("Tab Return Escape space Left Right Up Down F10 BackSpace Delete 0 1 2 5 9 plus minus "
        "asterisk slash equal period KP_7 KP_Enter a f h q x").split()
CALCULATOR = '[title="^TwoTone Calculator"]'
# The window has to be named. When the user clicked beside it, Sway would take these commands
# for the whole workspace, put all windows into a group, and could not move them any more.
FOCUSED = "[con_id=__focused__]"
end = time.monotonic() + seconds
starts = actions = checked = 0
scale = own_title = 0
is_down = False
program = None
jumped = 0
silent = 0 # Sway kept the keyboard
lost = 0 # Sway lost a click, or did not show a menu
wayland = "WAYLAND_DISPLAY" in os.environ
work = tempfile.mkdtemp(dir=os.environ.get("KEEP_LOGS"))
log = os.path.join(work, "log")


def check_pictures():
    wrong = traffic.answered_with_old_picture(log) if starts and wayland else 0
    if wrong:
        sys.exit(f"Agreed to a size and showed another {wrong} times, seed {seed}, "
                 f"{actions} actions, see {log}")


def start():
    global starts, scale, own_title
    check_pictures()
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
        swaymsg(FOCUSED, "resize", "set", str(random.randint(1, 1200)), str(random.randint(1, 780)))
    elif what < 0.985:
        swaymsg(FOCUSED, "floating", "toggle")
    else:
        swaymsg(FOCUSED, "fullscreen", "toggle")


def server_runs():
    """A crashed one is not collected yet, so it still has a number."""
    state = subprocess.run(["ps", "-o", "stat=", "-p", os.environ["TEST_SERVER"]],
                           capture_output=True, text=True).stdout.strip()
    return state != "" and state[0] not in "ZX"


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
        named = f'[title="^{re.escape(place.title)}$"]' # Sway reads it as a pattern
        middle = place.x + place.width // 2, place.y + place.height // 2
        if not (0 <= middle[0] < 1280 and 0 <= middle[1] < 800 and place.width >= 150):
            for command in (("fullscreen", "disable"), ("floating", "enable"),
                            ("resize", "set", "400", "500"), ("move", "position", "300", "100")):
                swaymsg(named, *command)
        if not any(each.focused for each in windows()):
            swaymsg(named, "focus")


def show_errors():
    """What the program itself said, without the traffic."""
    if wayland and os.path.exists(log):
        with open(log, errors="replace") as file:
            print("".join([line for line in file if not line.startswith("[")][-60:]))


def failed_with(code):
    show_errors()
    sys.exit(f"ended with {code}, seed {seed}, {actions} actions")


def file_menu():
    """Our own title bar and frame move everything. Wayland only."""
    shift = 1 if own_title and wayland else 0
    return (12 + 2 * shift) * scale, (10 + 30 * shift) * scale


def wait_for_program():
    """Until it has drawn everything and sleeps. A person does not click on a menu
    that is not on the screen yet. With the sanitizers that can take long."""
    limit = clock() + 20
    last, since = None, clock()
    while clock() < limit and clock() - since < 0.3: # waiting for a processor is not sleeping
        now = processor_time(program.process.pid)
        if now is None:
            return
        if now != last:
            last, since = now, clock()
        time.sleep(0.02)


def has_unseen_menu(known, before):
    """Whether X has a new menu with a picture in it, but its place on the screen looks as it did
    before."""
    # First X, then the screen: a menu that we draw only now is not Sway's fault.
    drawn = [place for number, place in menus_in_x().items()
             if number not in known and is_drawn_in_x(number)]
    after = Screen()
    return any(before.part(*place) == after.part(*place) for place in drawn)


def what_x_says():
    """About a failure. The picture of the screen is kept beside the log."""
    if not IS_XWAYLAND:
        return None
    Screen().save(os.path.join(work, "screen.ppm"))
    menus = [(place, "drawn" if is_drawn_in_x(number) else "not drawn")
             for number, place in menus_in_x().items()]
    return f"In X the button is {'held' if has_stuck_button() else 'up'}, menus: {menus}"


def quit_with_mouse():
    """File, Quit. The window has to lie where the menu fits, and must not be so small that
    File is cut off. Returns what Sway lost of it, or None."""
    for command in (("fullscreen", "disable"), ("floating", "enable"),
                    ("move", "position", "200", "40")):
        swaymsg(CALCULATOR, *command)
    wait_for_program()
    place = window("TwoTone Calculator (Sampler)")
    if place and (place.width < 150 or place.height < file_menu()[1] + 10 * scale):
        swaymsg(CALCULATOR, "resize", "set", "400", "500")
        swaymsg(CALCULATOR, "move", "position", "200", "40")
        wait_for_program()
    at_rest()
    place = window("TwoTone Calculator (Sampler)")
    if place is None:
        return None
    if (place.x, place.y) != (200, 40):
        sys.exit(f"Sway did not move the window, seed {seed}, {actions} actions: {place}")
    x, y = place.x + file_menu()[0], place.y + file_menu()[1]
    has_lost = "X took the button for held" if has_stuck_button() else None
    known, before = (menus_in_x(), Screen()) if IS_XWAYLAND else (None, None)
    user.do(f"move {x + 1} {y}", f"move {x} {y}", "down", "up")
    wait_for_program()
    if IS_XWAYLAND and not has_lost and has_unseen_menu(known, before):
        has_lost = "Sway did not show the menu"
    y += 40 * scale
    user.do(f"move {x + 1} {y}", f"move {x} {y}", "down", "up")
    return has_lost


def has_ended():
    limit = time.monotonic() + 10
    while program.process.poll() is None and time.monotonic() < limit:
        time.sleep(0.02)
    return program.process.poll() is not None


def still_listens():
    """The real proof: the program ends when it is told to, by turns with the
    keyboard and with the mouse. Escape closes what may be open."""
    global checked, jumped, silent, lost, program
    swaymsg(CALCULATOR, "focus")
    button(False)
    # What the last keys have started may open a window later than Escape comes.
    wait_for_program()
    user.do("key Escape", "key Escape", "key Escape")
    way = "mouse" if (checked + jumped + silent + lost) % 2 else "keyboard"
    since = os.path.getsize(log) if wayland else 0
    has_lost = None
    if way == "mouse":
        has_lost = quit_with_mouse()
    else:
        swaymsg(CALCULATOR, "focus")
        user.do("key q ctrl")
    if has_ended():
        checked += 1
        return
    if has_lost:
        user.do("key Escape")
        quit_with_mouse()
        if has_ended():
            lost += 1
            print(f"A click was lost after {actions} actions: {has_lost}. Once more", flush=True)
            return
    # When one menu follows another at once, Sway can take the keyboard away and never give it
    # back, although it calls the window active. Then the mouse has to do it.
    if way == "keyboard" and wayland and not traffic.has_keyboard(log):
        shutil.copy(log, f"{log}-silent-{silent + 1}")
        if traffic.left_menu_open(log):
            sys.exit(f"A menu stayed open without the keyboard, seed {seed}, see {log}")
        quit_with_mouse()
        if has_ended():
            silent += 1
            return
    if way != "mouse" or not wayland or not traffic.two_sizes_by_turns(log, since):
        # First of all, this: if Sway is gone by now, asking X raises something else.
        print(f"The {way} has no effect any more, seed {seed}, {actions} actions, see {log}",
              flush=True)
        sys.exit(what_x_says() or 1)
    jumped += 1
    shutil.copy(log, f"{log}-jumped-{jumped}")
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
    check_pictures()
    # Then too little would be proved.
    if jumped > 3 and jumped * 10 > checked:
        sys.exit(f"The window jumped {jumped} times, seed {seed}")
    if silent > 1 and silent * 20 > checked:
        sys.exit(f"Sway kept the keyboard {silent} times, seed {seed}, see {work}")
    if lost > 1 and lost * 200 > checked:
        sys.exit(f"Sway lost {lost} clicks, seed {seed}")


try:
    test()
except (SystemExit, ValueError, OSError, AttributeError, subprocess.SubprocessError):
    # Whatever went wrong: if Sway is gone, that is the reason. It may take a
    # moment to die.
    for _ in range(20):
        stop_if_server_crashed()
        time.sleep(0.1)
    raise
print(f"{actions} actions, {starts} starts, still listened {checked} times, "
      f"the window jumped {jumped} times, Sway kept the keyboard {silent} times "
      f"and lost {lost} clicks, seed {seed}")
if jumped or silent:
    print(f"See {work}")
else:
    shutil.rmtree(work)
