#!/usr/bin/env python3
"""Uses the Parts sampler on Sway with a real pointer, wheel and keyboard.
Usage: drive_parts.py PROGRAM"""
import sys

from sway import at_rest, Program, Screen, User, wait_until, window

user = User()
program = Program(sys.argv[1])
TITLE = "TwoTone Parts (Sampler)"
wait_until(lambda: window(TITLE), "the window")
wait_until(lambda: window(TITLE)[3:5] == (900, 620), f"its size: {window(TITLE)}")
left, top = window(TITLE)[1:3]


def part(x, y, width, height):
    return Screen().part(left + x, top + y, width, height)


def changes(area, what, *actions):
    """The actions change what is seen in this area."""
    at_rest()
    before = part(*area)
    user.do(*actions)
    wait_until(lambda: part(*area) != before, what)
    at_rest()


def click(x, y):
    return f"move {left + x} {top + y}", "down", "up"


def structure():
    page = (32, 378, 826, 200)
    scrolled = (626, 140, 206, 170)
    first = part(*page)
    changes(page, "the page Files", *click(163, 354))
    changes(page, "the first page again", *click(85, 354))
    assert part(*page) == first
    at_top = part(*scrolled)
    changes(scrolled, "the wheel", f"move {left + 700} {top + 220}", "wheel 2")
    changes(scrolled, "the wheel back", "wheel -3")
    assert part(*scrolled) == at_top
    changes(scrolled, "the arrow", *click(849, 302))
    # The handle, pulled to the end and beyond.
    user.do(f"move {left + 849} {top + 195}", "down")
    changes(scrolled, "the handle", f"move {left + 849} {top + 330}")
    user.do("up")

    # A dialog: closed with Escape, with a button and with a key.
    for how, answer in (("key Escape", "closed"), (None, "Cancel"), ("key Return", "OK")):
        user.do(*click(110, 444))
        wait_until(lambda: window("Dialog window"), "the dialog")
        wait_until(lambda: window("Dialog window")[5], "its focus")
        at_rest()
        x, y, width, height = window("Dialog window")[1:5]
        shown = part(290, 430, 200, 30)
        if how is None:
            # Like a hand, not in one jump: after that, Xwayland believes for a
            # moment that the pointer is elsewhere, and the click is lost.
            user.do(f"move {x + width - 101} {y + height - 36}")
            user.click(x + width - 100, y + height - 36)
        else:
            user.do(how)
        wait_until(lambda: not window("Dialog window"), f"the end of the dialog: {answer}")
        wait_until(lambda: part(290, 430, 200, 30) != shown, f"the answer: {answer}")


structure()
user.click(left + 450, top + 60)
at_rest()
user.do("key q ctrl")
assert program.end() == 0
