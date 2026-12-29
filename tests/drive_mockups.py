#!/usr/bin/env python3
"""The mock-ups have to be usable on a screen of 640 x 480. Usage: drive_mockups.py GAME MILL"""
import os
import sys

from sway import at_rest, Program, Screen, swaymsg, User, wait_shown, wait_until, window

SMALL = (640, 480)


user = User()
program = Program(sys.argv[1])
wait_shown("Library (Mock-up)")
user.do("key Tab", "key Tab", "key Return")
wait_shown("Edit game")
width, height = window("Edit game")[3:5]
assert width <= SMALL[0] and height <= SMALL[1], (width, height)
user.do("key Escape")
wait_until(lambda: not window("Edit game"), "the end of the dialog")
swaymsg('[title="^Library"] kill')
assert program.end() == 0

program = Program(sys.argv[2])
TITLE = "Mill (Mock-up)"
wait_shown(TITLE)
if "WAYLAND_DISPLAY" not in os.environ:
    # Smaller than it can be: then it takes the least size, and that has to fit. On Wayland,
    # Sway would ask for both sizes by turns.
    at_first = window(TITLE)[3:5]
    swaymsg('[title="^Mill"] resize set 300 200')
    wait_until(lambda: window(TITLE)[3:5] not in (at_first, (300, 200)), "the least size")
    at_rest()
    least = window(TITLE)[3:5]
    assert least[0] <= SMALL[0] and least[1] <= SMALL[1], least
swaymsg('[title="^Mill"] resize set %d %d' % SMALL)
wait_until(lambda: window(TITLE)[3:5] == SMALL, "640 x 480")
at_rest()  # Sway shows at once the size that was asked for, and then perhaps another one
assert window(TITLE)[3:5] == SMALL, window(TITLE)[3:5]
left, top = window(TITLE)[1:3]
# The button that stops the machine is there, and black.
assert all(all(row) for row in Screen().part(left + 482, top + 396, 8, 8))
user.do("key q ctrl")
assert program.end() == 0
