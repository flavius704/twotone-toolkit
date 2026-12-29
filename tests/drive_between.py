#!/usr/bin/env python3
"""Servers that move the keyboard differently from Sway. The events that Sway
would not send are added on the way, see between.py.
Usage: drive_between.py CALCULATOR"""
import os
import signal
import sys
import tempfile
import time

from between import Between
from desktop import Program, User, at_rest, wait_until, windows
import traffic

FILE, HELP = (9, 8), (65, 8) # spots in the titles of the menus
ENTER, LEAVE, KEY = 1, 2, 3 # events of wl_keyboard
user = User()
# The name of a socket must be short, and that of this folder is: see with-server.sh.
work = tempfile.TemporaryDirectory(dir=os.environ["XDG_RUNTIME_DIR"])


class Calculator:
    """With the File menu open, and stopped. Or without a menu, and running."""

    def __init__(self, name, menu=True):
        self.log = os.path.join(work.name, name)
        self.between = Between(self.log + ".socket")
        self.program = Program("sh", "-c", 'WAYLAND_DEBUG=1 exec "$@" 2> "$0"', self.log,
                               sys.argv[1], TT_SCALE="1", WAYLAND_DISPLAY=self.between.path)
        wait_until(windows, "a window")
        at_rest()
        self.move(FILE)
        if not menu:
            return
        user.do("key F10")
        self.file_menu = wait_until(lambda: self.menus() and self.menus()[0], "the File menu")
        time.sleep(0.2)
        self.stop()

    def move(self, spot):
        place = windows()[0]
        x, y = place.x + spot[0], place.y + spot[1]
        user.do(f"move {x + 1} {y}", f"move {x} {y}")

    def messages(self):
        return list(traffic.messages(self.log))

    def menus(self):
        return [traffic.new_object(values) for _, _, name, values in self.messages()
                if name == "get_popup"]

    def keyboard(self):
        return next(traffic.new_object(values) for _, _, name, values in self.messages()
                    if name == "get_keyboard")

    def surface(self, menu=None):
        """The number of the surface of a menu, or of the window."""
        wanted, menu_of = None, {}
        surface_of = {}
        for _, thing, name, values in self.messages():
            if name == "get_xdg_surface":
                surface_of[traffic.new_object(values)] = values[1]
            elif name == "get_popup":
                menu_of[traffic.new_object(values)] = surface_of[thing]
            elif name == "get_toplevel":
                wanted = surface_of[thing]
        return int((menu_of[menu] if menu else wanted).split("#")[1])

    def stop(self):
        os.kill(self.program.process.pid, signal.SIGSTOP)

    def go_on(self, menus=2):
        time.sleep(0.2) # so that everything waits for it at once
        os.kill(self.program.process.pid, signal.SIGCONT)
        wait_until(lambda: len(self.menus()) == menus, "the menu")
        time.sleep(0.4)

    def leave(self):
        self.between.add(self.keyboard(), LEAVE, 0, self.surface())

    def enter(self, menu=None):
        self.between.add(self.keyboard(), ENTER, 0, self.surface(menu), 0)

    def closed(self):
        """Whether the last menu was closed again. Numbers are used again, so only
        what came after it was opened counts."""
        since = max(i for i, each in enumerate(self.messages()) if each[2] == "get_popup")
        return any(sent and name == "destroy" and thing.startswith("xdg_popup#")
                   for sent, thing, name, _ in self.messages()[since + 1:])

    def quit(self):
        self.enter()
        time.sleep(0.1)
        user.do("key Escape", "key q ctrl")
        if self.program.end() != 0:
            sys.exit("The Calculator did not end well")
        self.between.thread.join(5)
        if self.between.thread.is_alive():
            sys.exit("Something still stands between Sway and a program that has ended")


# The server moves the keyboard into the File menu, and in the same moment the
# pointer goes on to Help. Nobody left: Help has to stay open.
calculator = Calculator("into-the-menu")
calculator.move(HELP)
time.sleep(0.1)
calculator.leave()
calculator.enter(calculator.file_menu)
calculator.go_on()
if calculator.closed():
    sys.exit("Help was closed, although the keyboard only went into the menu")
calculator.quit()

# The user really leaves while File is open, and then the pointer goes over Help.
# That is no click and no key: the keyboard is still gone, so Help has to close.
calculator = Calculator("really-gone")
calculator.leave()
time.sleep(0.1)
calculator.move(HELP)
calculator.go_on()
if not calculator.closed():
    sys.exit("Help stays open, although the keyboard is gone")
calculator.quit()

# The keyboard has gone, and then the user clicks on File. A click is a new start:
# the server gives the keyboard back when it likes, and the menu has to stay open.
calculator = Calculator("click", menu=False)
calculator.stop()
calculator.leave()
time.sleep(0.1)
user.do("down", "up")
calculator.go_on(menus=1)
if calculator.closed():
    sys.exit("The menu was closed, although the user has just clicked on it")
calculator.quit()

# The user leaves when the server knows the menu, but has not answered to it yet.
# So the menu is not drawn. It has to close as soon as it is.
calculator = Calculator("before-the-answer", menu=False)
calculator.between.hold_after(calculator.keyboard(), KEY)
user.do("key F10")
wait_until(lambda: len(calculator.menus()) == 1, "the File menu")
time.sleep(0.1)
calculator.leave()
time.sleep(0.1)
if calculator.closed():
    sys.exit("The menu was closed before it was drawn, so this tests nothing")
calculator.between.release()
time.sleep(0.5)
if not calculator.closed():
    sys.exit("The menu stays open, although the keyboard is gone")
calculator.quit()
