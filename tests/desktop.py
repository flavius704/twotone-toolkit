"""The desktop a test runs in: Sway, or an X server with a window manager of its own.
with-server.sh started it. Here are its windows, its user and its screen."""
import os
import sys
import time

from programs import clock, comes, processor_time, Program, start, wait_until

if "SWAYSOCK" in os.environ:
    import sway as server
elif "TEST_MANAGER" in os.environ:
    import xdesktop as server
else:
    server = None # a server alone has no windows that one could ask for

MANAGER = os.environ.get("TEST_MANAGER_NAME", "sway")
IS_ALONE = server is None
IS_X = "WAYLAND_DISPLAY" not in os.environ
User = windows = None
if server:
    User, picture, windows = server.User, server.picture, server.windows
    # What a user does with a window by means of the desktop.
    move, resize, focus, close = server.move, server.resize, server.focus, server.close


def window(title):
    return next((w for w in windows() if w.title == title), None)


def at_rest(look=windows, seconds=0.2):
    """Waits until what is seen has been the same for a moment, and returns it. Without look, until
    no window has moved: while Sway rearranges windows, it can lose a click that no person would be
    fast enough to make. A program that waits for a busy processor is not at rest: see Clock."""
    last = look()
    since = clock()
    while clock() - since < seconds:
        time.sleep(0.02)
        now = look()
        if now != last:
            last = now
            since = clock()
    return last


class Screen:
    """The pixels of the whole screen, or of a part of it: x, y, width, height. Who looks often
    takes only the part: a slow computer needs half a second for a whole one."""

    def __init__(self, area=None):
        self.x, self.y = area[:2] if area else (0, 0)
        self.width, self.height, self.pixels = picture(area)

    def black(self, x, y):
        return self.part(x, y, 1, 1)[0][0]

    def part(self, x, y, width, height):
        rows = []
        for row in range(y - self.y, y - self.y + height):
            at = (row * self.width + x - self.x) * 3
            dots = self.pixels[at:at + width * 3]
            rows.append([dots[i:i + 3] == b"\0\0\0" for i in range(0, width * 3, 3)])
        return rows

    def save(self, path):
        with open(path, "wb") as file:
            file.write(b"P6 %d %d 255\n" % (self.width, self.height) + self.pixels)


def black_part(x, y, width, height):
    """Rows of what is black in this part of the screen."""
    return Screen((x, y, width, height)).part(x, y, width, height)


def wait_focused(title, main=None):
    """A new window gets the keyboard by itself, and so does the old one when the new one goes.
    Only in twm the user has to go there with the pointer. If it is a dialog, the twm of NetBSD
    leaves the keyboard with the main window even then, in every program. That is allowed here,
    because our library has to pass the keys on."""
    wait_until(lambda: window(title), f"the window {title}")
    allowed = [title]
    if MANAGER == "twm":
        at_rest()
        server.point_at(window(title))
        allowed.append(main)
    wait_until(lambda: any(w.focused and w.title in allowed for w in windows()),
               f"the keyboard in {title}")


def wait_shown(title):
    """A desktop knows a window a moment before it shows it. Until then, its place is as black
    as the rest of the empty screen."""
    wait_until(lambda: window(title), f"the window {title}")

    def has_paper():
        _, x, y, width, height = window(title)[:5]
        return not all(map(all, Screen().part(x, y, width, min(height, 80))))

    wait_until(has_paper, f"the first picture of {title}")


def open_menu(user, is_seen, place, what, *actions):
    """Does something that opens a menu or a list, and waits until it is seen. Sway may have
    forgotten it: see there. That is not the fault of our program, but only if the X server says
    that one is open, and that its middle is in this place of the screen: x, y, width, height."""
    for _ in range(3):
        user.do(*actions)
        if comes(is_seen, 5):
            return
        if not server.has_forgotten_menu(place):
            break
        print(f"Open in X, but not shown by Sway: {what}. Once more", flush=True)
        user.do("up", "key Escape")
        wait_until(lambda: not server.menus_in_x(), f"the end of {what}")
        at_rest()
    sys.exit(f"Waited in vain: {what}")
