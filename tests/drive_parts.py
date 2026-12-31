#!/usr/bin/env python3
"""Uses the Parts sampler on Sway with a real pointer, wheel and keyboard.
Usage: drive_parts.py PROGRAM"""
import os
import sys
import tempfile

from desktop import (at_rest, black_part, open_menu, Program, User, wait_shown, wait_until, window,
                     windows)

user = User()
program = Program(sys.argv[1])
TITLE = "TwoTone Parts (Sampler)"
wait_shown(TITLE)
wait_until(lambda: window(TITLE)[3:5] == (900, 716), f"its size: {window(TITLE)}")
left, top = window(TITLE)[1:3]


def part(x, y, width, height):
    return black_part(left + x, top + y, width, height)


def still(area):
    """What is seen in this area, as soon as it does not change any more."""
    return at_rest(lambda: (windows(), part(*area)))[1]


def changes(area, what, *actions):
    """The actions change what is seen in this area."""
    before = still(area)
    user.do(*actions)
    wait_until(lambda: part(*area) != before, what)
    at_rest(lambda: part(*area))


def opens(area, what, *actions):
    """The same, if a menu or a list opens there."""
    before = still(area)
    open_menu(user, lambda: part(*area) != before,
              (left + area[0], top + area[1], area[2], area[3]), what, *actions)
    at_rest(lambda: part(*area))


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
        shown = still((290, 430, 200, 30))
        if how is None:
            # Like a hand, not in one jump: after that, Xwayland believes for a
            # moment that the pointer is elsewhere, and the click is lost.
            user.do(f"move {x + width - 101} {y + height - 36}")
            user.click(x + width - 100, y + height - 36)
        else:
            user.do(how)
        wait_until(lambda: not window("Dialog window"), f"the end of the dialog: {answer}")
        wait_until(lambda: part(290, 430, 200, 30) != shown, f"the answer: {answer}")


def choices():
    tool = (548, 156, 260, 32)
    user.do(*click(170, 70))
    at_rest()
    changes((48, 160, 18, 18), "the checkbox", *click(60, 168))
    changes((44, 256, 100, 28), "an option", *click(57, 270))
    # Two clicks, and then one long pull from the field to the row.
    chosen = part(*tool)
    opens((548, 200, 260, 160), "the open list", *click(696, 172))
    changes(tool, "another tool", f"move {left + 640} {top + 281}", *click(641, 282))
    opens((548, 200, 260, 160), "the list again", f"move {left + 696} {top + 172}", "down")
    user.do(f"move {left + 650} {top + 230}", f"move {left + 650} {top + 246}", "up")
    wait_until(lambda: part(*tool) == chosen, "the first tool again")
    # The long list: the wheel, the handle of its scroll bar, and the keyboard.
    first_rows = (548, 252, 260, 200)
    opens(first_rows, "the long list", *click(696, 224))
    changes(first_rows, "the wheel in it", f"move {left + 640} {top + 300}", "wheel 3")
    changes(first_rows, "its end", "key End")
    changes(first_rows, "a letter", "key p")
    user.do("key Escape")
    at_rest()
    # The slider: its handle, the way beside it, and the arrows.
    number = (782, 419, 60, 20)
    user.do(f"move {left + 446} {top + 427}", f"move {left + 447} {top + 428}", "down")
    changes(number, "the handle", f"move {left + 550} {top + 411}", f"move {left + 551} {top + 411}")
    user.do("up")
    changes(number, "the way beside it", *click(200, 428))
    changes(number, "an arrow key", "key Tab", "key Tab shift", "key Right")
    changes((154, 511, 620, 26), "the progress", *click(816, 570))


ANSWERS = (232, 470, 600, 170)


def answered(title, what, before, *actions):
    """The actions end this window, and then there is another answer than before it opened. While
    it closes, what is seen there changes too, so that alone says nothing."""
    user.do(*actions)
    wait_until(lambda: not window(title), f"the end of the window {title}")
    wait_until(lambda: part(*ANSWERS) != before, what)
    still(ANSWERS)


def printing():
    before = still(ANSWERS)
    user.do(*click(100, 510))
    title = 'Print "Parts Sampler"'
    wait_until(lambda: window(title) and window(title)[5], "the print window")
    at_rest()
    user.do("key Tab", "key Return")
    title = "Save as PDF file"
    wait_until(lambda: window(title) and window(title)[5], "the question for the file")
    at_rest()
    with tempfile.TemporaryDirectory() as folder:
        path = f"{folder}/p.pdf"
        names = {"/": "slash", ".": "period", "_": "underscore", "-": "minus"}
        user.do("key a ctrl", *(f"key {names.get(letter, letter)}" for letter in path))
        answered('Print "Parts Sampler"', "where it was printed", before, "key Return")
        assert os.listdir(folder) == ["p.pdf"]
        with open(path, "rb") as file:
            text = file.read()
        assert text.startswith(b"%PDF-") and b"/Count 3" in text and b"Page 3 of 3" in text
        if len(sys.argv) > 2:
            with open(sys.argv[2], "wb") as file:
                file.write(text)


def asking():
    user.do(*click(462, 70))
    at_rest()
    for how in ("key Return", "key Escape"):
        before = still(ANSWERS)
        user.do(*click(100, 174))
        wait_until(lambda: window("Message") and window("Message")[5], "the message")
        at_rest()
        answered("Message", "its answer", before, how)
    before = still(ANSWERS)
    user.do(*click(100, 230))
    wait_until(lambda: window("Name of the copy") and window("Name of the copy")[5], "the line")
    at_rest()
    answered("Name of the copy", "the line that was typed", before, "key a", "key b", "key Return")
    # A folder that every system has. The chooser closes itself after the answer.
    before = still(ANSWERS)
    user.do(*click(100, 398))
    wait_until(lambda: window("Choose a folder") and window("Choose a folder")[5], "the chooser")
    at_rest()
    x, y, width, height = window("Choose a folder")[1:5]
    user.click(x + 300, y + 34)
    # Until the folder is there, "Choose" only means to go there: nobody chooses what is not seen.
    rows = (x + 270, y + 130, 300, 300)
    shown = black_part(*rows)
    user.do("key a ctrl", "key slash", "key u", "key s", "key r", "key Return")
    # A slow one is announced by a message, which covers the rows, too.
    wait_until(lambda: black_part(*rows) != shown and not window("Message"), "the folder")
    at_rest()
    answered("Choose a folder", "the folder", before, f"move {x + width - 51} {y + height - 36}",
             f"move {x + width - 50} {y + height - 36}", "down", "up")
    with open("../include/twotone_options.h", encoding="utf-8") as options:
        if "TT_HAS_PRINT 1" in options.read():
            printing()
    # The context menu: the second row is chosen first, and "Play" is the first entry.
    opens((236, 200, 612, 210), "the context menu", f"move {left + 300} {top + 260}", "right")
    changes(ANSWERS, "Play", *click(330, 278))


structure()
choices()
asking()
user.click(left + 450, top + 60)
at_rest()
user.do("key q ctrl")
assert program.end() == 0
