#!/usr/bin/env python3
"""X without a window manager: what the user writes goes to the window under the pointer, and
nobody tells the windows. Only this one shows a cursor. Usage: drive_cursor.py DOCUMENTS"""
import os
import sys

os.environ["TEST_MANAGER"] = os.environ["TEST_MANAGER_NAME"] = "none" # but we need its user

from desktop import at_rest, Program, Screen, User

user = User()
program = Program(sys.argv[1], DOCUMENTS_TOOL="1")
program.expect("ready\n")
at_rest()


def seen(x, y):
    """The start of the text, and the field of the tool window, with the pointer there."""
    user.do(f"move {x} {y}")
    at_rest()
    screen = Screen()
    return screen.part(4, 90, 100, 40), screen.part(300, 40, 160, 36)


user.click(40, 100)
text, no_field = seen(40, 200)
no_text, field = seen(380, 56)
assert text != no_text, "the cursor of the text has to go"
assert field != no_field, "the tool window has to show one"
assert seen(40, 200) == (text, no_field), "and back"
assert seen(900, 600) == (no_text, no_field), "none, when the letters go elsewhere"
program.process.kill()
print("cursor: all well")
