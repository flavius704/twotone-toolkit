"""TwoTone in Python, with nothing but ctypes: what the two examples need.

twotone.h describes each function. A function that is not in this file works, too: all take and
return an int, a text or a pointer. Texts are bytes in UTF-8, so call text.encode()."""
import ctypes
import os

API_1 = 1
COLOURS_2 = 2
PRESS, CLOSE, CHANGE, ACTIVATE = 1, 2, 6, 7
KEY_DELETE = 127
CTRL = 2

_library = ctypes.CDLL(os.environ.get("TWOTONE_LIBRARY", "libtwotone.so.0"))
_library.tt_error_text.restype = ctypes.c_char_p
_library.tt_quit.restype = None


class Event(ctypes.Structure):
    """tt_event"""
    _fields_ = [(name, ctypes.c_int32) for name in (
        "type", "window", "item", "key", "modifiers", "x", "y", "fd", "age", "value")] + [
        ("reserved", ctypes.c_int32 * 6)]


def call(name, *values):
    """call("tt_window", "Title", COLOURS_2). A negative result is an error."""
    values = [value.encode() if isinstance(value, str) else value for value in values]
    result = getattr(_library, name)(*values)
    if isinstance(result, int) and result < 0:
        raise RuntimeError(f"{name}: {_library.tt_error_text(result).decode()}")
    return result


def text_of(item):
    size = call("tt_text", item, None, 0) + 1
    buffer = ctypes.create_string_buffer(size)
    call("tt_text", item, buffer, size)
    return buffer.value.decode()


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
    found = (ctypes.c_int * 8)()
    return found[:call("tt_descriptors", found, len(found))]
