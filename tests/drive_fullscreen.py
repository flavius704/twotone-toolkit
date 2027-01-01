#!/usr/bin/env python3
"""A window that fills the whole screen, because the program wants it or the user.
Usage: drive_fullscreen.py PROGRAM"""
import sys

from desktop import (at_rest, close, MANAGER, Program, Screen, User, wait_focused,
                     wait_until, window)

user = User()


def fills_screen():
    """Black up to the edges: no title bar, no frame, no margin."""
    screen = Screen()
    return window("Full")[1:5] == (0, 0, screen.width, screen.height) and \
        not any(screen.pixels)


def desktop_fills(on):
    """The user does it with the keys of the desktop."""
    if MANAGER != "sway":
        from xdesktop import d, tell
        tell(window("Full"), d.root, "_NET_WM_STATE", on,
             d.atom("_NET_WM_STATE_FULLSCREEN").value, 0, 2)
    else:
        from sway import swaymsg
        swaymsg('[title="^Full$"]', "fullscreen", "enable" if on else "disable")


def has_size(size):
    return lambda: window("Full")[3:5] == size


def check_both_ways(**environment):
    program = Program(sys.argv[1], **environment)
    wait_focused("Full")
    at_rest()
    size = window("Full")[3:5]
    for turn_on, turn_off in ((lambda: user.do("key f"), lambda: user.do("key e")),
                              (lambda: desktop_fills(1), lambda: desktop_fills(0)),
                              (lambda: user.do("key f"), lambda: desktop_fills(0)),
                              (lambda: desktop_fills(1), lambda: user.do("key e"))):
        turn_on()
        program.expect("fullscreen 1 1")
        wait_until(fills_screen, "a black screen")
        turn_off()
        program.expect("fullscreen 0 0")
        wait_until(has_size(size), f"the size {size}: {window('Full')}")
        at_rest()
    close(window("Full"))
    assert program.end() == 0


def check_start():
    """It opens so, and then gets the size that it would have had."""
    program = Program(sys.argv[1])
    wait_focused("Full")
    at_rest()
    size = window("Full")[3:5]
    close(window("Full"))
    assert program.end() == 0
    program = Program(sys.argv[1], "start")
    program.expect("fullscreen 1 1")
    wait_until(fills_screen, "a black screen")
    wait_focused("Full")
    user.do("key e")
    program.expect("fullscreen 0 0")
    wait_until(has_size(size), f"the size {size}: {window('Full')}")
    close(window("Full"))
    assert program.end() == 0


def check_never():
    """twm has no such thing. The window stays as it is."""
    program = Program(sys.argv[1], "start")
    program.expect("not here")
    wait_focused("Full")
    at_rest()
    before = window("Full")
    user.do("key f")
    program.expect("not here")
    at_rest()
    assert window("Full") == before
    close(window("Full"))
    assert program.end() == 0


if MANAGER == "twm":
    check_never()
else:
    check_both_ways()
    check_both_ways(TT_OWN_TITLE="1")
    check_start()
