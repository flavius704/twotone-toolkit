"""Starts programs, waits for something, and lets no program outlive its test."""
import atexit
import os
import signal
import subprocess
import sys
import time
from collections import namedtuple

# As a desktop shows it. Its size and place are those of what the program draws.
Window = namedtuple("Window", "title x y width height focused shell application id")
when_late = None # is called when half of the time has gone in vain


class Clock:
    """Seconds, without those in which one of our programs was ready to work, but all
    processors were busy with others. Otherwise a test would fail because of what else the
    computer has to do. A program that hangs is not ready to work, so that is noticed."""

    def __init__(self):
        self.last = time.monotonic()
        self.seconds = 0.0
        self.known = {}  # process: see waited()
        self.servers = []
        self.looked = 0.0

    def processes(self):
        """Us, the programs, the server and what it has started, and the window manager."""
        if len(self.servers) < 2 and self.last - self.looked > 0.5:
            self.looked = self.last
            server = os.environ.get("TEST_SERVER", "")
            self.servers = subprocess.run(["pgrep", "-P", server], capture_output=True,
                                          text=True).stdout.split() + \
                [server, os.environ.get("TEST_MANAGER", "")]
        return ["self", *filter(None, self.servers),
                *(str(process.pid) for process in started)]

    def waited(self, process, passed):
        """How many of the seconds that have passed this process had to wait. The system counts
        a wait only when it is over. So a process that is ready to work, but has not worked
        since the last time, has waited all the while."""
        try:
            with open(f"/proc/{process}/schedstat") as file:
                worked, waited = (int(number) for number in file.read().split()[:2])
            with open(f"/proc/{process}/stat", "rb") as file:
                state = file.read().rsplit(b")", 1)[1].split()[0]
        except (OSError, ValueError, IndexError):  # it has ended, or this system does not say
            return 0.0
        before = self.known.get(process)
        if not before:
            self.known[process] = worked, waited, 0.0
            return 0.0
        told = before[2]  # so much of this wait has been returned already
        if state == b"R" and before[:2] == (worked, waited):
            self.known[process] = worked, waited, told + passed
            return passed
        self.known[process] = worked, waited, 0.0
        return max(0.0, (waited - before[1]) / 1e9 - told)

    def __call__(self):
        now = time.monotonic()
        passed = now - self.last
        lost = max(self.waited(process, passed) for process in self.processes())
        self.seconds += max(0.0, passed - lost)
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
    help_at = start + seconds / 2 if when_late else None
    while clock() < start + seconds:
        value = condition()
        if value:
            return value
        if help_at and clock() > help_at:
            help_at = None
            when_late()
        time.sleep(0.02)
    return None


def wait_until(condition, what, seconds=5):
    return comes(condition, seconds) or sys.exit(f"Waited in vain: {what}")


started = []
clock = Clock()
is_starting = False
is_stopped = False


def start(command, **options):
    """A signal has to wait until we know the new program."""
    global is_starting
    is_starting = True
    # Whoever still needs one that has ended has it. Otherwise its pipe goes with it: with a
    # thousand of them open, Linux makes all new pipes of the user tiny.
    started[:] = [process for process in started if process.poll() is None]
    options.setdefault("stdout", subprocess.PIPE)
    process = subprocess.Popen(command, text=True, **options)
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
