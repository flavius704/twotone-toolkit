"""The headless Sway that with-server.sh started: its windows, its user, its screen."""
import json
import os
import subprocess
import sys
import time

import programs
from programs import Window, start, wait_until

INJECT = os.environ.get("TEST_INJECT", "./inject")
IS_XWAYLAND = "WAYLAND_DISPLAY" not in os.environ


def swaymsg(*words):
    return subprocess.run(["swaymsg", *words], capture_output=True, text=True).stdout


def border(title):
    """What Sway draws around this window."""
    def walk(node):
        if node.get("shell") and node["name"] == title:
            return node["border"]
        inner = node.get("nodes", []) + node.get("floating_nodes", [])
        return next((found for found in map(walk, inner) if found), None)

    return walk(json.loads(swaymsg("-t", "get_tree")))


def windows():
    found = []

    def walk(node):
        # Not by its process: Sway does not know that of X programs on every system.
        if node.get("shell") and node.get("type") in ("con", "floating_con"):
            # The part the program draws, without a title bar from Sway.
            box, inside = node["rect"], node["window_rect"]
            found.append(Window(node["name"], box["x"] + inside["x"], box["y"] + inside["y"],
                                inside["width"], inside["height"], node["focused"],
                                node["shell"], node.get("app_id") or
                                node.get("window_properties", {}).get("class"), node["id"]))
        for child in node.get("nodes", []) + node.get("floating_nodes", []):
            walk(child)

    walk(json.loads(swaymsg("-t", "get_tree")))
    return found


def move(window, x, y):
    swaymsg(f"[con_id={window.id}]", "move", "position", str(x), str(y))


def resize(window, width, height):
    swaymsg(f"[con_id={window.id}]", "resize", "set", f"{width} px", f"{height} px")


def focus(window):
    swaymsg(f"[con_id={window.id}]", "focus")


def close(window):
    swaymsg(f"[con_id={window.id}]", "kill")


def picture(area=None):
    """Of the screen, or of a part of it: x, y, width, height. Three bytes for each pixel."""
    place = ["-g", "{},{} {}x{}".format(*area)] if area else []
    env = dict(os.environ, WAYLAND_DISPLAY=os.environ["TEST_WAYLAND"])
    data = subprocess.run(["grim", "-t", "ppm", *place, "-"], capture_output=True, env=env,
                          check=True).stdout
    kind, width, height, _ = data[:40].split(maxsplit=4)[:4]
    assert kind == b"P6"
    width, height = int(width), int(height)
    return width, height, data[len(data) - width * height * 3:]


class User:
    def __init__(self, **keyboard):
        self.process = start([INJECT], stdin=subprocess.PIPE, env=dict(os.environ, **keyboard))
        assert self.process.stdout.readline() == "ok\n"

    def do(self, *lines):
        for line in lines:
            self.process.stdin.write(line + "\n")
            self.process.stdin.flush()
            if self.process.stdout.readline() != "ok\n":
                sys.exit(f"inject failed at: {line}")

    def click(self, x, y):
        self.do(f"move {x} {y}", "down", "up")


def menus_in_x():
    """The place of each one, by the number of its window."""
    display = xlib.Display()
    found = [(each.value, display.attributes(each)) for each in display.children(display.root)]
    display.close()
    return {number: (about.x, about.y, about.width, about.height) for number, about in found
            if about and about.override_redirect and about.width > 10}


def gives_to_x(selection):
    """Whether X programs get this clipboard from Sway, and no longer from one of them."""
    display = xlib.Display()
    owner = display.owner(selection)
    manager = display.property(display.root, "_NET_SUPPORTING_WM_CHECK")
    display.close()
    # Windows of one program have numbers that differ only in the lower bits.
    return owner != 0 and bool(manager) and (owner ^ manager[0]) < 1 << 18


def is_drawn_in_x(number):
    """Whether the program has drawn this window. If not, it is the program's fault that nobody
    sees it, and not Sway's."""
    display = xlib.Display()
    found = display.picture(xlib.NUMBER(number))
    display.close()
    return found is not None and found[2] != found[2][:3] * (found[0] * found[1])


def has_forgotten_menu(place):
    """Whether X has a menu with its middle in this place of the screen."""
    return IS_XWAYLAND and any(place[0] <= x + width // 2 < place[0] + place[2] and
                               place[1] <= y + height // 2 < place[1] + place[3] and
                               is_drawn_in_x(number)
                               for number, (x, y, width, height) in menus_in_x().items())


def has_stuck_button():
    """Whether X takes the left button for held. To ask when nobody holds it. Sway can lose the
    release after a press that closed a menu, and then X can drop the next press:
    docs/known-limits.md."""
    if not IS_XWAYLAND:
        return False
    display = xlib.Display()
    is_held = display.holds_button()
    display.close()
    return is_held


def show_what_sway_forgot():
    """If Sway is slow, it sometimes never shows a window of X that is there, whichever program
    it belongs to: docs/known-limits.md."""
    known = [each.title for each in windows()]
    display = xlib.Display()
    for each in display.children(display.root):
        about = display.attributes(each)
        title = display.title(each)
        if about and not about.override_redirect and title and title not in known:
            print(f"Open in X, but not shown by Sway: {title!r}. Once more", flush=True)
            for change in (display.x.XUnmapWindow, display.x.XMapWindow):
                change(display.display, each)
                display.sync()
    display.close()


def wait_for_manager():
    """Sway does not take over a window of X that is older than its own part for X, whichever
    program made it. So the tests wait for that part, as they wait for the server. No sign of
    it comes late enough: this opens windows until Sway lists one."""
    display = xlib.Display()

    def shows_one():
        display.open_window()
        time.sleep(0.1)
        return windows()

    wait_until(shows_one, "a window manager for X")
    display.close()
    wait_until(lambda: not windows(), "the end of the first windows")


if IS_XWAYLAND:
    import xlib
    wait_for_manager()
    programs.when_late = show_what_sway_forgot
