"""As much of Xlib as the tests need to look at windows, whoever made them."""
import ctypes
import ctypes.util
import sys

INTEGER, LONG, NUMBER, POINTER = ctypes.c_int, ctypes.c_long, ctypes.c_ulong, ctypes.c_void_p
ALL_PLANES, Z_PIXMAP = NUMBER(-1), 2


def library(name):
    found = ctypes.util.find_library(name)
    if not found:
        sys.exit(f"lib{name} is not installed")
    return ctypes.CDLL(found)


class XAttributes(ctypes.Structure):
    """XWindowAttributes"""
    _fields_ = [(name, ctypes.c_int) for name in ("x", "y", "width", "height", "border", "depth")]
    _fields_ += [("visual", ctypes.c_void_p), ("root", ctypes.c_ulong)]
    _fields_ += [(name, ctypes.c_int) for name in ("kind", "bits", "place", "store")]
    _fields_ += [("planes", ctypes.c_ulong), ("pixel", ctypes.c_ulong), ("under", ctypes.c_int),
                 ("colours", ctypes.c_ulong), ("installed", ctypes.c_int), ("state", ctypes.c_int),
                 ("all", ctypes.c_long), ("ours", ctypes.c_long), ("not_up", ctypes.c_long),
                 ("override_redirect", ctypes.c_int), ("screen", ctypes.c_void_p)]


class XImage(ctypes.Structure):
    _fields_ = [(name, INTEGER) for name in ("width", "height", "offset", "format")]
    _fields_ += [("data", POINTER)]
    _fields_ += [(name, INTEGER) for name in ("byte_order", "unit", "bit_order", "pad", "depth",
                                              "bytes_per_line", "bits_per_pixel")]


# A window may go while we ask for it. That is no reason to end. Xlib has one of these for the
# whole process, so it has to stay when a connection is closed.
ignore = ctypes.CFUNCTYPE(INTEGER, POINTER, POINTER)(lambda *_: 0)


class Display:
    def __init__(self):
        self.x = x = library("X11")
        for function in (x.XRootWindow, x.XInternAtom, x.XStringToKeysym, x.XkbKeycodeToKeysym,
                         x.XCreateSimpleWindow, x.XGetSelectionOwner):
            function.restype = NUMBER
        x.XOpenDisplay.restype = POINTER
        x.XGetImage.restype = ctypes.POINTER(XImage)
        x.XCreateSimpleWindow.argtypes = [POINTER, NUMBER, *[INTEGER] * 5, NUMBER, NUMBER]
        x.XSetErrorHandler(ignore)
        self.display = POINTER(x.XOpenDisplay(None))
        if not self.display:
            sys.exit("No connection to the X server")
        self.root = NUMBER(x.XRootWindow(self.display, 0))

    def close(self):
        self.x.XCloseDisplay(self.display)

    def sync(self):
        self.x.XSync(self.display, 0)

    def atom(self, name):
        return NUMBER(self.x.XInternAtom(self.display, name.encode(), 0))

    def children(self, window):
        root, parent = NUMBER(), NUMBER()
        found, count = ctypes.POINTER(NUMBER)(), ctypes.c_uint()
        if not self.x.XQueryTree(self.display, window, ctypes.byref(root), ctypes.byref(parent),
                                 ctypes.byref(found), ctypes.byref(count)):
            return []
        numbers = [NUMBER(found[i]) for i in range(count.value)]
        if found:
            self.x.XFree(found)
        return numbers

    def attributes(self, window):
        """None if it is gone, or not to be seen."""
        about = XAttributes()
        if self.x.XGetWindowAttributes(self.display, window, ctypes.byref(about)) and \
                about.state == 2:
            return about
        return None

    def property(self, window, name):
        """Its bytes, or its whole numbers."""
        kind, size, count, rest = NUMBER(), INTEGER(), NUMBER(), NUMBER()
        data = POINTER()
        self.x.XGetWindowProperty(self.display, window, self.atom(name), LONG(0), LONG(1000), 0,
                                  NUMBER(0), *map(ctypes.byref, (kind, size, count, rest, data)))
        if not data:
            return None
        if size.value == 32: # in Xlib that is a long, whatever its size
            value = ctypes.cast(data, ctypes.POINTER(NUMBER))[:count.value]
        else:
            value = ctypes.string_at(data, count.value)
        self.x.XFree(data)
        return value

    def owner(self, selection):
        """The number of the window that has the clipboard, 0 if none has it."""
        return self.x.XGetSelectionOwner(self.display, self.atom(selection))

    def title(self, window):
        name = self.property(window, "_NET_WM_NAME") or self.property(window, "WM_NAME") or b""
        return name.decode("utf-8", "replace")

    def holds_button(self):
        """Whether the left button is down, as far as the server knows."""
        windows, places, state = (NUMBER(), NUMBER()), [INTEGER() for _ in range(4)], INTEGER()
        self.x.XQueryPointer(self.display, self.root, *map(ctypes.byref, (*windows, *places,
                                                                          state)))
        return bool(state.value & 1 << 8)

    def picture(self, window, area=None):
        """Of a window, or of a part of it: x, y, width, height. Three bytes for each pixel. None if
        the window is gone."""
        if area is None:
            about = self.attributes(window)
            if about is None:
                return None
            area = 0, 0, about.width, about.height
        x, y, width, height = area
        image = self.x.XGetImage(self.display, window, x, y, width, height, ALL_PLANES, Z_PIXMAP)
        if not image:
            return None
        about = image.contents
        assert about.bits_per_pixel == 32 and about.bytes_per_line == width * 4
        four = ctypes.string_at(about.data, width * height * 4)
        three = bytearray(width * height * 3)
        for to, colour in enumerate((1, 2, 3) if about.byte_order else (2, 1, 0)):
            three[to::3] = four[colour::4]
        self.x.XFree(POINTER(about.data))
        self.x.XFree(image)
        return width, height, bytes(three)

    def open_window(self):
        self.x.XMapWindow(self.display, self.x.XCreateSimpleWindow(
            self.display, self.root, 0, 0, 9, 9, 0, 0, 0))
        self.sync()
