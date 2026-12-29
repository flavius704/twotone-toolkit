#!/usr/bin/env python3
"""The mock-ups have to be usable on a screen of 640 x 480. Usage: drive_mockups.py GAME MILL"""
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
swaymsg('[title="^Mill"] resize set %d %d' % SMALL)
wait_until(lambda: window(TITLE)[3:5] == SMALL, "640 x 480")
at_rest()
left, top = window(TITLE)[1:3]
# The button that stops the machine is there, and black.
assert all(all(row) for row in Screen().part(left + 482, top + 396, 8, 8))
user.do("key q ctrl")
assert program.end() == 0
