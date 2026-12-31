#!/usr/bin/env python3
"""In with-cups.sh: runs test_print, which prints on two printers and saves the same as PDF files,
and looks at what has arrived there.
Usage: check_printed.py OWN_SIZE.PPD COMMAND..."""
import os
import shutil
import subprocess
import sys

A4 = "PageSize=A4"
OWN = "PageSize=Custom."
LONG, SHORT = "sides=two-sided-long-edge", "sides=two-sided-short-edge"
# The jobs after the first, and what the printer has to know. Pages that lie are turned, so what
# is the long edge of the paper is above them.
JOBS = [
    ("book", A4, LONG, "Duplex=DuplexNoTumble", "copies=1"),
    ("calendar", A4, SHORT, "Duplex=DuplexTumble"),
    ("lying-book", A4, SHORT, "Duplex=DuplexTumble"),
    ("lying-calendar", A4, LONG, "Duplex=DuplexNoTumble"),
    ("two", A4, "sides=one-sided", "InputSlot=Manual", "MediaType=Labels", "copies=2"),
    ("own", OWN), ("lying-own", OWN),
]
root = os.environ["CUPS_ROOT"]


def set_up(description):
    """Another printer, which takes paper of any size. And settings that must not win."""
    done = subprocess.run(["lpadmin", "-p", "own", "-E", "-v", "ipp://localhost:1/none",
                           "-P", description], stderr=subprocess.PIPE)
    if done.returncode == 0:
        os.environ["OWN_SIZE"] = "1"
    else:
        print("Not tested: paper of any size", done.stderr)
    subprocess.run(["lpadmin", "-d", "test"], check=True)
    subprocess.run(["lpadmin", "-p", "test", "-o", "number-up-default=4",
                    "-o", "landscape-default=true", "-o", "orientation-requested-default=4",
                    "-o", "media-default=na_legal_8.5x14in", "-o", "print-scaling-default=fill"],
                   check=True)
    subprocess.run(["lpoptions", "-p", "test", "-o", "number-up=2", "-o", "InputSlot=Main",
                    "-o", "Duplex=DuplexNoTumble", "-o", "page-ranges=1"],
                   check=True, stdout=subprocess.DEVNULL)


def pictures(path):
    """Each page: its width, its height and its grey pixels."""
    data = subprocess.run(["pdftoppm", "-r", "100", "-gray", path], check=True,
                          stdout=subprocess.PIPE).stdout
    found = []
    while data:
        _, width, height, _ = data.split(maxsplit=4)[:4]
        start = len(b"P5\n%s %s\n255\n" % (width, height))
        width, height = int(width), int(height)
        found.append((width, height, data[start:start + width * height]))
        data = data[start + width * height:]
    return found


def turned(picture):
    """By 90 degrees, so that what was above is at the left."""
    width, height, pixels = picture
    return height, width, b"".join(pixels[x::width] for x in reversed(range(width)))


def missing(one, other):
    """How many dark pixels have nothing near them on the other page. Half a millimetre, 2 pixels,
    is near enough: CUPS counts paper in whole points, and lines fall between other pixels when
    they are turned."""
    width, height, pixels = one
    count = 0
    for at, value in enumerate(pixels):
        if value < 100:
            x, y = at % width, at // width
            count += not any(other[2][row * other[0] + column] < 230
                             for row in range(max(y - 2, 0), min(y + 3, other[1]))
                             for column in range(max(x - 2, 0), min(x + 3, other[0])))
    return count


def is_same(one, other):
    assert sum(value < 100 for value in one[2]) > 100, "There is something on the page"
    return abs(one[0] - other[0]) <= 2 and abs(one[1] - other[1]) <= 2 and \
        missing(one, other) == 0 and missing(other, one) == 0


def check(number, name, *wanted):
    with open(f"{root}/jobs/{number}.options") as file:
        options = file.read()
    for option in wanted:
        assert f" {option}" in " " + options, f"{name}: {option} is not in {options}"
    if shutil.which("pdftoppm") is None:
        print("Not tested: how the pages look")
        return
    came, saved = pictures(f"{root}/jobs/{number}.data"), pictures(f"{root}/{name}.pdf")
    assert len(came) >= len(saved) > 0, f"{name}: {len(came)} pages, not {len(saved)}"
    for page, picture in enumerate(saved):
        if picture[0] > picture[1]:
            picture = turned(picture)
        assert is_same(came[page], picture), f"{name}: page {page + 1} arrives in another way"
    print(f"{name}: right")


set_up(sys.argv[1])
result = subprocess.run(sys.argv[2:]).returncode
if result != 0:
    sys.exit(result)
for at, job in enumerate(JOBS):
    if not job[0].endswith("own") or "OWN_SIZE" in os.environ:
        check(at + 2, *job)
