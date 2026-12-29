"""Drives a program in the headless Sway that with-server.sh started: finds its
windows, moves the pointer, presses keys, and takes pictures of the screen."""
import atexit
import ctypes
import ctypes.util
import json
import os
import signal
import subprocess
import sys
import time
from collections import namedtuple

INJECT = os.environ.get("TEST_INJECT", "./inject")
IS_XWAYLAND = "SWAYSOCK" in os.environ and "WAYLAND_DISPLAY" not in os.environ


def swaymsg(*words):
    return subprocess.run(["swaymsg", *words], capture_output=True, text=True).stdout


class Clock:
    """Seconds, without those in which one of our programs was ready to work, but all
    processors were busy with others. Otherwise a test would fail because of what else the
    computer has to do. A program that hangs is not ready to work, so that is noticed."""

    def __init__(self):
        self.last = time.monotonic()
        self.seconds = 0.0
        self.waited = {}
        self.servers = []
        self.looked = 0.0

    def processes(self):
        """Us, the programs, Sway, and Xwayland as soon as Sway has started it."""
        if len(self.servers) < 2 and self.last - self.looked > 0.5:
            self.looked = self.last
            server = os.environ.get("TEST_SERVER", "")
            self.servers = subprocess.run(["pgrep", "-P", server], capture_output=True,
                                          text=True).stdout.split() + [server]
        return ["self", *self.servers, *(str(process.pid) for process in started)]

    def __call__(self):
        longest = 0
        for process in self.processes():
            try:
                with open(f"/proc/{process}/schedstat") as file:
                    waited = int(file.read().split()[1])
            except (OSError, IndexError):  # it has ended, or this system does not say
                continue
            longest = max(longest, waited - self.waited.get(process, waited))
            self.waited[process] = waited
        now = time.monotonic()
        self.seconds += max(0.0, now - self.last - longest / 1e9)
        self.last = now
        return self.seconds


def processor_time(process):
    """How long it has worked, in seconds. None if it has ended."""
    try:
        with open(f"/proc/{process}/schedstat") as file:
            return int(file.read().split()[0]) / 1e9
    except OSError:  # it has ended, or this system has no such file
        pass
    seconds = 0.0
    answer = subprocess.run(["ps", "-o", "time=", "-p", str(process)], capture_output=True,
                            text=True).stdout.strip()
    for part in answer.replace("-", ":").split(":"):
        seconds = seconds * 60 + float(part or 0)
    return seconds if answer else None


def comes(condition, seconds):
    start = clock()
    help_at = start + seconds / 2 if IS_XWAYLAND else None
    while clock() < start + seconds:
        value = condition()
        if value:
            return value
        if help_at and clock() > help_at:
            help_at = None
            show_what_sway_forgot()
        time.sleep(0.02)
    return None


def wait_until(condition, what, seconds=5):
    return comes(condition, seconds) or sys.exit(f"Waited in vain: {what}")


class XAttributes(ctypes.Structure):
    """XWindowAttributes"""
    _fields_ = [(name, ctypes.c_int) for name in ("x", "y", "width", "height", "border", "depth")]
    _fields_ += [("visual", ctypes.c_void_p), ("root", ctypes.c_ulong)]
    _fields_ += [(name, ctypes.c_int) for name in ("kind", "bits", "place", "store")]
    _fields_ += [("planes", ctypes.c_ulong), ("pixel", ctypes.c_ulong), ("under", ctypes.c_int),
                 ("colours", ctypes.c_ulong), ("installed", ctypes.c_int), ("state", ctypes.c_int),
                 ("all", ctypes.c_long), ("ours", ctypes.c_long), ("not_up", ctypes.c_long),
                 ("override_redirect", ctypes.c_int), ("screen", ctypes.c_void_p)]


class XWindows:
    """What is open if one asks the X server, and not Sway."""

    def __init__(self):
        pointer, number = ctypes.c_void_p, ctypes.c_ulong
        self.x = ctypes.CDLL(ctypes.util.find_library("X11"))
        self.x.XOpenDisplay.restype = pointer
        self.x.XDefaultRootWindow.restype = number
        # A window may go while we ask for it. That is no reason to end.
        self.ignore = ctypes.CFUNCTYPE(ctypes.c_int, pointer, pointer)(lambda *_: 0)
        self.x.XSetErrorHandler(self.ignore)
        self.display = pointer(self.x.XOpenDisplay(None))
        self.root = number(self.x.XDefaultRootWindow(self.display))

    def __enter__(self):
        return self

    def __exit__(self, *_):
        self.x.XCloseDisplay(self.display)

    def open(self, menus):
        """Each as its number and its attributes: menus and lists, or all others."""
        root, parent = ctypes.c_ulong(), ctypes.c_ulong()
        children, count = ctypes.POINTER(ctypes.c_ulong)(), ctypes.c_uint()
        self.x.XQueryTree(self.display, self.root, ctypes.byref(root), ctypes.byref(parent),
                          ctypes.byref(children), ctypes.byref(count))
        for each in [ctypes.c_ulong(children[i]) for i in range(count.value)]:
            about = XAttributes()
            if (self.x.XGetWindowAttributes(self.display, each, ctypes.byref(about)) and
                    about.state == 2 and about.width > 10 and
                    bool(about.override_redirect) == menus):
                yield each, about

    def title(self, window):
        name = ctypes.c_char_p()
        self.x.XFetchName(self.display, window, ctypes.byref(name))
        return (name.value or b"").decode("latin-1")

    def show_again(self, window):
        self.x.XUnmapWindow(self.display, window)
        self.x.XSync(self.display, 0)
        self.x.XMapWindow(self.display, window)
        self.x.XSync(self.display, 0)


def menus_in_x():
    with XWindows() as x:
        return [(about.x, about.y, about.width, about.height) for _, about in x.open(menus=True)]


def show_what_sway_forgot():
    """If Sway is slow, it sometimes never shows a window of X that is there, whichever program
    it belongs to: docs/known-limits.md."""
    known = [each.title for each in windows()]
    with XWindows() as x:
        for window_there, _ in list(x.open(menus=False)):
            title = x.title(window_there)
            if title and title not in known:
                print(f"Open in X, but not shown by Sway: {title!r}. Once more", flush=True)
                x.show_again(window_there)


def open_menu(user, is_seen, place, what, *actions):
    """Does something that opens a menu or a list, and waits until it is seen. Sway may have
    forgotten it, see above. That is not the fault of our program, but only if the X server says
    that one is open, and that its middle is in this place of the screen: x, y, width, height."""
    def is_there():
        return any(place[0] <= x + width // 2 < place[0] + place[2] and
                   place[1] <= y + height // 2 < place[1] + place[3]
                   for x, y, width, height in menus_in_x())

    for _ in range(3):
        user.do(*actions)
        if comes(is_seen, 5):
            return
        if not IS_XWAYLAND or not is_there():
            break
        print(f"Open in X, but not shown by Sway: {what}. Once more", flush=True)
        user.do("up", "key Escape")
        wait_until(lambda: not menus_in_x(), f"the end of {what}")
        at_rest()
    sys.exit(f"Waited in vain: {what}")


def at_rest(seconds=0.2):
    """Waits until no window has moved for a moment. While Sway rearranges
    windows, it can lose a click that no person would be fast enough to make."""
    last = windows()
    since = clock()
    while clock() - since < seconds:
        time.sleep(0.02)
        if windows() != last:
            last = windows()
            since = clock()


class Screen:
    """The pixels of the whole screen."""

    def __init__(self):
        env = dict(os.environ, WAYLAND_DISPLAY=os.environ["TEST_WAYLAND"])
        data = subprocess.run(["grim", "-t", "ppm", "-"], capture_output=True, env=env,
                              check=True).stdout
        kind, width, height, _, self.pixels = data.split(maxsplit=4) \
            if data.count(b"\n", 0, 40) else sys.exit("no picture")
        assert kind == b"P6"
        self.width, self.height = int(width), int(height)
        self.pixels = data[len(data) - self.width * self.height * 3:]

    def black(self, x, y):
        at = (y * self.width + x) * 3
        return self.pixels[at:at + 3] == b"\0\0\0"

    def part(self, x, y, width, height):
        return [[self.black(column, row) for column in range(x, x + width)]
                for row in range(y, y + height)]

    def save(self, path):
        with open(path, "wb") as file:
            file.write(b"P6 %d %d 255\n" % (self.width, self.height) + self.pixels)


started = []
clock = Clock()
is_starting = False
is_stopped = False


def start(command, **options):
    """A signal has to wait until we know the new program."""
    global is_starting
    is_starting = True
    process = subprocess.Popen(command, stdout=subprocess.PIPE, text=True, **options)
    started.append(process)
    is_starting = False
    if is_stopped:
        stopped()
    return process


def end_all():
    """No program may outlive its test. Most end by themselves when the server
    goes, but not one that hangs."""
    for process in started:
        if process.poll() is None:
            process.kill()
            process.wait()


def stopped(*_):
    global is_stopped
    is_stopped = True
    if is_starting:
        return
    end_all()
    os._exit(1) # at once: nobody waits for a result any more


atexit.register(end_all)
for number in (signal.SIGTERM, signal.SIGHUP):
    signal.signal(number, stopped)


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


Window = namedtuple("Window", "title x y width height focused shell application")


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
                                node.get("window_properties", {}).get("class")))
        for child in node.get("nodes", []) + node.get("floating_nodes", []):
            walk(child)

    walk(json.loads(swaymsg("-t", "get_tree")))
    return found


def window(title):
    return next((w for w in windows() if w[0] == title), None)


def wait_shown(title):
    """Sway lists a window a moment before it shows it. Until then, its place is as black
    as the rest of the empty screen."""
    wait_until(lambda: window(title), f"the window {title}")

    def has_paper():
        _, x, y, width, height = window(title)[:5]
        return not all(map(all, Screen().part(x, y, width, min(height, 80))))

    wait_until(has_paper, f"the first picture of {title}")


class Program:
    def __init__(self, *command, **environment):
        self.process = start(command, env=dict(os.environ, **environment))
        os.set_blocking(self.process.stdout.fileno(), False)
        self.output = ""

    def read(self):
        try:
            self.output += os.read(self.process.stdout.fileno(), 65536).decode()
        except BlockingIOError:
            pass
        return self.output

    def expect(self, text):
        wait_until(lambda: text in self.read(), f"{text!r} in {self.output!r}")
        self.output = self.output.split(text, 1)[1]

    def pause(self, seconds, meanwhile):
        """The program is stuck for this time, and something happens then."""
        os.kill(self.process.pid, signal.SIGSTOP)
        meanwhile()
        time.sleep(seconds)
        os.kill(self.process.pid, signal.SIGCONT)

    def end(self):
        try:
            return self.process.wait(5)
        except subprocess.TimeoutExpired:
            self.process.kill()
            sys.exit("The program did not end")


def wait_for_manager():
    """Sway does not take over a window of X that is older than its own part for X, whichever
    program made it. So the tests wait for that part, as they wait for the server. No sign of
    it comes late enough: this opens windows until Sway lists one."""
    x = ctypes.CDLL(ctypes.util.find_library("X11"))
    x.XOpenDisplay.restype = ctypes.c_void_p
    x.XDefaultRootWindow.restype = ctypes.c_ulong
    x.XCreateSimpleWindow.restype = ctypes.c_ulong
    x.XCreateSimpleWindow.argtypes = [ctypes.c_void_p, ctypes.c_ulong, *[ctypes.c_int] * 5,
                                      ctypes.c_ulong, ctypes.c_ulong]
    x.XDefaultRootWindow.argtypes = x.XCloseDisplay.argtypes = [ctypes.c_void_p]
    x.XMapWindow.argtypes = [ctypes.c_void_p, ctypes.c_ulong]
    x.XSync.argtypes = [ctypes.c_void_p, ctypes.c_int]
    display = x.XOpenDisplay(None)
    if not display:
        sys.exit("No connection to the X server")
    root = x.XDefaultRootWindow(display)

    def shows_one():
        x.XMapWindow(display, x.XCreateSimpleWindow(display, root, 0, 0, 9, 9, 0, 0, 0))
        x.XSync(display, 0)
        time.sleep(0.1)
        return windows()

    wait_until(shows_one, "a window manager for X")
    x.XCloseDisplay(display)
    wait_until(lambda: not windows(), "the end of the first windows")


if "SWAYSOCK" in os.environ and "WAYLAND_DISPLAY" not in os.environ:
    wait_for_manager()
