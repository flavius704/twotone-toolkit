#!/usr/bin/env python3
"""An empty window on Sway: opens, scales, resizes, takes keys and closes, with
the server's title bar and with our own. Usage: drive_window.py PROGRAM"""
import os
import sys

from sway import at_rest, Program, Screen, User, swaymsg, wait_until, window

FRAME, TITLE = 2, 26
wayland = "WAYLAND_DISPLAY" in os.environ
user = User()


def drawn(x, y, width, height):
    """All of the window is paper."""
    return lambda: not any(map(any, Screen().part(x, y, width, height)))


def near(one, other):
    return all(abs(a - b) <= 1 for a, b in zip(one, other))


def drag(x, y, by_x, by_y, arrived):
    """Holds the button at x, y until the server has started to move or resize
    the window, which is when the pointer takes it along. Then goes on, and
    lets go when the window has arrived. The pointer trembles a little, like a
    hand: if a picture of the old size reaches Sway just after it has chosen a
    new one, Sway takes the old size back until the pointer moves again."""
    before = window("Own")
    steps = iter(range(10 ** 6))
    user.do(f"move {x} {y}", "down")

    def started():
        user.do(f"move {x + next(steps) % 2} {y}")
        return window("Own") != before

    wait_until(started, "the drag to start")

    def at_the_end():
        user.do(f"move {x + by_x + next(steps) % 2} {y + by_y}")
        return arrived()

    wait_until(at_the_end, "the end of the drag")
    user.do("up")
    at_rest()


def check_plain(scale):
    program = Program(sys.argv[1], "Plain", TT_SCALE=str(scale))
    wait_until(lambda: window("Plain"), "the window")
    size = (240 * scale, 120 * scale)
    wait_until(lambda: window("Plain")[3:5] == size, f"size {size}: {window('Plain')}")
    wait_until(drawn(*window("Plain")[1:5]), "the picture")
    swaymsg('[title="Plain"]', "resize", "set", "701", "533")
    wait_until(lambda: window("Plain")[3:5] == (701, 533), "the new size")
    wait_until(drawn(*window("Plain")[1:5]), "the picture in the new size")

    x, y = window("Plain")[1:3]
    user.click(x + 100, y + 60)
    wait_until(lambda: window("Plain")[5], "the focus")
    user.do("key a", "key A", "key plus", "key KP_Enter", "key q ctrl", "key F10", "key Left")
    for key, modifiers in ((97, 0), (65, 1), (43, 1), (13, 0), (113, 2), (0x11010A, 0),
                           (0x110001, 0)):
        program.expect(f"3 key={key} modifiers={modifiers}\n")
    # A key that was pressed while the program was stuck is old when it goes on.
    user.do("key t")
    program.expect("age new\n")
    program.pause(1, lambda: user.do("key t"))
    program.expect("age old\n")
    swaymsg('[title="Plain"]', "kill")
    program.expect("2 key=0 modifiers=0\n")
    program.expect("closed")
    assert program.end() == 0


def check_own_title(scale):
    program = Program(sys.argv[1], "Own", TT_SCALE=str(scale), TT_OWN_TITLE="1")
    size = ((240 + 2 * FRAME) * scale, (120 + TITLE + 3 * FRAME) * scale)
    wait_until(lambda: window("Own"), "the window")
    wait_until(lambda: window("Own")[3:5] == size, f"size {size}: {window('Own')}")
    x, y, width, height = window("Own")[1:5]
    wait_until(lambda: Screen().black(x, y), "the frame")
    screen = Screen()
    assert screen.black(x + width - 1, y + height - 1), "the frame ends at the corner"
    line = y + (FRAME + TITLE) * scale
    assert all(screen.black(x + at, line) for at in range(width)), "the line below the title"
    if len(sys.argv) > 2:
        screen.save(sys.argv[2])

    # Drag the title bar, then the lower right corner.
    drag(x + 60 * scale, y + 10 * scale, 30, 40,
         lambda: near(window("Own")[1:3], (x + 30, y + 40)))
    x, y = window("Own")[1:3]
    drag(x + width - 2, y + height - 2, 50, 30,
         lambda: near(window("Own")[3:5], (width + 50, height + 30)))

    # Press the close box, but let go somewhere else: nothing happens.
    user.do(f"move {x + 15 * scale} {y + 15 * scale}", "down")
    wait_until(lambda: Screen().black(x + 4 * scale, y + 4 * scale), "the pressed close box")
    user.do(f"move {x + 100} {y + 100 * scale}", "up")
    wait_until(lambda: not Screen().black(x + 4 * scale, y + 4 * scale), "the close box again")
    assert program.read() == ""
    user.click(x + 15 * scale, y + 15 * scale)
    program.expect("closed")
    assert program.end() == 0


def check_other_output_scale():
    """The scale of the output changes while a scale is forced: the pixels stay
    the same, but everything else changes."""
    program = Program(sys.argv[1], "Own", TT_SCALE="2", TT_OWN_TITLE="1")
    width, height = (240 + 2 * FRAME) * 2, (120 + TITLE + 3 * FRAME) * 2
    for density in (2, 1, 2):
        swaymsg("output", "HEADLESS-1", "scale", str(density))
        size = (width // density, height // density)
        wait_until(lambda: window("Own") and window("Own")[3:5] == size,
                   f"{size} at output scale {density}")
    at_rest()
    # inject counts in pixels, Sway in its own units.
    x, y = (2 * at for at in window("Own")[1:3])
    wait_until(lambda: Screen().black(x, y), "the frame")
    user.click(x + 30, y + 30)
    program.expect("closed")
    assert program.end() == 0
    swaymsg("output", "HEADLESS-1", "scale", "1")


for factor in (1, 2, 3):
    check_plain(factor)
if wayland:
    check_other_output_scale()
for factor in (1, 2, 3):
    if wayland:
        check_own_title(factor)
