#!/usr/bin/env python3
"""The colours of the user, and those of single parts, as the screen shows them.
Usage: drive_scheme.py PARTS_SAMPLER"""
import sys

from desktop import at_rest, open_menu, Program, Screen, User, wait_until, window

TITLE = "TwoTone Parts (Sampler)"
BLACK, WHITE = (0, 0, 0), (255, 255, 255)
GREEN, AMBER = (0x33, 0xFF, 0x33), (0xFF, 0xB0, 0x00)
RED = (0xC0, 0x18, 0x18)
user = User()


def pixels(x, y, width, height):
    """Rows of colours, in the window."""
    screen = Screen()
    left, top = window(TITLE)[1:3]
    rows = []
    for row in range(top + y, top + y + height):
        start = (row * screen.width + left + x) * 3
        line = screen.pixels[start:start + width * 3]
        rows.append([tuple(line[i:i + 3]) for i in range(0, len(line), 3)])
    return rows


def colours(rows):
    return set().union(*rows)


def click(x, y):
    left, top = window(TITLE)[1:3]
    return f"move {left + x} {top + y}", "down", "up"


def use(scheme, ink, paper):
    """Returns what is ink on a page and in a menu. Then the parts with their own."""
    program = Program(sys.argv[1], TT_COLOURS=scheme)
    wait_until(lambda: window(TITLE) and window(TITLE)[5], "the window")
    at_rest()
    user.do(*click(170, 70)) # Choices: all of it
    # The cross in a box: this page is there. The whole of it is much to look at.
    wait_until(lambda: colours(pixels(48, 158, 20, 20)) == {ink, paper}, f"{scheme}: Choices")
    at_rest()
    whole = pixels(0, 0, 900, 716)
    assert colours(whole) == {ink, paper}, f"{scheme}: {colours(whole)}"
    page = [[each == ink for each in row] for row in whole]
    left, top = window(TITLE)[1:3]
    before = pixels(4, 40, 150, 40)
    open_menu(user, lambda: pixels(4, 40, 150, 40) != before, (left, top + 34, 200, 160),
              "the menu", *click(30, 16))
    at_rest()
    menu = pixels(0, 0, 200, 90)
    assert colours(menu) == {ink, paper}, colours(menu)
    user.do("key Escape")
    at_rest()

    user.do(*click(385, 70)) # Picture
    stop = 47, 584, 60, 46
    wait_until(lambda: RED in colours(pixels(*stop)), "the red button")
    at_rest()
    rest = pixels(*stop)
    assert colours(rest) == {RED, WHITE, ink, paper}, colours(rest)
    assert sum(row.count(RED) for row in rest) > sum(row.count(WHITE) for row in rest)
    # Pressed, it is the other way round, and the shadow is gone.
    left, top = window(TITLE)[1:3]
    user.do(f"move {left + 76} {top + 606}", "down")
    wait_until(lambda: pixels(*stop) != rest, "the pressed button")
    at_rest()
    pressed = pixels(*stop)
    assert sum(row.count(RED) for row in pressed) < sum(row.count(WHITE) for row in pressed)
    user.do("up")
    wait_until(lambda: pixels(*stop) == rest, "the button at rest again")

    # A disabled one gives its colours up, and the rest of a progress bar is paper.
    assert colours(pixels(200, 590, 80, 40)) == {ink, paper}, "the disabled button"
    bar = colours(pixels(442, 600, 200, 14)), colours(pixels(700, 600, 140, 14))
    assert bar == ({RED}, {paper}), bar

    # The sky of the picture is light. As a drawing, it is paper.
    sky = 200, 170, 10, 10
    light = ink if sum(ink) > sum(paper) else paper
    assert colours(pixels(*sky)) == {light}, colours(pixels(*sky))
    user.do(*click(56, 494))
    wait_until(lambda: colours(pixels(*sky)) == {paper}, "the picture as a drawing")
    at_rest()
    user.do("key q ctrl")
    assert program.end() == 0
    return page, [[each == ink for each in row] for row in menu]


plain = use("", BLACK, WHITE)
for scheme, ink, paper in (("white on black", WHITE, BLACK), ("green on black", GREEN, BLACK),
                           ("amber on black", AMBER, BLACK),
                           ("#102030 on #F0E0D0", (0x10, 0x20, 0x30), (0xF0, 0xE0, 0xD0)),
                           ("green on green", BLACK, WHITE)):
    assert use(scheme, ink, paper) == plain, f"{scheme} is drawn differently"
