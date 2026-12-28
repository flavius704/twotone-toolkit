#!/usr/bin/env python3
"""Puts PBM pictures from the tests on one PNG, to look at. Needs Pillow.

Usage: show-pictures.py OUTPUT.png PICTURE.pbm...
"""
import sys

from PIL import Image

pictures = [Image.open(name) for name in sys.argv[2:]]
sheet = Image.new("L", (max(p.width for p in pictures) + 20,
                        sum(p.height + 10 for p in pictures) + 10), 160)
top = 10
for picture in pictures:
    sheet.paste(picture.convert("L"), (10, top))
    top += picture.height + 10
sheet.save(sys.argv[1])
