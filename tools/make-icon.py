#!/usr/bin/env python3
"""Draws the icons of the two samplers and writes demo/icons/ID/SIZE.png, and the one of the
Calculator also as bits for its title bar in X, demo/calculator_icon.h. Two colours, and
nothing around it. Small sizes have a drawing of their own; the others are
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

# A window with a title, a ticked box, an option, a line of text and a slider.
PARTS_SMALL = draw(16, *body(0, 1, 14, 12, 1, 2), (BLACK, 1, 3, 12, 1),
                   *((BLACK, 1 + 2 * i, 2, 1, 1) for i in range(6)),
                   (BLACK, 2, 5, 3, 3), (BLACK, 6, 6, 6, 1),
                   (BLACK, 2, 10, 10, 1), (BLACK, 7, 9, 2, 3))
PARTS_LARGE = draw(32, *body(1, 2, 28, 26, 1, 2), (BLACK, 2, 8, 26, 1),
                   *((BLACK, 2 + 2 * i + j % 2, 3 + j, 1, 1) for i in range(13) for j in range(5)),
                   (WHITE, 9, 3, 12, 5), (BLACK, 11, 5, 8, 1),
                   # the box: a frame, and a cross in it
                   (BLACK, 4, 11, 7, 7), (WHITE, 5, 12, 5, 5),
                   *((BLACK, 5 + i, 12 + i, 1, 1) for i in range(5)),
                   *((BLACK, 9 - i, 12 + i, 1, 1) for i in range(5)),
                   (BLACK, 13, 12, 12, 1), (BLACK, 13, 15, 8, 1),
                   # the slider
                   (BLACK, 4, 22, 22, 1), (BLACK, 15, 20, 4, 5))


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


def write(program, small, large):
    folder = os.path.join(os.path.dirname(os.path.abspath(__file__)), "..", "demo", "icons",
                          program)
    os.makedirs(folder, exist_ok=True)
    for size, rows in ((16, small), (22, with_margin(small, 22)), (24, with_margin(small, 24)),
                       (32, large), (48, larger(small, 3)), (64, larger(large, 2)),
                       (128, larger(large, 4)), (256, larger(large, 8))):
        with open(os.path.join(folder, f"{size}.png"), "wb") as file:
            file.write(png(rows))


def write_bits(rows):
    """What is around the icon becomes paper: one bit cannot say "nothing"."""
    path = os.path.join(os.path.dirname(os.path.abspath(__file__)), "..", "demo",
                        "calculator_icon.h")
    with open(path, "w", encoding="ascii") as file:
        file.write("/* 32 x 32, made by tools/make-icon.py. The Calculator for fasm has the same. */\n"
                   "static const unsigned char icon[] = {\n")
        for row in rows:
            number = int("".join("1" if dot == BLACK else "0" for dot in row), 2)
            file.write("    " + " ".join(f"0x{byte:02X}," for byte in number.to_bytes(4, "big")) +
                       "\n")
        file.write("};\n")


write("twotone-calculator-sampler", SMALL, LARGE)
write_bits(LARGE)
write("twotone-parts-sampler", PARTS_SMALL, PARTS_LARGE)
