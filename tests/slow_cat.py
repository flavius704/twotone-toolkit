#!/usr/bin/env python3
"""Stands in for "cat", which wl-copy and wl-paste start to move a text: with small pipes, as
Linux gives them to a user who has many, and a little late each time, as on a busy computer."""
import fcntl
import os
import stat
import time

SMALL = 8192


def make_small(file):
    """Returns what was in the pipe already. It can shrink only when that is out."""
    early = b""
    while stat.S_ISFIFO(os.fstat(file).st_mode):
        try:
            fcntl.fcntl(file, fcntl.F_SETPIPE_SZ, SMALL)
            break
        except OSError:
            part = os.read(file, 1 << 20)
            early += part
            if not part:
                break
    return early


def write(data):
    while data:
        data = data[os.write(1, data):]


make_small(1)
write(make_small(0))
while part := os.read(0, SMALL):
    write(part)
    time.sleep(0.0005)
with open(os.environ["SLOW_CAT"], "a") as file:
    file.write("x")
