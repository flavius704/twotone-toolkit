#!/usr/bin/env python3
"""Converts the bundled bitmap fonts to a constant table in C.

Usage: convert-font.py THIRD_PARTY_FONT_DIRECTORY > src/font_table.c

Reads the BDF format as Adobe's public "Glyph Bitmap Distribution Format"
describes it. In the table the leftmost pixel is the lowest bit of a byte,
the same as in tti_picture, so letters can be copied without turning bits.

ll2.diff is a variant that comes with the font. It gives the small l a curved
foot. With the default form, 1 and l are too easy to confuse.
"""
import shutil
import subprocess
import sys
import tempfile
from pathlib import Path

FONTS = [
    ("ter-u16n.bdf", "normal", 8, 16),
    ("ter-u16b.bdf", "bold", 8, 16),
    ("ter-u32b.bdf", "large", 16, 32),
]

HEADER = """\
/* TwoTone Screen: the bundled bitmap font.
 *
 * Made by tools/convert-font.py from the files in third_party/terminus-font.
 * Do not edit by hand.
 *
 * Copyright (C) 2020 Dimitar Toshkov Zhekov,
 * with Reserved Font Name "Terminus Font".
 *
 * This Font Software is licensed under the SIL Open Font License, Version 1.1,
 * not under the MIT licence of the rest of the toolkit. The licence is in
 * third_party/terminus-font/OFL.TXT. This table is a modified version and
 * therefore has its own name. It uses the variant "ll2" of the small l.
 */
#include "font.h"
"""


def read_bdf(path, width, height):
    glyphs = {}
    code = box = rows = None
    for line in path.read_text(encoding="latin-1").splitlines():
        word, _, rest = line.partition(" ")
        if word == "ENCODING":
            code = int(rest)
        elif word == "BBX":
            box = [int(n) for n in rest.split()]
        elif word == "BITMAP":
            rows = []
        elif word == "ENDCHAR":
            if box[:2] != [width, height] or len(rows) != height:
                sys.exit(f"{path}: letter {code} is not {width}x{height}")
            if code >= 0:
                glyphs[code] = rows
            rows = None
        elif rows is not None:
            rows.append(bytes.fromhex(line))
    return glyphs


def turned(byte):
    return int(f"{byte:08b}"[::-1], 2)


def c_lines(numbers, form, per_line):
    for start in range(0, len(numbers), per_line):
        yield "    " + " ".join(form % n + "," for n in numbers[start:start + per_line])


def main():
    source = Path(sys.argv[1])
    with tempfile.TemporaryDirectory() as work:
        directory = Path(work)
        for file, *_ in FONTS:
            shutil.copy(source / file, directory)
        with open(source / "ll2.diff", "rb") as variant:
            subprocess.run(["patch", "-s", "-p1"], cwd=work, stdin=variant, check=True)
        fonts = [(name, w, h, read_bdf(directory / file, w, h)) for file, name, w, h in FONTS]
    codes = sorted(fonts[0][3])
    if any(sorted(font[3]) != codes for font in fonts):
        sys.exit("the fonts do not contain the same letters")
    if codes[-1] > 0xFFFF:
        sys.exit("a letter does not fit in 16 bits")

    print(HEADER)
    print(f"#define LETTERS {len(codes)}\n")
    print("static const uint16_t codes[LETTERS] = {")
    print("\n".join(c_lines(codes, "0x%04X", 12)))
    print("};\n")
    for name, width, height, glyphs in fonts:
        data = [turned(b) for code in codes for row in glyphs[code] for b in row]
        print(f"static const unsigned char {name}_bits[LETTERS * {height * width // 8}] = {{")
        print("\n".join(c_lines(data, "0x%02X", 16)))
        print("};\n")
    for name, width, height, _ in fonts:
        print(f"const tti_font tti_font_{name} = "
              f"{{{width}, {height}, LETTERS, codes, {name}_bits, 1, NULL}};")


main()
