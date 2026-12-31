#!/usr/bin/env python3
"""Two programs are used in the same way and have to show the same pixels, all
over the screen. Usage: same_look.py PROGRAM PROGRAM"""
import sys

from desktop import (MANAGER, move, Program, resize, Screen, User, at_rest, wait_focused,
                     wait_shown, wait_until, windows)

STEPS = (("the start",), ("a number", "key 1", "key 2", "key period", "key 5"),
         ("a sum", "key plus", "key 3", "key Return"), ("the focus", "key Tab", "key Down"),
         ("a pressed button", "keydown space"), ("a button let go", "keyup space"),
         ("the File menu", "key F10"), ("the Help menu", "key Right"),
         ("the About box", "key Return"), ("the box closed", "key Escape"),
         ("a number again", "key 3"),
         ("an error", "key slash", "key 0", "key equal"))
user = User()


def next_picture(before):
    """Waits until the screen changes, and then until it stays the same."""
    wait_until(lambda: Screen().pixels != before, "something to change")
    return at_rest(lambda: Screen().pixels)


def pictures(command, scale):
    program = Program(command, TT_SCALE=str(scale))
    wait_until(windows, "a window")
    # In X below the title bar, if there is room for that on the screen.
    move(windows()[0], 100, 0 if MANAGER == "sway" else min(40, 800 - windows()[0].height))
    user.do("move 1200 700", "move 1201 700") # not over a button
    at_rest()
    main = windows()[0].title
    about = "About " + main
    found = []
    picture = None
    for name, *lines in STEPS:
        user.do(*lines)
        # The menu goes a moment before the box comes. A picture from between them stays the same,
        # too, and then the next key would come too early.
        if name == "the About box":
            wait_shown(about)
            wait_focused(about)
        elif name == "the box closed":
            wait_until(lambda: len(windows()) == 1, name)
            wait_focused(main)
        picture = next_picture(picture)
        found.append((name, picture))
    resize(windows()[0], 900, 790)
    found.append(("a larger window", next_picture(picture)))
    title = windows()[0][:-1] # without its number
    user.do("key q ctrl")
    if program.end() != 0:
        sys.exit(f"{command} did not end well")
    wait_until(lambda: not windows(), "the window to close")
    return found, title


for scale in (1, 2):
    first, second = pictures(sys.argv[1], scale), pictures(sys.argv[2], scale)
    seen = {}
    for name, pixels in first[0]:
        if pixels in seen and name != "the box closed":
            sys.exit(f"{name} looks like {seen[pixels]}, so this does not test both")
        seen[pixels] = name
    for (name, one), (_, other) in zip(first[0], second[0]):
        if one != other:
            sys.exit(f"Different at scale {scale}: {name}")
    if first[1] != second[1]:
        sys.exit(f"Different windows: {first[1]} and {second[1]}")
