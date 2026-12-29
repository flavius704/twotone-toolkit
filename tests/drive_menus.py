#!/usr/bin/env python3
"""A user who does not wait: opens menus, goes to another window and comes back, also while
the program is stuck. After each round, F10 or a click on File must show the menu on the
screen, and Escape must close it.

Sway can leave the keyboard with the old window, when the user goes to another one by a
command while a menu is open: it closes the menu, says that the new window is the active one,
and tells neither of them about the keyboard. No program can help that. So the traffic says
who has the keyboard, and in that case the user goes away and comes back once more.
Usage: drive_menus.py CALCULATOR SEED ROUNDS [FOLDER_FOR_WHAT_FAILED]"""
import json
import os
import random
import shutil
import signal
import subprocess
import sys
import tempfile
import time

import traffic
from sway import Program, Screen, User, clock, swaymsg, windows

HERE, THERE = (200, 100), (800, 100) # our window and the other one
FILE, HELP, FREE = (230, 111), (270, 111), (420, 111) # in ours: two menus, and the bar
command, seed, rounds = sys.argv[1], int(sys.argv[2]), int(sys.argv[3])
kept = sys.argv[4] if len(sys.argv) > 4 else None
choice = random.Random(seed)
work = tempfile.TemporaryDirectory()
user = User()
done = [] # what happened in this round, with the time


def note(what):
    done.append(f"{time.monotonic():.3f} {what}")


def do(*lines):
    for line in lines:
        note(line)
        user.do(line)


def below_the_bar(window=HERE):
    """The part of the screen that the menu File covers."""
    place = f"{window[0] + 4},{window[1] + 28} 120x60"
    env = dict(os.environ, WAYLAND_DISPLAY=os.environ["TEST_WAYLAND"])
    return subprocess.run(["grim", "-t", "ppm", "-g", place, "-"], env=env,
                          capture_output=True, check=True).stdout


def comes(condition, seconds=5):
    end = clock() + seconds
    while clock() < end:
        if condition():
            return True
        time.sleep(0.01)
    return False


class Both:
    """The Calculator and another window, in their places."""

    def __init__(self):
        self.wait(0)
        self.logs = os.path.join(work.name, "ours"), os.path.join(work.name, "other")
        self.spot, self.at, self.holds, self.read_to = 200, None, False, 0
        self.other = self.start(self.logs[1])
        self.wait(1)
        swaymsg("move", "position", *map(str, THERE))
        self.ours = self.start(self.logs[0])
        self.wait(2)
        swaymsg("move", "position", *map(str, HERE))
        do("move 211 200")
        self.focus()
        time.sleep(0.3)
        self.rest = below_the_bar()

    @staticmethod
    def start(log):
        return Program("sh", "-c", 'WAYLAND_DEBUG=1 exec "$@" 2> "$0"', log, command,
                       TT_SCALE="1")

    def wait(self, count):
        if not comes(lambda: len(windows()) == count):
            sys.exit(f"Not {count} windows, but {windows()}")
        time.sleep(0.3)

    def focus(self, title=None):
        place = THERE if title == "other" else HERE
        note(f"focus {title or 'ours'}")
        number = next(each for each in self.numbers() if each[1] == place[0])[0]
        swaymsg(f"[con_id={number}]", "focus")

    @staticmethod
    def numbers():
        found = []

        def walk(node):
            if node.get("shell") and node.get("type") in ("con", "floating_con"):
                found.append((node["id"], node["rect"]["x"]))
            for child in node.get("nodes", []) + node.get("floating_nodes", []):
                walk(child)

        walk(json.loads(swaymsg("-t", "get_tree")))
        return found

    def has_keyboard(self):
        """Has Sway given it to us? In X, the program does not say. A program that is slow has
        not read everything yet: so the pointer goes to another spot, until it knows of it."""
        if "WAYLAND_DISPLAY" not in os.environ:
            return True
        self.spot = 200 + (self.spot + 1) % 50
        do(f"move 212 {self.spot}")
        return comes(lambda: self.at_spot(), 3) and self.holds

    def at_spot(self):
        with open(self.logs[0], errors="replace") as file:
            file.seek(self.read_to)
            text = file.read()
        end = text.rfind("\n") + 1
        self.read_to += len(text[:end].encode())
        for line in text[:end].splitlines():
            if "wl_keyboard#" in line and (".enter(" in line or ".leave(" in line):
                self.holds = ".enter(" in line
            elif "wl_pointer#" in line and (".motion(" in line or ".enter(" in line):
                self.at = line.rstrip(")").split(", ")[-1]
        return self.at == f"{self.spot - HERE[1]}.00000000"

    def signal(self, number):
        note(signal.Signals(number).name)
        os.kill(self.ours.process.pid, number)

    def end(self):
        for program in (self.ours, self.other):
            program.process.kill()
            program.process.wait()


def without_keyboard(both):
    """An open menu takes all the keys. So it has to go when the user does."""
    empty = below_the_bar(THERE)
    do("key F10")
    if not comes(lambda: below_the_bar() != both.rest):
        return "no menu at all"
    both.focus("other")
    if not comes(lambda: below_the_bar() == both.rest):
        return "the menu stayed open without the keyboard"
    both.focus()
    both.focus("other")
    both.focus()
    time.sleep(0.2)
    both.signal(signal.SIGSTOP)
    do("key F10")
    both.focus("other")
    both.signal(signal.SIGCONT)
    time.sleep(0.4)
    do("key F10")
    if not comes(lambda: below_the_bar(THERE) != empty):
        return "a menu that opened too late took the key of the other window"
    do("key Escape")
    return None


def one_step(both):
    kind = choice.randrange(12)
    if kind < 3:
        do("key F10")
    elif kind < 4:
        do("key Escape")
    elif kind < 5:
        do(choice.choice(("key Left", "key Right")))
    elif kind < 7:
        x, y = choice.choice((FILE, HELP, FREE))
        do(f"move {x} {y}", "down", "up")
    elif kind < 8:
        do(f"move {THERE[0] + 220} {THERE[1] + 11}", "down", "up")
    elif kind < 10:
        both.focus(choice.choice(("other", None)))
    elif kind < 11:
        both.signal(signal.SIGSTOP)
    else:
        both.signal(signal.SIGCONT)
    if choice.randrange(2):
        time.sleep(choice.random() * 0.08)


def one_round(both):
    """What went wrong, or None."""
    for _ in range(choice.randrange(1, 9)):
        one_step(both)
    both.signal(signal.SIGCONT)
    # The user comes back and closes what is open.
    do("move 211 200")
    both.focus()
    for again in range(3):
        if both.has_keyboard():
            break
        if not comes(lambda: not traffic.left_menu_open(both.logs[0])):
            return "a menu stayed open without the keyboard"
        if again == 2:
            return "the keyboard did not come back"
        note("Sway left the keyboard with the other window")
        stuck[0] += 1
        both.focus("other")
        time.sleep(0.05)
        both.focus()
    time.sleep(choice.choice((0, 0.02, 0.1)))
    do("key Escape")
    if not comes(lambda: below_the_bar() == both.rest):
        return "a menu did not close"
    if choice.randrange(3):
        do("key F10")
    else:
        do("move {} {}".format(*FILE), "down", "up")
    if not comes(lambda: below_the_bar() != both.rest):
        return "the menu did not appear"
    do("key Escape", "move 211 200")
    if not comes(lambda: below_the_bar() == both.rest):
        return "the menu did not close"
    return None


def keep(both, number, what):
    note(f"FAILED: {what}")
    text = f"{what}\nseed {seed}, round {number}\n" + "\n".join(done) + "\n" + \
           "\n".join(map(str, windows())) + "\n"
    print(text, flush=True)
    if kept is None:
        return
    folder = os.path.join(kept, f"{seed}-{number}")
    os.makedirs(folder, exist_ok=True)
    with open(os.path.join(folder, "events"), "w") as file:
        file.write(text)
    with open(os.path.join(folder, "status"), "w") as file:
        subprocess.run(["ps", "-l", "-p", str(both.ours.process.pid)], stdout=file)
    Screen().save(os.path.join(folder, "screen.ppm"))
    for log in both.logs:
        shutil.copy(log, folder)


failed = 0
stuck = [0]
both = Both()
what = without_keyboard(both)
if what is not None:
    keep(both, "first", what)
    sys.exit(1)
for number in range(rounds):
    done.clear()
    what = one_round(both)
    if what is not None:
        failed += 1
        keep(both, number, what)
        both.end()
        both.wait(0)
        both = Both()
print(f"{rounds} rounds, {failed} failed, seed {seed}; Sway left the keyboard with the other "
      f"window {stuck[0]} times")
sys.exit(failed != 0)
