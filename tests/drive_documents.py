#!/usr/bin/env python3
"""A program with documents, used with a mouse and a keyboard: its tabs, a menu in a menu, the
window for searching that does not stop the other one, and a second start of the program, which
brings the first one to the front. Usage: drive_documents.py DOCUMENTS OTHER [PICTURES]"""
import os
import shlex
import sys
import tempfile

from desktop import (at_rest, black_part, IS_X, MANAGER, move, Program, Screen, User, wait_focused,
                     wait_shown, wait_until, window, windows)

if not IS_X:
    from sway import border, swaymsg

documents, other = sys.argv[1:3]
pictures = sys.argv[3] if len(sys.argv) > 3 else None
home = tempfile.TemporaryDirectory(prefix="twotone-test-")
own = {"XDG_RUNTIME_DIR": home.name}
if "WAYLAND_DISPLAY" in os.environ: # or it would be looked for in the new folder
    own["WAYLAND_DISPLAY"] = os.path.join(os.environ["XDG_RUNTIME_DIR"],
                                          os.environ["WAYLAND_DISPLAY"])
user = User()


def says(program, line):
    program.expect(line + "\n")


def keep(name):
    if pictures:
        Screen().save(os.path.join(pictures, f"{name}-{MANAGER}.ppm"))


def click(x, y):
    left, top = window("Documents")[1:3]
    user.click(left + x, top + y)


def check_tabs(program):
    click(110, 57)
    says(program, "change ") # pages have no text of their own
    click(143, 57)
    says(program, "close two")
    click(195, 57)
    says(program, "new")
    left, top = window("Documents")[1:3]
    user.do(f"move {left + 40} {top + 57}", "middle")
    says(program, "close one")
    user.do("key Tab ctrl")
    keep("tabs")


def check_submenu(program):
    left, top = window("Documents")[1:3]
    here = left + 30, top + 95 # the entry with the arrow

    def around(x):
        return black_part(left + x, top + 34, 60, 120)

    menu, beside = around(5), around(140)
    click(30, 15)
    wait_until(lambda: around(5) != menu, "the menu")
    keep("menu")
    user.do("move {} {}".format(*here))
    wait_until(lambda: around(140) != beside, "the submenu")
    keep("submenu")
    # The user goes straight to the last entry, over the corner of the entry below.
    for step in range(1, 11):
        user.do(f"move {here[0] + step * 12} {here[1] + step * 4}")
    user.do("down", "up")
    says(program, "press Second")
    # The same with the keyboard.
    user.do("key F10", "key Down", "key Right", "key Return")
    says(program, "press First")


def cursor():
    """The start of the text in the main window, where its cursor stands."""
    left, top = window("Documents")[1:3]
    return black_part(left + 4, top + 74, 24, 40)


def check_tool(program):
    click(40, 90)
    user.do("key Home ctrl")
    at_rest()
    active = cursor()
    user.do("key f ctrl")
    says(program, "press Find")
    wait_shown("Find")
    wait_focused("Find", "Documents")
    if MANAGER == "sway":
        move(window("Find"), window("Documents").x + 200, window("Documents").y + 100)
    at_rest()
    # Only the window that has the keyboard shows a cursor.
    lost = [(before, after) for before, after in zip(sum(active, []), sum(cursor(), []))
            if before != after]
    if MANAGER != "twm": # there the pointer decides who has the keyboard
        assert 20 < len(lost) < 80 and all(before for before, after in lost), lost
    # The main window goes on, and stays behind. Sway does not keep such windows in front.
    click(30, 250)
    wait_until(lambda: window("Documents").focused or MANAGER == "twm", "the main window")
    assert MANAGER == "sway" or windows()[-1].title == "Find", windows()
    keep("tool")
    click(40, 57)
    user.do("key Tab ctrl")
    says(program, "change ")


def check_second_start(program):
    stranger = Program(other, "Stranger")
    wait_shown("Stranger")
    wait_focused("Stranger")
    if IS_X:
        second = Program(documents, "some file.txt", **own)
        says(second, "another copy has them")
        assert second.end() == 0
    else:
        # A desktop gives those that it starts a proof that the user wanted it. Without that,
        # Sway lets nobody come to the front.
        words = ["env", *(f"{name}={value}" for name, value in own.items()), "sh", "-c",
                 'cd "$0" && exec "$@"', os.getcwd(), documents, "some file.txt"]
        swaymsg("exec", shlex.join(words))
    says(program, f"handed {os.getcwd()}/some file.txt")
    wait_until(lambda: any(w.focused and w.title in ("Documents", "Find") for w in windows()),
               f"the program in front: {windows()}")
    keep("second")
    stranger.process.kill()


def check_together():
    """Sway gives a frame to a window that belongs to another one, and in our tests to no other."""
    program = Program(documents, **own, DOCUMENTS_TOOL="1")
    says(program, "ready")
    wait_shown("Find")
    at_rest()
    if MANAGER == "sway" and not IS_X:
        assert border("Find") == "normal" and border("Documents") == "none", border("Find")
    program.process.kill()
    program.process.wait()


def check_own_title():
    """Where the desktop draws no title bars, ours moves and closes a tool window, too."""
    program = Program(documents, **own, DOCUMENTS_TOOL="1", TT_OWN_TITLE="1")
    says(program, "ready")
    wait_shown("Find")
    at_rest()
    main = window("Documents")[1:5]
    x, y = window("Find")[1:3]
    assert Screen().black(x, y), "the line around it"
    keep("own-title")
    steps = iter(range(10 ** 6))
    user.do(f"move {x + 60} {y + 10}", "down")

    def follows(): # the hand trembles until the server has begun to move it
        user.do(f"move {x + 90 + next(steps) % 2} {y + 50}")
        return window("Find")[1:3] not in ((x, y), None)

    wait_until(follows, "the tool window to move")
    user.do("up")
    assert window("Documents")[1:5] == main, "only the tool window moves"
    at_rest()
    x, y = window("Find")[1:3]
    user.click(x + 15, y + 15)
    says(program, "closed")
    wait_until(lambda: not window("Find"), "the end of the tool window")
    assert window("Documents")
    program.process.kill()
    program.process.wait()


check_together()
if not IS_X:
    check_own_title()
first = Program(documents, **own)
says(first, "ready")
wait_shown("Documents")
wait_focused("Documents")
at_rest()
check_tabs(first)
check_submenu(first)
check_tool(first)
check_second_start(first)
print("documents: all well")
