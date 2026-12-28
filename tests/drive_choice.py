#!/usr/bin/env python3
"""Which server is used, when both are there: HANDOFF section 4.
Usage: drive_choice.py PROGRAM (with-server.sh xwayland)"""
import os
import sys

from sway import Program, swaymsg, wait_until, window

WAYLAND, X = os.environ["TEST_WAYLAND"], os.environ["DISPLAY"]


def used(**environment):
    for name in ("WAYLAND_DISPLAY", "DISPLAY", "TT_BACKEND"):
        os.environ.pop(name, None)
    program = Program(sys.argv[1], "Choice", **environment)
    # A program that finds no server ends; one that finds it shows a window.
    wait_until(lambda: window("Choice") or program.process.poll() is not None, "a decision")
    found = window("Choice")
    if found is None:
        assert "No X or Wayland server" in program.read(), program.output
        return None
    swaymsg('[title="Choice"]', "kill")
    assert program.end() == 0
    wait_until(lambda: window("Choice") is None, "the window to go")
    return found.shell


for expected, environment in (
        ("xdg_shell", dict(WAYLAND_DISPLAY=WAYLAND, DISPLAY=X)),
        ("xdg_shell", dict(WAYLAND_DISPLAY=WAYLAND)),
        ("xwayland", dict(DISPLAY=X)),
        ("xwayland", dict(WAYLAND_DISPLAY=WAYLAND, DISPLAY=X, TT_BACKEND="x")),
        ("xdg_shell", dict(WAYLAND_DISPLAY=WAYLAND, DISPLAY=X, TT_BACKEND="wayland")),
        ("xdg_shell", dict(WAYLAND_DISPLAY=WAYLAND, DISPLAY=X, TT_BACKEND="")),
        # The first choice cannot connect: try the other, unless it was forced.
        ("xwayland", dict(WAYLAND_DISPLAY="nowhere", DISPLAY=X)),
        (None, dict(WAYLAND_DISPLAY="nowhere", DISPLAY=X, TT_BACKEND="wayland")),
        (None, dict(WAYLAND_DISPLAY=WAYLAND, DISPLAY=":999", TT_BACKEND="x")),
        (None, dict(WAYLAND_DISPLAY="nowhere", DISPLAY=":999"))):
    result = used(**environment)
    assert result == expected, f"{environment}: {result} instead of {expected}"
