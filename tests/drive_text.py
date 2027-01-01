#!/usr/bin/env python3
"""Types into text fields, with several keyboards, and copies to and from other
programs. Usage: drive_text.py PROGRAM"""
import fcntl
import json
import os
import re
import shutil
import signal
import struct
import subprocess
import sys
import tempfile
import threading
import time
import zlib

from desktop import at_rest, clock, focus, MANAGER, start, User, wait_until, window

if MANAGER == "sway":
    import sway

installed = subprocess.run(["locale", "-a"], capture_output=True,
                           text=True).stdout.lower().replace("-", "")
LANGUAGE = next((name for name in ("lt_LT.UTF-8", "en_US.UTF-8", "C.UTF-8")
                 if name.lower().replace("-", "") in installed), "C")
FOREIGN = dict(os.environ)
if MANAGER == "sway":
    FOREIGN["WAYLAND_DISPLAY"] = os.environ["TEST_WAYLAND"]


class Text:
    def __init__(self, path, title="Text test"):
        self.process = start([path, title], stdin=subprocess.PIPE,
                             env=dict(os.environ, LC_ALL=LANGUAGE))
        wait_until(lambda: window(title) and window(title).focused, "the window")
        at_rest()

    def ask(self, command="say"):
        self.process.stdin.write(command + "\n")
        self.process.stdin.flush()
        words = self.process.stdout.readline().split(" ")
        found = {}
        while len(words) > 3:
            found[words[0]] = (int(words[1]), bytes.fromhex(words[2]).decode())
            words = words[3:]
        if len(found) != 3:
            sys.exit("the program has ended")
        self.keys = int(words[1])
        return found

    def text(self, item="field"):
        return self.ask()[item][1]

    def expect(self, wanted, what, item="field", seconds=5):
        end = clock() + seconds
        while (found := self.text(item)) != wanted:
            if clock() > end:
                sys.exit(f"{what}: {found!r} and not {wanted!r}")
            time.sleep(0.02)

    def empty(self):
        self.ask("empty")


def keyboard(**layout):
    """Xwayland loses the first keys of a new keyboard. So we begin when one arrives."""
    user = User(**layout)

    def arrives():
        user.do("key KP_0")
        time.sleep(0.05)
        return program.text() != ""

    wait_until(arrives, "the new keyboard")
    time.sleep(0.2)
    program.empty()
    return user


def other_program(selected, *arguments):
    """The command of a program that uses the clipboard, or what is selected."""
    if MANAGER == "sway":
        return [*arguments, *["--primary"] * selected]
    return ["xclip", "-selection", "primary" if selected else "clipboard", *arguments]


# How the other program takes what is on the clipboard.
TAKE = ("wl-paste", "--no-newline") if MANAGER == "sway" else ("-o", "-t", "UTF8_STRING")
KINDS = ("wl-paste", "--list-types") if MANAGER == "sway" else ("-o", "-t", "TARGETS")


def taken(selected, how=TAKE, seconds=10):
    return subprocess.run(other_program(selected, *how), env=FOREIGN, capture_output=True,
                          timeout=seconds).stdout


def copied(selected=False):
    return taken(selected).decode()


def taken_now(selected, how=TAKE):
    """The same, or None: our program may be stopped and still have the clipboard. Who asks it
    then gets no answer, also not when another program copies later, and has to ask again."""
    try:
        return taken(selected, how, 1)
    except subprocess.TimeoutExpired:
        return None


def paste_into(selected, data, env=FOREIGN):
    """Another program copies this. That it has started is not enough: until it has copied, the
    clipboard still has what was there before."""
    is_large = len(data) > 100000
    if is_large: # It is not read only to compare it. So nothing may be there before.
        paste_into(selected, b"short").kill()
        wait_until(lambda: taken_now(selected, KINDS) == b"", "an empty clipboard")
    how = ("wl-copy", "--foreground", "--type", "text/plain;charset=utf-8") \
        if MANAGER == "sway" else ("-quiet", "-t", "UTF8_STRING")
    process = start(other_program(selected, *how), stdin=subprocess.PIPE,
                    stderr=subprocess.DEVNULL, env=env)
    try:
        process.stdin.buffer.write(data)
        process.stdin.close()
    except BrokenPipeError:
        pass
    if is_large:
        wait_until(lambda: re.search(b"text/plain|UTF8_STRING", taken_now(selected, KINDS) or b""),
                   "the other program")
    else:
        wait_until(lambda: taken_now(selected) == data, "the text of the other program")
    if MANAGER == "sway" and sway.IS_XWAYLAND:
        wait_until(lambda: sway.gives_to_x("PRIMARY" if selected else "CLIPBOARD"),
                   "Xwayland to hear of it")
    return process


def all_at_once(text):
    """Many programs want our short text while we are busy for a moment. Each of them gets it."""
    with tempfile.TemporaryDirectory() as folder:
        files = [open(os.path.join(folder, str(i)), "w+b") for i in range(20)]
        os.kill(program.process.pid, signal.SIGSTOP)
        taken = [start(other_program(False, *TAKE), env=FOREIGN, stdout=file) for file in files]
        time.sleep(0.7) # nobody says when they all have asked
        os.kill(program.process.pid, signal.SIGCONT)
        wait_until(lambda: all([one.poll() is not None for one in taken]), "twenty programs", 10)
        for file in files:
            file.seek(0)
            if file.read() != text:
                sys.exit("one of twenty programs did not get our text")
            file.close()


def ours(source):
    """What we copied is on the clipboard: then the program that had it before ends."""
    wait_until(lambda: source.poll() is not None, "our text on the clipboard")


def typing():
    lithuanian = keyboard(XKB_DEFAULT_LAYOUT="lt")
    lithuanian.do(*("key " + name for name in ("aogonek", "ccaron", "eogonek", "eabovedot",
                                               "iogonek", "scaron", "uogonek", "umacron",
                                               "zcaron", "Scaron")))
    program.expect("ąčęėįšųūžŠ", "a Lithuanian keyboard")
    lithuanian.do("key BackSpace", "key Home", "key Delete")
    program.expect("čęėįšųūž", "whole letters are deleted")
    program.empty()

    dead = keyboard(XKB_DEFAULT_LAYOUT="cz")
    dead.do("key dead_caron", "key c", "key dead_caron", "key S", "key a")
    program.expect("čŠa", "dead keys")
    program.empty()
    # Escape and the function keys may stop a machine, so they are never a part of a letter.
    dead.do("key dead_caron", "key Escape", "key dead_caron", "key F5", "key dead_caron", "key c")
    program.expect("č", "a dead key before another key")
    if program.keys != 2:
        sys.exit(f"Escape and F5 after a dead key: {program.keys} keys and not 2")
    program.empty()
    # Half a letter does not wait in the next field.
    x, y = window("Text test")[1:3]
    dead.do("key dead_caron", f"move {x + 60} {y + 100}", "down", "up", "key c")
    program.expect("c", "a dead key and a click elsewhere", "area")
    program.expect("", "a dead key and a click elsewhere")
    dead.do("key Tab shift")
    program.empty()

    compose = keyboard(XKB_DEFAULT_LAYOUT="us", XKB_DEFAULT_OPTIONS="compose:ralt")
    compose.do("key Multi_key", "key less", "key c", "key Multi_key", "key s", "key s", "key x")
    program.expect("čßx", "the compose key")
    program.empty()
    return compose


def repeating(user):
    user.do("key x", "keydown a")
    time.sleep(1.2)
    user.do("keyup a")

    def has_ended(): # one can still be on its way
        before = program.text()
        time.sleep(0.3)
        return program.text() == before

    wait_until(has_ended, "the end of a key that was let go")
    text = program.text()
    if not (5 <= len(text) <= 60 and text == "x" + "a" * (len(text) - 1)):
        sys.exit(f"a key that was held for 1.2 seconds: {text!r}")
    program.empty()


def uninvited():
    """The program copies something before the user has pressed anything, which Sway refuses. The
    user can still paste what another program copies then."""
    program.ask("copy")
    if "WAYLAND_DISPLAY" in os.environ and copied() == "uninvited":
        print("Not tested, because this desktop takes it: a copy that is refused")
    return paste_into(False, b"invited")


def after_uninvited(user, source):
    user.do("key v ctrl")
    program.expect("invited", "what another program has copied after ours was refused")
    source.kill()
    program.empty()


def pastes(user):
    program.empty()
    user.do("key v ctrl")
    wait_until(lambda: program.text() != "", "anything that is pasted")
    return program.text()


def too_late(user):
    """What we copy is refused, and the other text was there before. We cannot know that at once,
    but very soon."""
    if "WAYLAND_DISPLAY" in os.environ:
        source = paste_into(False, b"first")
        program.ask("copy")
        if copied() == "first":
            wait_until(lambda: pastes(user) == "first", "the text that was there before ours")
        else:
            print("Not tested, because this desktop takes it: a copy that comes too late")
        source.kill()
        program.empty()
    # The user copies here while we are busy, and then in another program.
    user.do("key m", "key a ctrl")
    program.expect("m", "a letter")
    os.kill(program.process.pid, signal.SIGSTOP)
    user.do("key c ctrl")
    # X counts in milliseconds, and some systems start a program in less than one. Then nobody
    # could say who was the last. No person is that fast.
    time.sleep(0.02)
    source = paste_into(False, b"second")
    os.kill(program.process.pid, signal.SIGCONT)
    wait_until(lambda: pastes(user) == "second", "the text that was copied last")
    assert copied() == "second"
    source.kill()
    program.empty()


def both_busy(user):
    """The user copies in a second program and then here, and both do it only later. When we copy,
    we have not read yet that the other one has: the last one still wins."""
    other = Text(sys.argv[1], "Another text")
    user.do("key z", "key a ctrl")
    wait_until(lambda: other.text() == "z", "a letter in a second program")
    os.kill(other.process.pid, signal.SIGSTOP)
    user.do("key c ctrl")
    focus(window("Text test"))
    wait_until(lambda: window("Text test").focused, "the keyboard to come back")
    user.do("key n", "key a ctrl")
    program.expect("n", "a letter")
    os.kill(program.process.pid, signal.SIGSTOP)
    user.do("key c ctrl")
    os.kill(other.process.pid, signal.SIGCONT)
    wait_until(lambda: taken_now(False) == b"z", "the letter of the second program")
    os.kill(program.process.pid, signal.SIGCONT)
    wait_until(lambda: copied() == "n", "our letter, which was copied last")
    user.do("key End", "key v ctrl")
    program.expect("nn", "our own letter")
    assert copied() == "n", "our letter is lost"
    other.process.stdin.close()
    other.process.wait(10)
    program.empty()


def copying(user):
    user.do("key a", "key b", "key Multi_key", "key less", "key c", "key a ctrl", "key c ctrl")
    wait_until(lambda: copied() == "abč", "our text in another program")
    user.do("key Home", "key Right shift")
    wait_until(lambda: copied(True) == "a", "our selection in another program")
    all_at_once("abč".encode())
    assert copied() == "abč"
    program.empty()

    source = paste_into(False, "iš kitur\r\nir\0 dar\x1b".encode() + b"\xff.")
    user.do("key v ctrl")
    program.expect("iš kitur ir dar?.", "text of another program")
    source.kill()
    program.empty()
    source = paste_into(True, "vidurinis".encode())
    x, y = window("Text test")[1:3]
    user.do(f"move {x + 60} {y + 40}", "middle")
    program.expect("vidurinis", "the middle button")
    source.kill()
    program.empty()


def outputs():
    return {output["name"] for output in json.loads(sway.swaymsg("-t", "get_outputs"))}


def elsewhere(user):
    """What we copied is still ours when the user comes back from another window."""
    user.do("key m", "key a ctrl", "key c ctrl")
    wait_until(lambda: copied() == "m", "a letter in another program")
    if "WAYLAND_DISPLAY" in os.environ:
        # As if somebody had plugged in a monitor.
        before = outputs()
        sway.swaymsg("create_output")
        wait_until(lambda: outputs() - before, "a second monitor")
    other = Text(sys.argv[1], "Another text")
    user.do("key v ctrl")
    wait_until(lambda: other.text() == "m", "the letter in a second program")
    other.process.stdin.close()
    other.process.wait(10)
    wait_until(lambda: window("Text test").focused, "the keyboard to come back")
    at_rest()
    assert copied() == "m", "our text is lost"
    user.do("key End", "key v ctrl")
    program.expect("mm", "our own text, after another window")
    program.empty()
    if "WAYLAND_DISPLAY" in os.environ:
        sway.swaymsg("output", *(outputs() - before), "unplug")
        wait_until(lambda: outputs() == before, "the end of the second monitor")
        wait_until(lambda: window("Text test").focused, "the keyboard")
        at_rest()


def rows_of(png):
    """What is in a PNG file: width, height, bits, kind of colours, and the rows."""
    if png[:8] != b"\x89PNG\r\n\x1a\n":
        sys.exit(f"this is no PNG file: {png[:20]!r}")
    at = 8
    packed = b""
    while at < len(png):
        length, name = struct.unpack(">I4s", png[at:at + 8])
        data = png[at + 8:at + 8 + length]
        if struct.unpack(">I", png[at + 8 + length:at + 12 + length])[0] != zlib.crc32(name + data):
            sys.exit(f"the sum of {name} is wrong")
        if name == b"IHDR":
            header = struct.unpack(">IIBB", data[:10])
        packed += data if name == b"IDAT" else b""
        at += 12 + length
    return *header, zlib.decompress(packed)


def taken_picture():
    how = ("wl-paste", "--type", "image/png") if MANAGER == "sway" else ("-o", "-t", "image/png")
    return subprocess.run(other_program(False, *how), env=FOREIGN, capture_output=True,
                          timeout=20).stdout


def pictures(user):
    """The program copies a name and pictures, when the user presses a key."""
    program.ask("name")
    user.do("key F2")
    wait_until(lambda: copied() == "a name č.png", "a name in another program")
    program.ask("picture 1 10 3")
    user.do("key F2")
    # Every third dot is black, and that is 0 there. After the tenth one nothing counts.
    wanted = (10, 3, 1, 0, bytes((0, 0b01101101, 0b10000000, 0, 0b11011011, 0b01000000,
                                  0, 0b10110110, 0b11000000)))
    wait_until(lambda: taken_picture()[:4] == b"\x89PNG", "a picture in another program")
    if rows_of(taken_picture()) != wanted:
        sys.exit(f"the small picture: {rows_of(taken_picture())}")
    # Sway loses the rest of what is large on its way from X, see much().
    through_sway = MANAGER == "sway" and "WAYLAND_DISPLAY" not in os.environ
    width, height = (100, 50) if through_sway else (1500, 1000)
    program.ask(f"picture 2 {width} {height}")
    user.do("key F2")
    wanted = b"".join(b"\0" + b"".join(i.to_bytes(3, "big")
                                       for i in range(y * width, (y + 1) * width))
                      for y in range(height))
    wait_until(lambda: rows_of(taken_picture()) == (width, height, 8, 2, wanted),
               "a large picture in another program", 20)
    # A field takes none.
    user.do("key x", "key v ctrl", "key y")
    program.expect("xy", "a picture is no text")
    program.empty()


def passwords(user):
    source = paste_into(False, b"before")
    user.do("key Tab shift", "key s", "key e", "key c", "key a ctrl", "key c ctrl", "key x ctrl")
    program.expect("sec", "a password", "password")
    time.sleep(0.3)
    assert copied() == "before", "a password was copied"
    source.kill()
    user.do("key Tab")
    program.empty()


def alive(limit, what):
    """The program answers all the time."""
    asked = clock()
    found = program.ask()
    took = clock() - asked
    if took > limit:
        sys.exit(f"{what}: no answer for {took:.2f} s")
    return found


def patience(whole):
    """How long the program may be silent with so much text. A Raspberry Pi 2 needs 1.5 s only for
    copying it and counting its lines once, a usual computer a tenth of that."""
    start = clock()
    bytearray(whole).count(b"\n")
    return max(1.5, 3 * (clock() - start))


def much(user):
    """100 MB on the clipboard. The area takes them all, and gives them to others."""
    whole = b"0123456789 abcdefghi\n" * 5000000
    limit = patience(whole)
    source = paste_into(False, whole)
    user.do("key Tab", "key v ctrl")
    end = clock() + 25
    while (found := alive(limit, "a large text"))["area"][0] == 0:
        if clock() > end:
            sys.exit("the large text never came")
        time.sleep(0.02)
    if found["area"][0] != len(whole):
        sys.exit(f"of the large text came {found['area'][0]} bytes")
    user.do("key End ctrl", "key x")
    alive(limit, "typing in a large text")
    user.do("key a ctrl", "key c ctrl")
    alive(limit, "copying a large text")
    ours(source)
    taken = subprocess.Popen(other_program(False, *TAKE), env=FOREIGN, stdout=subprocess.PIPE)
    read = []
    thread = threading.Thread(target=lambda: read.append(taken.stdout.read()))
    thread.start()
    while thread.is_alive():
        alive(limit, "giving a large text away")
        if clock() > end + 25:
            sys.exit("the large text never went")
        time.sleep(0.02)
    through_sway = MANAGER == "sway" and "WAYLAND_DISPLAY" not in os.environ
    # Sway 1.11 loses the rest of a text of some MB on its way from X to Wayland, whichever
    # program it comes from: xclip's, too.
    if read[0] != whole + b"x" and not through_sway:
        sys.exit(f"of our large text went {len(read[0])} bytes")
    user.do("key Tab shift")
    program.empty()


def many(whole, slow):
    """Eight slow programs take our text at the same moment, as many as we serve at once. They
    share one turn: our windows do not wait eight times as long."""
    with tempfile.TemporaryDirectory() as folder:
        files = [open(os.path.join(folder, str(i)), "w+b") for i in range(8)]
        taken = [start(other_program(False, *TAKE), env=slow, stdout=file) for file in files]
        times = []
        end = clock() + 20
        while any([one.poll() is None for one in taken]):
            asked = clock()
            program.ask()
            times.append(clock() - asked)
            if clock() > end:
                sys.exit("eight slow programs did not get our text")
        for file in files:
            file.seek(0)
            if file.read() != whole:
                sys.exit("one of eight slow programs did not get the whole text")
            file.close()
    usual = sorted(times)[len(times) // 2]
    if usual > 0.04:
        sys.exit(f"with eight slow programs an answer takes {usual * 1000:.0f} ms")


def slowly(user):
    """The other program is a little late with every small part. We go on as soon as it does, and
    not only with the next picture: that would take ten times as long."""
    whole = b"0123456789 abcdefghi\n" * 500000
    with tempfile.TemporaryDirectory() as folder:
        used = os.path.join(folder, "used")
        os.symlink(os.path.join(os.path.dirname(os.path.abspath(__file__)), "slow_cat.py"),
                   os.path.join(folder, "cat"))
        slow = dict(FOREIGN, PATH=folder + os.pathsep + os.environ["PATH"], SLOW_CAT=used)
        source = paste_into(False, whole, env=slow)
        user.do("key Tab", "key v ctrl")
        wait_until(lambda: program.ask()["area"][0] == len(whole), "a text from a slow program", 4)
        user.do("key End ctrl", "key x", "key a ctrl", "key c ctrl")
        ours(source)
        with open(os.path.join(folder, "taken"), "w+b") as file:
            taken = start(other_program(False, *TAKE), env=slow, stdout=file)
            wait_until(lambda: program.ask() and taken.poll() is not None,
                       "a text to a slow program", 4)
            file.seek(0)
            if file.read() != whole + b"x":
                sys.exit("a slow program did not get the whole text")
        # Once for what we copied, once for what we pasted, once for what we gave away.
        if not os.path.exists(used) or os.path.getsize(used) != 3:
            print("Not tested, because wl-clipboard does not use cat: slow programs")
        many(whole + b"x", slow)
    user.do("key Tab shift")
    program.empty()


def too_long(user):
    """A field has no room for this. It takes nothing, and says so."""
    source = paste_into(False, b"a" * 50000)
    user.do("key x", "key v ctrl")
    wait_until(lambda: window("Message") and window("Message").focused, "the message")
    program.expect("x", "a text that is too long", seconds=0)
    at_rest()
    user.do("key Escape")
    wait_until(lambda: not window("Message") and window("Text test").focused, "the end of it")
    user.do("key y")
    program.expect("xy", "typing after a text that is too long")
    source.kill()
    program.empty()


def never(user):
    """Another program has the clipboard, but does not answer."""
    source = paste_into(False, b"never")
    os.kill(source.pid, signal.SIGSTOP)
    user.do("key v ctrl", "key a")
    program.expect("a", "typing goes on")
    alive(0.5, "a program that does not answer")
    # It comes too late: the user has gone on.
    os.kill(source.pid, signal.SIGCONT)
    time.sleep(0.5)
    program.expect("a", "a late answer", seconds=0)
    # Asked again, it answers.
    user.do("key v ctrl")
    program.expect("anever", "a program that answers again")
    source.kill()
    program.empty()


program = Text(sys.argv[1])
others = ("wl-copy", "wl-paste") if MANAGER == "sway" else ("xclip",)
has_others = all(map(shutil.which, others))
invited = uninvited() if has_others else None
american = typing()
repeating(american)
if has_others:
    after_uninvited(american, invited)
    copying(american)
    too_late(american)
    both_busy(american)
    elsewhere(american)
    pictures(american)
    passwords(american)
    never(american)
    too_long(american)
    much(american)
    # Only Linux lets us choose the size of a pipe.
    if "WAYLAND_DISPLAY" in os.environ and hasattr(fcntl, "F_SETPIPE_SZ"):
        slowly(american)
else:
    print("Not tested, because wl-clipboard or xclip is not installed: the clipboard")
