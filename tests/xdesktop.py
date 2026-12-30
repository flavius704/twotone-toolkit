"""An X server without a screen (Xvfb) and a window manager, both started by with-server.sh. The
user is XTEST, a part of every X server that was made for tests."""
import ctypes
import os
import subprocess
import sys
import time

import xlib
from programs import wait_until, Window
from xlib import INTEGER, LONG, NUMBER, POINTER

MANAGER = os.environ["TEST_MANAGER_NAME"]
MODIFIERS = {"ctrl": "Control_L", "alt": "Alt_L", "shift": "Shift_L", "level3": "ISO_Level3_Shift"}
BUTTONS = {"down": 1, "up": 1, "middle": 2, "right": 3}
ALL_PLANES, Z_PIXMAP, POINTER_ROOT = NUMBER(-1), 2, 1

d = xlib.Display()
xtest = xlib.library("Xtst")


class XImage(ctypes.Structure):
    _fields_ = [(name, INTEGER) for name in ("width", "height", "offset", "format")]
    _fields_ += [("data", POINTER)]
    _fields_ += [(name, INTEGER) for name in ("byte_order", "unit", "bit_order", "pad", "depth",
                                              "bytes_per_line", "bits_per_pixel")]


class XClientMessage(ctypes.Structure):
    _fields_ = [("type", INTEGER), ("serial", NUMBER), ("sent", INTEGER), ("display", POINTER),
                ("window", NUMBER), ("message", NUMBER), ("format", INTEGER), ("data", LONG * 5),
                ("rest", LONG * 24)] # an XEvent has room for 24 of them


d.x.XGetImage.restype = ctypes.POINTER(XImage)


def programs_window(window, depth=3):
    """The window manager puts a frame around it, and a mark on it: WM_STATE."""
    if d.attributes(window) is None:
        return None
    if (d.property(window, "WM_STATE") or [0])[0] == 1:
        return window
    found = [programs_window(each, depth - 1) for each in d.children(window)] if depth else []
    return next(filter(None, found), None)


def frame_with_keyboard():
    """Or the window itself: the number X gives. If the keyboard is wherever the pointer is, as
    for a dialog in twm, it is the frame below the pointer."""
    active, unused, root, child = NUMBER(), INTEGER(), NUMBER(), NUMBER()
    d.x.XGetInputFocus(d.display, ctypes.byref(active), ctypes.byref(unused))
    if active.value != POINTER_ROOT:
        return active.value
    places = [INTEGER() for _ in range(5)]
    d.x.XQueryPointer(d.display, d.root, *map(ctypes.byref, (root, child, *places)))
    return child.value


def windows():
    """The one in front is the last."""
    found = []
    active = frame_with_keyboard()
    for frame in d.children(d.root):
        inside = programs_window(frame)
        about = inside and d.attributes(inside)
        x, y, child = INTEGER(), INTEGER(), NUMBER()
        if about and d.x.XTranslateCoordinates(d.display, inside, d.root, 0, 0,
                                               *map(ctypes.byref, (x, y, child))):
            kind = (d.property(inside, "WM_CLASS") or b"\0\0").split(b"\0")[1].decode()
            found.append(Window(d.title(inside), x.value, y.value, about.width, about.height,
                                active in (frame.value, inside.value), "x", kind, inside.value))
    return found


def is_dialog_of(window, main):
    """All three hints that say so. Not every window manager shows each of them."""
    def has(name, value):
        return value in (d.property(NUMBER(window.id), name) or [])

    return has("WM_TRANSIENT_FOR", main.id) and \
        has("_NET_WM_WINDOW_TYPE", d.atom("_NET_WM_WINDOW_TYPE_DIALOG").value) and \
        has("_NET_WM_STATE", d.atom("_NET_WM_STATE_MODAL").value)


def tell(window, to, message, *numbers):
    event = XClientMessage(type=33, window=window.id, message=d.atom(message), format=32)
    event.data[:len(numbers)] = numbers
    # To the root window: as every program asks a window manager.
    mask = 0 if to != d.root else 1 << 19 | 1 << 20
    d.x.XSendEvent(d.display, to, 0, LONG(mask), ctypes.byref(event))
    d.sync()


def now(window):
    return next((each for each in windows() if each.id == window.id), None)


def move(window, x, y):
    """What the program draws comes to this place, whatever frame is around it."""
    d.x.XMoveWindow(d.display, NUMBER(window.id), x, y)
    d.sync()
    time.sleep(0.1)
    after = now(window)
    d.x.XMoveWindow(d.display, NUMBER(window.id), 2 * x - after.x, 2 * y - after.y)
    d.sync()
    wait_until(lambda: now(window)[1:3] == (x, y), f"the window at {x}, {y}: {now(window)}")


def resize(window, width, height):
    d.x.XResizeWindow(d.display, NUMBER(window.id), width, height)
    d.sync()


def move_pointer(x, y):
    xtest.XTestFakeMotionEvent(d.display, -1, x, y, NUMBER(0))
    d.sync()


def point_at(window):
    for step in (1, 2):
        move_pointer(window.x + step, window.y + step)


def focus(window):
    if MANAGER == "twm": # the keyboard goes where the pointer is
        point_at(window)
    else:
        tell(window, d.root, "_NET_ACTIVE_WINDOW", 2, 0, 0) # 2: the user wants it
    # The window manager does it when it likes. A key that is sent before goes to the old window.
    wait_until(lambda: now(window).focused, f"the keyboard in {window.title}")


def close(window):
    if MANAGER == "twm": # its own way is a menu; what the program gets from it is this
        tell(window, NUMBER(window.id), "WM_PROTOCOLS", d.atom("WM_DELETE_WINDOW").value, 0)
    else:
        tell(window, d.root, "_NET_CLOSE_WINDOW", 0, 2)


def picture(area=None):
    """Of the screen, or of a part of it: x, y, width, height. Three bytes for each pixel."""
    x, y, width, height = area or (0, 0, *(d.attributes(d.root).width, d.attributes(d.root).height))
    image = d.x.XGetImage(d.display, d.root, x, y, width, height, ALL_PLANES, Z_PIXMAP)
    about = image.contents
    assert about.bits_per_pixel == 32 and about.bytes_per_line == width * 4
    four = ctypes.string_at(about.data, width * height * 4)
    three = bytearray(width * height * 3)
    for to, colour in enumerate((1, 2, 3) if about.byte_order else (2, 1, 0)):
        three[to::3] = four[colour::4]
    d.x.XFree(POINTER(about.data))
    d.x.XFree(image)
    return width, height, bytes(three)


def has_forgotten_menu(_):
    return False


class User:
    def __init__(self, XKB_DEFAULT_LAYOUT=None, XKB_DEFAULT_OPTIONS=""):
        """With the variables that xkbcommon knows, and the usual keyboard of inject.c."""
        layout = ["-layout", XKB_DEFAULT_LAYOUT or "us",
                  "-variant", "" if XKB_DEFAULT_LAYOUT else "altgr-intl"]
        subprocess.run(["setxkbmap", *layout, "-option", "", "-option", XKB_DEFAULT_OPTIONS],
                       check=True)
        self.keys = self.read_keys()

    @staticmethod
    def read_keys():
        """The name of each letter: where it is, without shift if possible."""
        fresh = xlib.Display()
        first, last = INTEGER(), INTEGER()
        fresh.x.XDisplayKeycodes(fresh.display, ctypes.byref(first), ctypes.byref(last))
        keys = {}
        for level in range(4):
            for code in range(first.value, last.value + 1):
                symbol = fresh.x.XkbKeycodeToKeysym(fresh.display, ctypes.c_ubyte(code), 0, level)
                keys.setdefault(symbol, (code, level))
        fresh.close()
        return keys

    def find(self, name):
        symbol = d.x.XStringToKeysym(name.encode())
        if symbol not in self.keys:
            sys.exit(f"This keyboard has no {name}")
        return self.keys[symbol]

    def press(self, name, down):
        xtest.XTestFakeKeyEvent(d.display, self.find(name)[0], down, NUMBER(0))

    def key(self, name, *modifiers):
        level = self.find(name)[1]
        # The numbers of the number pad need Num Lock, not Shift.
        is_number = level == 1 and name.startswith("KP_")
        held = [] if is_number else [MODIFIERS["shift"]] * (level & 1) + \
            [MODIFIERS["level3"]] * (level >> 1)
        held += [MODIFIERS[each] for each in modifiers if MODIFIERS[each] not in held]
        lock = ["Num_Lock"] * is_number
        for each, down in [(each, down) for each in lock for down in (1, 0)] + \
                [(each, 1) for each in held] + [(name, 1), (name, 0)] + \
                [(each, 0) for each in reversed(held)] + \
                [(each, down) for each in lock for down in (1, 0)]:
            self.press(each, down)

    @staticmethod
    def button(number, *ways):
        for down in ways:
            xtest.XTestFakeButtonEvent(d.display, number, down, NUMBER(0))
        if MANAGER == "icewm":
            # It holds every click back for a moment to look at it, but not the keys. So a key
            # right after a click arrives before it, in every program. No hand is that fast.
            d.sync()
            time.sleep(0.03)

    def do(self, *lines):
        for line in lines:
            what, *words = line.split()
            if what == "move":
                move_pointer(*map(int, words))
            elif what in ("down", "up"):
                self.button(1, what == "down")
            elif what in BUTTONS:
                self.button(BUTTONS[what], 1, 0)
            elif what == "wheel": # steps, down is positive
                for _ in range(abs(int(words[0]))):
                    self.button(5 if int(words[0]) > 0 else 4, 1, 0)
            elif what in ("keydown", "keyup"):
                self.press(words[0], what == "keydown")
            elif what == "key":
                self.key(*words)
            else:
                sys.exit(f"The user does not know: {line}")
            d.sync()

    def click(self, x, y):
        self.do(f"move {x} {y}", "down", "up")


def wait_for_manager():
    def shows_one():
        opener.open_window()
        time.sleep(0.05)
        return windows()

    opener = xlib.Display()
    wait_until(shows_one, f"the window manager {MANAGER}")
    opener.close()
    wait_until(lambda: not windows(), "the end of the first windows")


if MANAGER != "none":
    wait_for_manager()
