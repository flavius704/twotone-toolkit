#!/usr/bin/env python3
"""The pointer and the wheel on a picture that wants to hear of them. Pulled out of the window with
the button down, it still belongs to the picture. Usage: drive_pointer.py PROGRAM"""
import sys

from desktop import (at_rest, black_part, close, MANAGER, move, Program, Screen, User, wait_focused,
                     wait_shown, wait_until, window)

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

# A menu that a key opens right below the pointer stays open. In twm the keyboard goes where the
# pointer goes, and the menu must not count as another place.


def upper():
    """The part where the menu opens. The help below goes when the menu comes."""
    return Screen((left, top, width, y)).pixels


user.do(f"move {left + x} {top + y}")
without = at_rest(upper)
user.do("key F10 shift")
wait_until(lambda: upper() != without, "the menu of the window")
with_menu = at_rest(upper)
row = len(without) // y
changed = [i for i in range(len(without)) if without[i] != with_menu[i]]
places = [i % row * width // row for i in changed]
over_menu = (min(places) + max(places)) // 2, (changed[0] // row + changed[-1] // row) // 2
user.do("key Escape")
wait_until(lambda: upper() == without, "no menu of the window")
user.do(f"move {left + over_menu[0]} {top + over_menu[1]}")
without = at_rest(upper)
user.do("key F10 shift")
wait_until(lambda: upper() != without, "the menu below the pointer")
at_rest(upper)
assert upper() != without, "the menu has closed by itself"
user.do("key Down", "key Return")
wait_until(lambda: any(each[0] == "chosen" for each in heard()), "the entry by key")
wait_until(lambda: upper() == without, "no menu after the entry")

# Only the server itself knows what these do, and under Wayland it is another one.
if MANAGER == "icewm":
    import xdesktop

    def has_help():
        """Something is written at the bottom."""
        rows = black_part(left + 8, top + height - 24, width - 16, 16)
        return any(len(set(row)) > 1 for row in rows)

    def button():
        """What the button to stop looks like."""
        return Screen((left + 20, top + height - 90, width - 40, 50)).pixels

    def entries():
        """Of an open menu or list, in front of the picture."""
        return Screen((left + 20, top + 36, width - 50, 120)).pixels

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
    calm = at_rest(button)
    closed = at_rest(entries)
    to_button = f"move {left + x} {top + height - 64}"
    to_menu = f"move {left + 20} {top + 12}"
    away = f"move {left - OUTSIDE} {top + y}"
    user.do(to_menu, "down", "up")
    wait_until(lambda: entries() != closed, "the menu")
    user.do(to_button, "down")
    wait_until(lambda: button() != calm, "the button is down")
    user.do(away, "up")
    wait_until(lambda: button() == calm, "the button is up again")

    # So it is, too, if the program only hears of the press when the menu is closed already.
    at_rest()
    user.do(to_menu, "down", "up")
    wait_until(lambda: entries() != closed, "the menu again")
    program.pause(0, lambda: user.do(f"move {left + x} {top + 24}", "down", "up",
                                     to_button, "down", away))
    wait_until(lambda: entries() == closed, "no menu any more")
    wait_until(lambda: button() == calm, "the button is up although we were busy")
    user.do("up")

    # Both presses while the program is busy: the menu has just opened when the second one comes.
    program.pause(0, lambda: user.do(to_menu, "down", "up", to_button, "down"))
    wait_until(lambda: button() != calm, "the button is down after we were busy")
    user.do("up")
    wait_until(lambda: count("stop") == 1, "to stop")
    wait_shown("Tool")
    move(window("Tool"), left + width + 40, top)
    at_rest()

    # The scroll bar of an open list stays held outside, too.
    closed = at_rest(entries)
    user.click(left + width - 30, top + height - 124)
    wait_until(lambda: entries() != closed, "the list")
    first = at_rest(entries)
    user.do(f"move {left + width - 29} {top - 40}", "down", f"move {left + width + 20} {top - 40}",
            f"move {left + width + 20} {top + 20}")
    wait_until(lambda: entries() != first, "the list moves")
    second = at_rest(entries)
    user.do(f"move {left + width + 60} {top + 60}")  # over the other window
    user.do(f"move {left + width + 20} {top + 60}")
    wait_until(lambda: entries() != second, "the list moves on")
    user.do(f"move {left + width + 60} {top + 60}", "up")
    third = at_rest(entries)
    user.do(f"move {left + width - 29} {top + 100}")
    assert at_rest(entries) == third, "the list moves with the button up"

    # Let go in our other window, its arrow does not go on looking pressed.
    def arrow():
        return Screen((left + width - 42, top + 233, 26, 20)).pixels

    other = window("Tool")
    calm = at_rest(arrow)
    user.do(f"move {left + width - 29} {top + 243}", "down")
    wait_until(lambda: arrow() != calm, "the arrow is down")
    user.do(f"move {other.x + 20} {other.y + 20}", "up")
    wait_until(lambda: arrow() == calm, "the arrow is up again")
    user.do("key Escape")
    wait_until(lambda: entries() == closed, "no list any more")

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

    # Only its frame goes, and nobody tells the window. It finds out at the next press, or when the
    # pointer moves.
    frame = next(each for each in xdesktop.d.children(xdesktop.d.root)
                 if xdesktop.NUMBER(itself.id).value ==
                 getattr(xdesktop.programs_window(each), "value", None))
    user.do("down")
    wait_until(lambda: count("press") == 4, "the fourth press")

    def show_frame(shown):
        (xdesktop.d.x.XMapWindow if shown else xdesktop.d.x.XUnmapWindow)(xdesktop.d.display, frame)
        xdesktop.d.sync()

    show_frame(False)
    user.do("up", f"move {left + x + 25} {top + y}")
    show_frame(True)
    user.do("down")
    wait_until(lambda: count("press") == 5, "the fifth press")
    assert [each[:2] for each in heard()[-3:]] == [
        ("press", x + 20 - edge[0]), ("release", x + 20 - edge[0]), ("press", x + 25 - edge[0])
    ], heard()
    show_frame(False)
    user.do("up", f"move {other.x + 20} {other.y + 20}")
    wait_until(lambda: count("release") == 5, "the end of the press in another window")
    # Where it was last in its own window.
    assert heard()[-1][1:3] == (x + 25 - edge[0], y - edge[1]), heard()
    show_frame(True)
    user.do(f"move {left + x + 30} {top + y}")
    hears("move", x + 30, y)
    assert count("release") == 5 and count("drag") == drags, heard()

    # After a new connection to the server, all this is forgotten.
    user.do(to_menu, "down", "up")
    wait_until(lambda: entries() != closed, "the menu of the first connection")
    user.do(f"move {left + 30} {top + 50}", "down", "up")
    wait_until(lambda: count("again") == 1 and not window("Tool"), "the second connection")
    wait_shown("Pointer")
    at_rest()
    move(window("Pointer"), 200, 150)
    at_rest()
    user.do(f"move {left + x} {top + y}", "down", f"move {left - OUTSIDE} {top + y + 13}")
    hears("drag", -OUTSIDE, y + 13)
    user.do("up")
    hears("release", -OUTSIDE, y + 13)

# All servers on this computer take our clock.
assert all(line.endswith(" aged") for line in program.read().split("\n")
           if line.startswith("press")), program.read()
close(window("Pointer"))
assert program.end() == 0
