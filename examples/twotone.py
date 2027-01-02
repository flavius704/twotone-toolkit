"""TwoTone in Python, with nothing but ctypes. Copy this file beside your program.

call("tt_window", "Title", COLOURS_2) calls any function of the manual. A text can be a str or
bytes, and None is NULL. The constants have their names from the manual without TT_."""
import ctypes
import os

API_1 = 1

COLOURS_FULL = 0
COLOURS_2 = 2
COLOURS_16 = 16
COLOURS_256 = 256

EVENT_PRESS = 1
EVENT_CLOSE = 2
EVENT_KEY = 3
EVENT_WAKE = 4
EVENT_DESCRIPTOR = 5
EVENT_CHANGE = 6
EVENT_ACTIVATE = 7
EVENT_SORT = 8
EVENT_SIZE = 9
EVENT_ANSWER = 10
EVENT_LOADED = 11
EVENT_CURSOR = 12
EVENT_TAB_CLOSE = 13
EVENT_TAB_NEW = 14
EVENT_HANDED = 15
EVENT_PAPER = 16
EVENT_PAGE = 17
EVENT_PRINTED = 18
EVENT_FULLSCREEN = 19
EVENT_POINTER = 20
EVENT_WHEEL = 21
EVENT_WANTED = 22
EVENT_OFFER_OVER = 23

KEY_BACKSPACE = 8
KEY_TAB = 9
KEY_ENTER = 13
KEY_ESCAPE = 27
KEY_DELETE = 127
KEY_LEFT = 0x110001
KEY_RIGHT = 0x110002
KEY_UP = 0x110003
KEY_DOWN = 0x110004
KEY_HOME = 0x110005
KEY_END = 0x110006
KEY_PAGE_UP = 0x110007
KEY_PAGE_DOWN = 0x110008
KEY_INSERT = 0x110009
KEY_MENU = 0x11000A
KEY_F1 = 0x110101

SHIFT = 1
CTRL = 2
ALT = 4

ERROR_NOT_STARTED = -1
ERROR_VERSION = -2
ERROR_NO_SERVER = -3
ERROR_SERVER_LOST = -4
ERROR_MEMORY = -5
ERROR_HANDLE = -6
ERROR_VALUE = -7
ERROR_NOT_SUPPORTED = -8
ERROR_SYSTEM = -9
ERROR_STARTED = -10
ERROR_FULL = -11
ERROR_COLOURS = -12

COLUMN_RIGHT = 1
COLUMN_SORT_TEXT = 2
COLUMN_SORT_NUMBER = 4
COLUMN_SORT_OWN = 8

PICTURE_BITS = 1
PICTURE_RGB = 2
PICTURE_PHOTO = 3
POINTER_MOVE = 1
POINTER_PRESS = 2
POINTER_DRAG = 3
POINTER_RELEASE = 4
WHEEL_NOTCH = 60
SYMBOL_NONE = 0
SYMBOL_PREVIOUS = 1
SYMBOL_NEXT = 2
SYMBOL_FULLSCREEN = 3
SYMBOL_BEFORE = 0
SYMBOL_AFTER = 1
SYMBOL_ALONE = 2

COLOUR_OF_USER = -1

EDIT_UNDO = 1
EDIT_REDO = 2
EDIT_CUT = 4
EDIT_COPY = 8
EDIT_PASTE = 16
EDIT_DELETE = 32
EDIT_SELECT_ALL = 64

LINES_LF = 1
LINES_CRLF = 2

TABS_CLOSE = 1
TABS_NEW = 2
TABS_HIDE_ONE = 4

FONT_SAME_WIDTH = 1

PRINT_SELECTION = 1

DRAW_FILLED = -1

FILE_OPEN = 1
FILE_SAVE = 2
FILE_FOLDER = 3

_library = ctypes.CDLL(os.environ.get("TWOTONE_LIBRARY", "libtwotone.so.0"))
_library.tt_error_text.restype = ctypes.c_char_p
_library.tt_quit.restype = None
# A place in a text can be larger than an int.
_library.tt_select.argtypes = ctypes.c_int, ctypes.c_int64, ctypes.c_int64
_library.tt_go_to_line.argtypes = ctypes.c_int, ctypes.c_int64
_library.tt_text_part.argtypes = ctypes.c_int, ctypes.c_int64, ctypes.c_void_p, ctypes.c_int


class Event(ctypes.Structure):
    """tt_event"""
    _fields_ = [(name, ctypes.c_int32) for name in (
        "type", "window", "item", "key", "modifiers", "x", "y", "fd", "age", "value")] + [
        ("reserved", ctypes.c_int32 * 6)]


class TextInfo(ctypes.Structure):
    """tt_text_info"""
    _fields_ = [(name, ctypes.c_int64) for name in (
        "length", "cursor", "from_", "to", "line", "column", "lines", "invalid")] + [
        (name, ctypes.c_int32) for name in (
            "possible", "changed", "line_ending", "mixed", "loading")] + [
        ("reserved", ctypes.c_int32 * 7)]


class Range(ctypes.Structure):
    """tt_range"""
    _fields_ = [("from_", ctypes.c_int64), ("to", ctypes.c_int64)]


class PaperInfo(ctypes.Structure):
    """tt_paper_info"""
    _fields_ = [(name, ctypes.c_int32) for name in (
        "width", "height", "real_width", "real_height", "selection")] + [
        ("reserved", ctypes.c_int32 * 11)]


class Error(Exception):
    def __init__(self, name, number):
        super().__init__(f"{name}: {_library.tt_error_text(number).decode()}")
        self.number = number  # one of ERROR_...


def call(name, *values):
    """Any function. A negative result becomes an exception."""
    values = [value.encode("utf-8", "surrogateescape") if isinstance(value, str) else value for value in values]
    result = getattr(_library, name)(*values)
    if isinstance(result, int) and result < 0:
        raise Error(name, result)
    return result


def text_of(item):
    return _copied("tt_text", item)


def answer_of(question):
    """A line or a path. open() takes the path as it is, also if it is not UTF-8."""
    return _copied("tt_answer", question)


def cell_of(item, entry, column=0):
    return _copied("tt_cell", item, entry, column)


def _copied(name, *place):
    size = call(name, *place, None, 0) + 1
    buffer = ctypes.create_string_buffer(size)
    call(name, *place, buffer, size)
    return buffer.value.decode("utf-8", "surrogateescape")


def text_state(area):
    info = TextInfo()
    call("tt_text_state", area, ctypes.byref(info))
    return info


def text_part(area, start, size=65536):
    """Bytes, b"" at the end."""
    buffer = ctypes.create_string_buffer(size)
    count = call("tt_text_part", area, start, buffer, size)
    return buffer.raw[:count]


def replace(area, places, text):
    """places: pairs of numbers, from and to."""
    call("tt_replace", area, (Range * len(places))(*places), len(places), text)


def hand_over(program, files=(), wait=False):
    """True if another copy of the program has the files now."""
    paths = (ctypes.c_char_p * len(files))(*map(os.fsencode, files))
    return call("tt_hand_over", program, paths, len(files), wait) == 1


def handed_files(event):
    return [_copied("tt_handed", event.item, number) for number in range(event.value)]


def value_of(item):
    value = ctypes.c_int()
    call("tt_value", item, ctypes.byref(value))
    return value.value


def wait(milliseconds=-1):
    """The next event, or None when the time is over."""
    event = Event()
    return event if call("tt_wait", ctypes.byref(event), milliseconds) else None


def descriptors():
    """For a program with its own event loop."""
    found = (ctypes.c_int * call("tt_descriptors", None, 0))()
    return found[:call("tt_descriptors", found, len(found))]
