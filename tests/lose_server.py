#!/usr/bin/env python3
"""The display server is killed under a running program. The program must end by
itself, with an error, and without using the processor.
Usage: lose_server.py idle|menu PROGRAM"""
import os
import signal
import sys
import time

from sway import Program, User, at_rest, wait_until, windows


def processor_time():
    with open(f"/proc/{program.process.pid}/schedstat") as file:
        return int(file.read().split()[0]) / 1e9


situation, command = sys.argv[1:3]
program = Program(command)
if "SWAYSOCK" in os.environ:
    wait_until(lambda: windows(), "a window")
    at_rest()
else:
    time.sleep(1) # Xvfb alone cannot be asked for its windows
if situation == "menu":
    User().do("key F10")
    time.sleep(0.3)
if program.process.poll() is not None:
    sys.exit("The program ended too early")

before = processor_time()
os.kill(int(os.environ["TEST_SERVER"]), signal.SIGKILL)
start = time.monotonic()
status, used = 0, None
while used is None:
    if time.monotonic() - start > 5:
        sys.exit("The program is still there")
    pid, status, usage = os.wait4(program.process.pid, os.WNOHANG)
    if pid != 0:
        used = usage.ru_utime + usage.ru_stime
    time.sleep(0.01)
program.process.returncode = os.waitstatus_to_exitcode(status)
if program.process.returncode != 1:
    sys.exit(f"The program ended with {program.process.returncode}, not with 1")
# Ending itself takes some, most of it for the sanitizers.
if used - before > 0.5:
    sys.exit(f"The program used {used - before:.1f} seconds of processor time")
