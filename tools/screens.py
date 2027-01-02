#!/usr/bin/env python3
"""Puts the pictures of show_screens side by side in docs/images/screens.png. Needs Pillow.

build/show_screens /tmp/screens && python3 tools/screens.py /tmp/screens
"""
import sys
from pathlib import Path

from PIL import Image, ImageOps

NAMES = ("start", "route", "off", "team", "sos", "walk", "status")
SCALE = 2
GAP = 12
INK, PAPER = (20, 20, 20), (232, 230, 222)
LIT, DARK = (190, 230, 255), (8, 10, 14)

folder = Path(sys.argv[1])
rows = []
for kind, ink, back in (("oled", LIT, DARK), ("paper", INK, PAPER)):
    row = []
    for name in NAMES:
        dots = Image.open(folder / f"{kind}-{name}.pbm").convert("L")
        picture = ImageOps.colorize(dots, black=ink, white=back)
        picture = picture.resize((dots.width * SCALE, dots.height * SCALE), Image.Resampling.NEAREST)
        row.append(ImageOps.expand(picture, 8, back))
    rows.append(row)
columns = 4
pieces = [row[i : i + columns] for row in rows for i in range(0, len(row), columns)]
width = max(sum(p.width + GAP for p in piece) + GAP for piece in pieces)
height = sum(max(p.height for p in piece) + GAP for piece in pieces) + GAP
sheet = Image.new("RGB", (width, height), (120, 124, 130))
y = GAP
for piece in pieces:
    x = GAP
    for picture in piece:
        sheet.paste(picture, (x, y))
        x += picture.width + GAP
    y += max(p.height for p in piece) + GAP
target = Path(__file__).parent.parent / "docs" / "images" / "screens.png"
target.parent.mkdir(exist_ok=True)
sheet.save(target, optimize=True)
print(target)
