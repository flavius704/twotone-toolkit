#!/usr/bin/env python3
"""The pointer and the wheel on a picture that wants to hear of them. Pulled out of the window with
the button down, it still belongs to the picture. Usage: drive_pointer.py PROGRAM"""
import sys

from desktop import (at_rest, black_part, close, MANAGER, move, Program, Screen, User, wait_focused,
                     wait_until, window, windows)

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

# Only the server itself knows what these do, and under Wayland it is another one.
if MANAGER == "icewm":
    import xdesktop

    def has_help():
        """Something is written at the bottom."""
        rows = black_part(left + 8, top + height - 24, width - 16, 16)
        return any(len(set(row)) > 1 for row in rows)

    def look():
        """All but the help."""
        return Screen((left, top, width, height - 34)).pixels

    def count(name):
        return [each[0] for each in heard()].count(name)

    # The menu takes the pointer from the press. Leaving is leaving then, though the button is down.
    user.do(f"move {left - OUTSIDE} {top + y}")
    wait_until(lambda: not has_help(), "no help")
    user.do(f"move {left + x} {top + y}")
    wait_until(has_help, "the help")
    user.do("down", "right")
    wait_until(lambda: count("release") == 2, "the end of the press at the menu")
    at_rest()
    user.do("key Escape")
    at_rest()
    user.do(f"move {left + x + 4} {top + y}")
    user.do(f"move {left - OUTSIDE} {top + y}")
    wait_until(lambda: not has_help(), "no help any more")
    user.do("up")

    # A button to stop takes the press that closes a menu, but nobody has the pointer then.
    calm = at_rest(look)
    user.click(left + 20, top + 12)
    wait_until(lambda: look() != calm, "the menu")
    at_rest(look)
    user.do(f"move {left + x} {top + height - 64}", "down")
    wait_until(lambda: len(windows()) == 1 and look() != calm, "the button is down")
    user.do(f"move {left - OUTSIDE} {top + y}", "up")
    wait_until(lambda: look() == calm, "the button is up again")

    # A window that becomes an icon loses the pointer. Back again, nothing is being dragged.
    user.do(f"move {left + x} {top + y}", "down")
    wait_until(lambda: count("press") == 3, "the third press")
    itself = window("Pointer")
    xdesktop.tell(itself, xdesktop.d.root, "WM_CHANGE_STATE", 3)
    wait_until(lambda: count("release") == 3, "the end of the press when the window goes")
    assert heard()[-1][1:3] == (x - edge[0], y - edge[1]), heard()  # where it was last
    user.do("up")
    xdesktop.tell(itself, xdesktop.d.root, "_NET_ACTIVE_WINDOW", 2, 0, 0)
    wait_focused("Pointer")
    at_rest()
    drags = count("drag")
    user.do(f"move {left + x + 20} {top + y}")
    hears("move", x + 20, y)
    assert count("drag") == drags, heard()

    # Only its frame goes, and nobody tells the window. It finds out when the pointer is back.
    frame = next(each for each in xdesktop.d.children(xdesktop.d.root)
                 if xdesktop.NUMBER(itself.id).value ==
                 getattr(xdesktop.programs_window(each), "value", None))
    user.do("down")
    wait_until(lambda: count("press") == 4, "the fourth press")
    xdesktop.d.x.XUnmapWindow(xdesktop.d.display, frame)
    xdesktop.d.sync()
    user.do("up", f"move {left - OUTSIDE} {top + y}")
    xdesktop.d.x.XMapWindow(xdesktop.d.display, frame)
    xdesktop.d.sync()
    user.do(f"move {left + x + 30} {top + y}")
    hears("move", x + 30, y)
    assert count("release") == 4 and count("drag") == drags, heard()

# All servers on this computer take our clock.
assert all(line.endswith(" aged") for line in program.read().split("\n")
           if line.startswith("press")), program.read()
close(window("Pointer"))
assert program.end() == 0
