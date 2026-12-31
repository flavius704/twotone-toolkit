#!/usr/bin/env python3
"""Uses the Calculator like a person: with the mouse alone, then with the
keyboard alone, and looks at the screen to see what happened.
Usage: drive_calculator.py CALCULATOR DRAW_DISPLAY"""
import subprocess
import sys
import time

from desktop import (at_rest, black_part, MANAGER, Program, Screen, server, User, wait_focused,
                     wait_until, window, windows)

NAME = "TwoTone Calculator (Sampler)"
ABOUT = "About " + NAME
APPLICATION = "twotone-calculator-sampler"
WIDTH, HEIGHT = 352, 396
ROWS = ["C<~/", "789*", "456-", "123+", "00.="]
SIGNS = {"<": "\u2190", "~": "+/-", "/": "\u00f7", "*": "\u00d7"} # on the buttons
user = User()


def only_ink(dots):
    """Without the white around it."""
    rows = [i for i, row in enumerate(dots) if any(row)]
    columns = [i for i, column in enumerate(zip(*dots)) if any(column)]
    return [row[columns[0]:columns[-1] + 1] for row in dots[rows[0]:rows[-1] + 1]]


class Calculator:
    def __init__(self, scale):
        self.scale = scale
        self.program = Program(sys.argv[1], TT_SCALE=str(scale))
        size = (WIDTH * scale, HEIGHT * scale)
        wait_until(lambda: window(NAME) and window(NAME)[3:5] == size, f"the size {size}")
        assert window(NAME).application == APPLICATION, window(NAME)
        self.shows("0")
        wait_focused(NAME)
        at_rest()

    def spot(self, x, y):
        place = window(NAME)
        return place.x + x * self.scale, place.y + y * self.scale

    def move(self, x, y):
        """In two steps, as a hand would: if the pointer jumps onto a menu and does
        not move again, Xwayland counts the jump twice."""
        x, y = self.spot(x, y)
        user.do(f"move {x + 1} {y}", f"move {x} {y}")

    def click(self, x, y):
        self.move(x, y)
        user.do("down", "up")

    def click_key(self, key):
        row = next(i for i, keys in enumerate(ROWS) if key in keys)
        self.click(14 + ROWS[row].index(key) * 84 + 36, 114 + row * 56 + 22)

    def drawn(self, text):
        """The display as the toolkit draws it, with the same letters as the buttons."""
        rows = subprocess.run([sys.argv[2], str(WIDTH - 28), str(self.scale), text],
                              capture_output=True, text=True, check=True).stdout.split()
        return [[dot == "1" for dot in row] for row in rows]

    def check_signs(self):
        screen = Screen()
        edge = 4 * self.scale
        for y, keys in enumerate(ROWS):
            for key in dict.fromkeys(keys):
                width = 72 + 84 * (keys.count(key) - 1)
                button = screen.part(*self.spot(14 + 84 * keys.index(key) + 4, 114 + 56 * y + 4),
                                     (width - 8) * self.scale, 36 * self.scale)
                sign = [row[edge:-edge] for row in self.drawn(SIGNS.get(key, key))[edge:-edge]]
                assert only_ink(button) == only_ink(sign), f"The button {key} looks wrong"

    def shows(self, text):
        wanted = self.drawn(text)

        def same():
            return black_part(*self.spot(14, 48), len(wanted[0]), len(wanted)) == wanted

        wait_until(same, f"the display to show {text}")

    def black(self, x, y):
        return black_part(*self.spot(x, y), 1, 1)[0][0]

    def becomes(self, black, x, y, what):
        wait_until(lambda: self.black(x, y) == black, what)

    # A spot in each menu title, and one in the first entry of each menu,
    # left of the letters. They are black when it is chosen.
    FILE, HELP = (9, 8), (65, 8)
    QUIT, ABOUT = (12, 40), (68, 40)

    def menu_open(self, title):
        self.becomes(True, *title, "the menu to open")

    def menus_closed(self):
        for title in (self.FILE, self.HELP):
            self.becomes(False, *title, "the menus to close")

    def about_open(self):
        wait_focused(ABOUT, NAME)
        at_rest()
        box, main = window(ABOUT), window(NAME)
        assert box.application == APPLICATION, box
        if MANAGER != "sway":
            assert server.is_dialog_of(box, main), "the hints for window managers"
        if MANAGER == "twm": # it puts a dialog where the program asks for it
            assert abs(box.x + box.width // 2 - main.x - main.width // 2) <= 4, (box, main)

    def about_closed(self):
        wait_until(lambda: not window(ABOUT), "the About box to close")
        wait_focused(NAME)
        at_rest()


def mouse_alone(scale):
    c = Calculator(scale)
    c.check_signs()
    for keys, result in (("12.5+7=", "19.5"), ("C", "0"), ("34<6*89~=", "-3204"),
                         ("C1/0=", "Error"), ("C6-0.25=", "5.75")):
        for key in keys:
            c.click_key(key)
        c.shows(result)

    # Let go beside the button: nothing.
    c.click_key("C")
    c.shows("0")
    c.move(14 + 36, 170 + 22)
    user.do("down")
    c.becomes(True, 14 + 10, 170 + 10, "the 7 to look pressed")
    c.move(14 + 36, 170 + 50)
    c.becomes(False, 14 + 10, 170 + 10, "the 7 to look normal")
    user.do("up")

    # A key opens a menu while a button is held down. The button is let go then,
    # and closing the menu with a click on it presses nothing.
    c.move(14 + 2 * 84 + 36, 170 + 22)
    user.do("down")
    c.becomes(True, 14 + 2 * 84 + 10, 170 + 10, "the 9 to look pressed")
    user.do("key F10")
    c.menu_open(c.FILE)
    user.do("up")
    c.becomes(False, 14 + 2 * 84 + 10, 170 + 10, "the 9 to look normal")
    c.click_key("9")
    c.menus_closed()
    c.shows("0")

    # Click, look at both menus, click elsewhere. That click does nothing more.
    c.click(*c.FILE)
    c.menu_open(c.FILE)
    c.move(*c.HELP)
    c.menu_open(c.HELP)
    c.becomes(False, *c.FILE, "the first menu to close")
    c.click(300, 136)
    c.menus_closed()
    c.shows("0")
    # Clicking the title again closes it, too.
    c.click(*c.FILE)
    c.menu_open(c.FILE)
    c.click(*c.FILE)
    c.menus_closed()

    # Press, drag to the entry, let go.
    c.move(*c.HELP)
    user.do("down")
    c.menu_open(c.HELP)
    c.move(100, 50)
    c.becomes(True, *c.ABOUT, "the entry to be chosen")
    user.do("up")
    c.about_open()
    box = window(ABOUT)
    user.click(box.x + box.width // 2, box.y + box.height - 36 * scale)
    c.about_closed()
    c.menus_closed()
    c.click_key("8")
    c.shows("8")

    # The Calculator does not listen while the box is open, and keys go to the
    # box, although the desktop gives the keyboard to the Calculator.
    c.click(*c.HELP)
    c.menu_open(c.HELP)
    c.move(100, 50)
    c.becomes(True, *c.ABOUT, "the entry to be chosen")
    user.do("down", "up")
    c.about_open()
    box, (x, y) = window(ABOUT), c.spot(300, 8)
    assert not (box.x <= x < box.x + box.width and box.y <= y < box.y + box.height), "it is covered"
    c.click(300, 8)
    wait_until(lambda: window(NAME).focused, "the keyboard in the Calculator")
    at_rest()
    if MANAGER == "icewm": # it knows from our hints that the box belongs to the Calculator
        assert windows()[-1].title == ABOUT, "the box has to stay in front"
    user.do("key 5", "key Escape")
    c.about_closed()
    c.shows("8")

    # Click, then click the entry.
    c.click(*c.FILE)
    c.menu_open(c.FILE)
    c.move(60, 55)
    c.becomes(True, *c.QUIT, "the entry to be chosen")
    user.do("down", "up")
    assert c.program.end() == 0


def keyboard_alone():
    c = Calculator(1)
    user.do("key 1", "key 2", "key period", "key 5", "key plus", "key 7", "key equal")
    c.shows("19.5")
    user.do("key Escape", "key KP_3", "key KP_Multiply", "key KP_4", "key KP_Enter")
    c.shows("12")
    user.do("key c", "key 1", "key 2", "key BackSpace", "key n", "key slash", "key 4",
            "key Return")
    c.shows("-0.25")
    user.do("key Delete", "key 9", "key asciitilde", "key minus", "key 1", "key KP_Enter")
    c.shows("-10")

    # Every key of every button.
    for keys, before, after, result in (
            ("1 2 3 4 5 6 7 8 9", "", "", None), ("0", "7", "", "70"),
            ("c Escape Delete", "7", "", "0"),
            ("BackSpace", "7 6", "", "7"), ("asciitilde n", "7", "", "-7"),
            ("slash colon division", "6", "3 equal", "2"), ("plus", "6", "3 equal", "9"),
            ("asterisk x multiply", "6", "3 equal", "18"), ("minus", "6", "3 equal", "3"),
            ("period comma", "7", "5", "7.5"), ("equal Return", "7 plus 1", "", "8")):
        for key in keys.split():
            user.do("key Escape", *(f"key {each}" for each in f"{before} {key} {after}".split()))
            c.shows(result or key)

    # Without the keys of the buttons: walk to 5 and press it.
    user.do("key Escape", "key Tab", "key Down", "key Down", "key Right", "key space")
    c.shows("5")
    user.do("key Tab", "key Tab", "key space", "key Left", "key space", "key equal")
    c.shows("-1")
    user.do("key Escape", "key Tab", "key space")
    c.shows("0")

    # Every way into the menus, and out again.
    for key, title in (("key F10", c.FILE), ("keydown Alt_L", c.FILE), ("key f alt", c.FILE),
                       ("key h alt", c.HELP)):
        user.do(key)
        if "down" in key:
            user.do("keyup Alt_L")
        c.menu_open(title)
        entry = c.QUIT if title == c.FILE else c.ABOUT
        c.becomes(True, *entry, "the first entry to be chosen")
        user.do("key Escape")
        c.menus_closed()
    user.do("key F10", "key Right")
    c.menu_open(c.HELP)
    user.do("key Down", "key Up", "key Return")
    c.about_open()
    user.do("key 5", "key Escape")
    c.about_closed()
    c.shows("0")
    # The key that opened the box is held: its repeats do not close it again.
    user.do("key h alt")
    c.menu_open(c.HELP)
    user.do("keydown Return")
    c.about_open()
    time.sleep(1.2)
    assert window(ABOUT), "the About box stays open while Return is held"
    user.do("keyup Return", "key Escape")
    c.about_closed()
    user.do("key 7", "key Escape")
    c.shows("0")
    user.do("key h alt")
    c.menu_open(c.HELP)
    user.do("key space")
    c.about_open()
    user.do("key Return")
    c.about_closed()
    user.do("key 4", "key 2")
    c.shows("42")
    user.do("key q ctrl")
    assert c.program.end() == 0


mouse_alone(1)
keyboard_alone()
mouse_alone(2)
assert not windows()
