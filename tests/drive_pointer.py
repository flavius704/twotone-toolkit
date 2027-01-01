#!/usr/bin/env python3
"""The pointer and the wheel on a picture that wants to hear of them. Pulled out of the window with
the button down, it still belongs to the picture. Usage: drive_pointer.py PROGRAM"""
import sys

from desktop import at_rest, close, move, Program, User, wait_focused, wait_until, window

OUTSIDE = 40  # so far to the left of the window

user = User()
program = Program(sys.argv[1])
wait_focused("Pointer")
at_rest()
move(window("Pointer"), 200, 150)  # with room around it, also at the left
at_rest()
left, top, width, height = window("Pointer")[1:5]


def heard():
    """What the program has said in whole lines, without the age."""
    return [(name, int(x), int(y), int(value), keys) for name, x, y, value, keys, _ in
            (line.split() for line in program.read().split("\n")[:-1])]


def hears(name, x, y):
    """Something of this kind at this place. How thick the frame around the picture is, we find out
    with the first one."""
    wait_until(lambda: any(each[0] == name and each[1:3] == (x - edge[0], y - edge[1])
                           for each in heard()), f"{name} at {x}, {y}: {heard()}")


x, y = width // 2, height // 2
edge = (0, 0)
user.do(f"move {left + x} {top + y}")
wait_until(lambda: any(each[0] == "move" for each in heard()), "a move")
at_rest(heard)
edge = (x - heard()[-1][1], y - heard()[-1][2])
assert 0 <= edge[0] <= 30 and 0 <= edge[1] <= 60, edge

user.do("down")
hears("press", x, y)
user.do(f"move {left + 30} {top + y + 5}")
hears("drag", 30, y + 5)
user.do(f"move {left - OUTSIDE} {top + y + 7}")
hears("drag", -OUTSIDE, y + 7)
user.do(f"move {left + x} {top + y + 9}")
hears("drag", x, y + 9)
user.do(f"move {left - OUTSIDE} {top + y + 11}")
hears("drag", -OUTSIDE, y + 11)
assert all(each[0] != "release" for each in heard()), heard()
user.do("up")
hears("release", -OUTSIDE, y + 11)
assert [each[0] for each in heard()].count("press") == 1, heard()

# Notches that wait are added up, so only the sum is certain.
user.do(f"move {left + x} {top + y}", "wheel 3")
wait_until(lambda: sum(each[3] for each in heard() if each[0] == "wheel") == 180, "three down")
user.do("wheel -2")
wait_until(lambda: sum(each[3] for each in heard() if each[0] == "wheel") == 60, "two up")
hears("wheel", x, y)

# The keys that are down, also for a mere move.
assert all(each[4] == "-" for each in heard()), heard()
user.do("keydown Control_L", f"move {left + x + 9} {top + y}")
hears("move", x + 9, y)
user.do("keyup Control_L")
assert heard()[-1][4] == "ctrl", heard()

# All servers on this computer take our clock.
assert all(line.endswith(" aged") for line in program.read().split("\n")
           if line.startswith("press")), program.read()
close(window("Pointer"))
assert program.end() == 0
