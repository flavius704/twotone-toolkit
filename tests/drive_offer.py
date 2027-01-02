#!/usr/bin/env python3
"""A picture that is made only when another program wants it. Usage: drive_offer.py PROGRAM"""
import os
import shutil
import signal
import subprocess
import sys
import tempfile

from desktop import at_rest, MANAGER, Program, start, User, wait_focused, wait_until

if MANAGER == "sway":
    import sway

TAKERS = ("wl-copy", "wl-paste") if MANAGER == "sway" else ("xclip",)
if not all(map(shutil.which, TAKERS)):
    print("Not tested, because wl-clipboard or xclip is not installed")
    sys.exit(77)
FOREIGN = dict(os.environ)
if MANAGER == "sway":
    FOREIGN["WAYLAND_DISPLAY"] = os.environ["TEST_WAYLAND"]
IS_X = "WAYLAND_DISPLAY" not in os.environ
# Sway 1.11 loses the rest of what is large on its way from X to Wayland, see drive_text.py
MUCH = 30000 if IS_X and MANAGER == "sway" else 72000000
TAKE = ("wl-paste", "--type", "image/png") if MANAGER == "sway" else \
    ("xclip", "-selection", "clipboard", "-o", "-t", "image/png")
KINDS = ("wl-paste", "--list-types") if MANAGER == "sway" else \
    ("xclip", "-selection", "clipboard", "-o", "-t", "TARGETS")


def pattern(count):
    return (bytes(range(251)) * (count // 251 + 1))[:count]


class Offerer(Program):
    def __init__(self):
        self.process = start([sys.argv[1]], stdin=subprocess.PIPE)
        os.set_blocking(self.process.stdout.fileno(), False)
        self.output = ""


class Taker:
    """Another program that wants the picture."""
    def __init__(self):
        self.file = tempfile.TemporaryFile()
        self.process = start(TAKE, env=FOREIGN, stdout=self.file, stderr=subprocess.DEVNULL,
                             start_new_session=True)

    def leave(self):
        """With the helper that wl-paste has."""
        os.killpg(self.process.pid, signal.SIGKILL)

    def expect(self, wanted, seconds=10):
        wait_until(lambda: self.process.poll() is not None, "the end of who takes the picture",
                   seconds)
        self.file.seek(0)
        found = self.file.read()
        if found != wanted:
            sys.exit(f"{len(found)} bytes came and not {len(wanted)}, or others")


def kinds():
    return subprocess.run(KINDS, env=FOREIGN, capture_output=True, text=True, timeout=10).stdout


def will(way, count):
    """What comes when somebody asks."""
    program.process.stdin.write(f"{way} {count}\n")
    program.process.stdin.flush()
    program.expect("ready\n")


def memory():
    """The most that the program has had so far, in KiB, or None where nobody says so."""
    try:
        with open(f"/proc/{program.process.pid}/status") as file:
            return next((int(line.split()[1]) for line in file if line.startswith("VmHWM")), None)
    except OSError:
        return None


def ways():
    for way, count in (("quick", 1000), ("quick", 1), ("slow", 70), ("own", 5000)):
        will(way, count)
        Taker().expect(pattern(count))
        program.expect("wanted\n")
        if way != "own":
            program.expect("helper 0\n")
    # Nothing comes: the other program does not wait for ever.
    for way in ("quick", "ignore"):
        will(way, 0)
        Taker().expect(b"")
        program.expect("wanted\n")
    if IS_X: # under Wayland we have no part in it
        will("late", 1000)
        Taker().expect(pattern(1000), 20)
        program.expect("helper 0\n")


def much():
    """It goes from the helper to the other one, and never stays with us."""
    before = memory()
    will("quick", MUCH)
    Taker().expect(pattern(MUCH), 30)
    program.expect("helper 0\n")
    after = memory()
    if before is None or after is None:
        print("Not tested, because only Linux says it: how much memory it takes")
    elif after - before > 4000:
        sys.exit(f"{MUCH} bytes that only go through took {after - before} KiB")


def several():
    """Each gets its own. One that leaves in the middle ends only its own helper."""
    will("slow", 200)
    leaver = Taker()
    program.expect("wanted\n")
    stayer = Taker()
    program.expect("wanted\n")
    leaver.leave()
    program.expect("helper 1\n")
    stayer.expect(pattern(200))
    program.expect("helper 0\n")


def replaced():
    """The program hears once that it is over, but not when it offers another one itself."""
    def has_heard():
        return "over\n" in program.read()

    user.do("key F4")
    program.expect("twice 0\n")
    will("quick", 1000)
    Taker().expect(pattern(1000))
    program.expect("helper 0\n")
    assert not has_heard(), "its own new offer was told as the end"
    user.do("key F3")
    program.expect("copied 0\n")
    program.expect("over\n")
    user.do("key F2")
    program.expect("offered 0\n")
    wait_until(lambda: "image/png" in kinds(), "the picture after the name")
    how = ("wl-copy", "--foreground", "other") if MANAGER == "sway" else \
        ("xclip", "-selection", "clipboard", "-quiet")
    other = start(how, env=FOREIGN, stdin=subprocess.PIPE, stderr=subprocess.DEVNULL)
    other.stdin.write("other")
    other.stdin.close()
    program.expect("over\n")
    at_rest()
    assert not has_heard(), "the end was told twice"
    other.kill()


user = User() # first, so that the window meets a keyboard at once
program = Offerer()
wait_focused("Offer test")
at_rest()
user.do("key F2")
program.expect("offered 0\n")
wait_until(lambda: "image/png" in kinds(), "the picture among what is offered")
ways()
much()
several()
replaced()
program.process.stdin.close()
if program.end() != 0:
    sys.exit("the program failed")
