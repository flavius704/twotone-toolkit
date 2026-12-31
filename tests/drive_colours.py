#!/usr/bin/env python3
"""Pictures in colours on a real server: with an open list over them, scrolled, and in a
window that gets another size. Usage: drive_colours.py PROGRAM"""
import sys

from desktop import at_rest, Program, resize, Screen, User, wait_shown, wait_until, window

user = User()
program = Program(sys.argv[1])
wait_shown("Colours")
user.do("move 1270 790") # beside the window: over its frame, IceWM would show a hint
LARGE, SMALL = 90, 200


def coloured():
    """What is neither black nor white, as {blue: {(x, y): (red, green)}}."""
    left, top, width, height = window("Colours")[1:5]
    pixels = Screen((left, top, width, height)).pixels
    found = {}
    for y in range(height):
        row = pixels[y * width * 3:(y + 1) * width * 3]
        if row.count(0) + row.count(255) == len(row):
            continue
        for x in range(width):
            red, green, blue = row[x * 3:x * 3 + 3]
            if (red, green, blue) not in ((0, 0, 0), (255, 255, 255)):
                found.setdefault(blue, {})[x, y] = red, green
    return found


def box(pixels):
    xs = [x for x, _ in pixels]
    ys = [y for _, y in pixels]
    return min(xs), min(ys), max(xs) + 1, max(ys) + 1


def check(pixels, origin=None):
    """Each pixel has the colour of its place. Returns the box, and where the picture
    begins, which can be hidden."""
    left, top, right, bottom = box(pixels)
    if origin is None:
        red, green = pixels[left, top]
        origin = left - (255 - red), top - green
    for (x, y), colour in pixels.items():
        expected = 255 - (x - origin[0]) % 200, (y - origin[1]) % 256
        assert colour == expected, f"{x},{y}: {colour} instead of {expected}"
    return (left, top, right, bottom), origin


def full(pixels):
    left, top, right, bottom = box(pixels)
    return len(pixels) == (right - left) * (bottom - top)


def ready():
    at_rest()
    return wait_until(lambda: (lambda c: c if set(c) == {LARGE, SMALL} else None)(coloured()),
                      "both pictures")


def click(x, y):
    left, top = window("Colours")[1:3]
    user.click(left + x, top + y)


# At first: two whole rectangles, and nothing with a colour elsewhere.
seen = ready()
large, large_origin = check(seen[LARGE])
small, small_origin = check(seen[SMALL])
assert full(seen[LARGE]) and full(seen[SMALL])
assert large_origin == large[:2] and small_origin == small[:2]

# An open list lies over the picture, and nothing of it stays.
click(large[2] - 10, large[1] - 25)
wait_until(lambda: len(coloured()[LARGE]) < len(seen[LARGE]), "the list")
at_rest()
under = coloured()
assert check(under[LARGE], large_origin)[0][1] > large[1]
assert under[SMALL] == seen[SMALL]
user.do("key Down", "key Down")
at_rest()
assert len(coloured()[LARGE]) == len(under[LARGE])
user.do("key Escape")
wait_until(lambda: coloured() == seen, "the picture without the list")

# Scrolled: a part of the picture, at the right place, inside the area.
left, top = window("Colours")[1:3]
user.do(f"move {left + small[0] + 20} {top + small[1] + 20}", "wheel 1")
wait_until(lambda: coloured() != seen, "the scrolled picture")
at_rest()
half = coloured()
scrolled, origin = check(half[SMALL])
assert full(half[SMALL]) and origin[1] < small_origin[1]
assert scrolled[1] > origin[1], f"it lies over the title of the area: {scrolled} {origin} {small}"
assert half[LARGE] == seen[LARGE]
user.do("wheel -5")
wait_until(lambda: coloured() == seen, "the picture at the top again")

# Another size: the program hears of it and gives another picture.
for size in ((900, 700), (720, 520)):
    old = box(coloured()[LARGE])
    resize(window("Colours"), *size)
    at_rest()

    def fits():
        now = coloured()
        return set(now) == {LARGE, SMALL} and box(now[LARGE]) != old and full(now[LARGE]) and \
            check(now[LARGE])[1] == box(now[LARGE])[:2]
    wait_until(fits, f"the picture for {size}")

# A film: at no moment is its place empty. Someone looks as long as it runs, for a fast computer
# can look a dozen times at one picture.
user.do("move 1270 790") # beside the window: over its frame, IceWM would show a hint
at_rest()
large = box(coloured()[LARGE])
user.do("key f")
pictures = set()
while "end" not in program.read():
    left, top = window("Colours")[1:3]
    width, height = large[2] - large[0], large[3] - large[1]
    pixels = Screen((left + large[0], top + large[1], width, height)).pixels
    for y in range(0, height, 3):
        row = pixels[y * width * 3:(y + 1) * width * 3]
        blues = set(row[2::3])
        assert not blues & {0, 255}, "it flashes"
        pictures |= blues
assert len(pictures) > 2
program.expect("end")
user.do("key q")
assert program.end() == 0
