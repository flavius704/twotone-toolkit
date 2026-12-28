#!/usr/bin/env python3
"""Draws the icon of the Calculator and writes demo/icons/SIZE.png. Two colours,
and nothing around it. Small sizes have a drawing of their own; the others are
whole multiples, so every dot stays sharp. Needed only after changing it here."""
import os
import struct
import zlib

EMPTY, BLACK, WHITE = 0, 1, 2


def draw(size, *boxes):
    rows = [[EMPTY] * size for _ in range(size)]
    for colour, x, y, width, height in boxes:
        for row in rows[y:y + height]:
            row[x:x + width] = [colour] * width
    return rows


def body(left, top, width, height, border, shadow):
    """A box with a hard shadow, like the buttons of the toolkit."""
    return ((BLACK, left + shadow, top + shadow, width, height),
            (BLACK, left, top, width, height),
            (WHITE, left + border, top + border, width - 2 * border, height - 2 * border))


SMALL = draw(16, *body(1, 0, 12, 14, 1, 2), (BLACK, 3, 2, 8, 4), (WHITE, 8, 3, 2, 2),
             *((BLACK, 3 + 3 * i, 7 + 3 * j, 2, 2) for i in range(3) for j in range(2)))
LARGE = draw(32, *body(3, 1, 25, 29, 1, 2), (BLACK, 6, 4, 19, 9), (WHITE, 7, 5, 17, 7),
             # 1 and 2 on the display
             (BLACK, 17, 6, 1, 5), (BLACK, 20, 6, 3, 5), (WHITE, 20, 7, 2, 1),
             (WHITE, 21, 9, 2, 1),
             *((BLACK, 6 + 5 * i, 15 + 5 * j, 4, 3) for i in range(4) for j in range(2)),
             (BLACK, 6, 25, 9, 3), (BLACK, 16, 25, 4, 3), (BLACK, 21, 25, 4, 3))


def with_margin(rows, size):
    margin = (size - len(rows)) // 2
    empty = [[EMPTY] * size for _ in range(margin)]
    return empty + [[EMPTY] * margin + row + [EMPTY] * margin for row in rows] + empty


def larger(rows, times):
    return [[dot for dot in row for _ in range(times)] for row in rows for _ in range(times)]


def png(rows):
    def chunk(name, data):
        return struct.pack(">I", len(data)) + name + data + \
            struct.pack(">I", zlib.crc32(name + data))

    size = len(rows)
    lines = b""
    for row in rows: # two bits for each dot
        row = row + [EMPTY] * (-size % 4)
        lines += b"\0" + bytes(row[i] << 6 | row[i + 1] << 4 | row[i + 2] << 2 | row[i + 3]
                               for i in range(0, len(row), 4))
    return b"\x89PNG\r\n\x1a\n" + chunk(b"IHDR", struct.pack(">IIBBBBB", size, size, 2, 3, 0, 0, 0)) \
        + chunk(b"PLTE", bytes([0] * 6 + [255] * 3)) + chunk(b"tRNS", b"\0") \
        + chunk(b"IDAT", zlib.compress(lines, 9)) + chunk(b"IEND", b"")


folder = os.path.join(os.path.dirname(os.path.abspath(__file__)), "..", "demo", "icons")
for size, rows in ((16, SMALL), (22, with_margin(SMALL, 22)), (24, with_margin(SMALL, 24)),
                   (32, LARGE), (48, larger(SMALL, 3)), (64, larger(LARGE, 2)),
                   (128, larger(LARGE, 4)), (256, larger(LARGE, 8))):
    with open(os.path.join(folder, f"{size}.png"), "wb") as file:
        file.write(png(rows))
