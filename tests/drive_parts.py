#!/usr/bin/env python3
"""Uses the Parts sampler on Sway with a real pointer, wheel and keyboard.
Usage: drive_parts.py PROGRAM"""
import os
import sys
import tempfile

from desktop import at_rest, open_menu, Program, Screen, User, wait_shown, wait_until, window

user = User()
program = Program(sys.argv[1])
TITLE = "TwoTone Parts (Sampler)"
wait_shown(TITLE)
wait_until(lambda: window(TITLE)[3:5] == (900, 716), f"its size: {window(TITLE)}")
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


def opens(area, what, *actions):
    """The same, if a menu or a list opens there."""
    at_rest()
    before = part(*area)
    open_menu(user, lambda: part(*area) != before,
              (left + area[0], top + area[1], area[2], area[3]), what, *actions)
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


def printing(answers):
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
        changes(answers, "where it was printed", "key Return")
        assert os.listdir(folder) == ["p.pdf"]
        with open(path, "rb") as file:
            text = file.read()
        assert text.startswith(b"%PDF-") and b"/Count 3" in text and b"Page 3 of 3" in text
        if len(sys.argv) > 2:
            with open(sys.argv[2], "wb") as file:
                file.write(text)
    wait_until(lambda: not window('Print "Parts Sampler"'), "the end of the print window")


def asking():
    answers = (232, 470, 600, 170)
    user.do(*click(462, 70))
    at_rest()
    for how in ("key Return", "key Escape"):
        user.do(*click(100, 174))
        wait_until(lambda: window("Message") and window("Message")[5], "the message")
        changes(answers, "its answer", how)
        wait_until(lambda: not window("Message"), "the end of the message")
    user.do(*click(100, 230))
    wait_until(lambda: window("Name of the copy") and window("Name of the copy")[5], "the line")
    changes(answers, "the line that was typed", "key a", "key b", "key Return")
    # A folder that every system has. The chooser closes itself after the answer.
    user.do(*click(100, 398))
    wait_until(lambda: window("Choose a folder") and window("Choose a folder")[5], "the chooser")
    at_rest()
    x, y, width, height = window("Choose a folder")[1:5]
    user.click(x + 300, y + 34)
    user.do("key a ctrl", "key slash", "key u", "key s", "key r", "key Return")
    at_rest()
    changes(answers, "the folder", f"move {x + width - 51} {y + height - 36}",
            f"move {x + width - 50} {y + height - 36}", "down", "up")
    wait_until(lambda: not window("Choose a folder"), "the end of the chooser")
    with open("../include/twotone_options.h", encoding="utf-8") as options:
        if "TT_HAS_PRINT 1" in options.read():
            printing(answers)
    # The context menu: the second row is chosen first, and "Play" is the first entry.
    opens((236, 200, 612, 210), "the context menu", f"move {left + 300} {top + 260}", "right")
    changes(answers, "Play", *click(330, 278))


structure()
choices()
asking()
user.click(left + 450, top + 60)
at_rest()
user.do("key q ctrl")
assert program.end() == 0
