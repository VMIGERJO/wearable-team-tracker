#!/usr/bin/env python3
"""Turns the drawn letters of letters.txt into core/src/font.cpp: python3 tools/font/make_font.py"""
from pathlib import Path

folder = Path(__file__).parent
columns: dict[str, list[int]] = {" ": [0] * 5}
for block in (folder / "letters.txt").read_text(encoding="ascii").split("\n\n"):
    names, *rows = block.strip("\n").split("\n")
    drawn = [row.split(" ") for row in rows]
    for i, name in enumerate(names):
        dots = [row[i] for row in drawn]
        assert len(dots) == 7 and all(len(row) == 5 for row in dots), name
        columns[name] = [sum((dots[y][x] == "#") << y for y in range(7)) for x in range(5)]
letters = [chr(code) for code in range(0x20, 0x7F)]
assert sorted(columns) == letters
lines = [
    f"    {{{', '.join(f'0x{c:02X}' for c in columns[letter])}}},"
    + (f"  // {letter}" if letter not in "\\ " else "  // " + {" ": "space", "\\": "backslash"}[letter])
    for letter in letters
]
(folder.parent.parent / "core/src/font.cpp").write_text(
    "// Made by tools/font/make_font.py from the drawings in letters.txt.\n"
    '#include "team_tracker/font.hpp"\n\nnamespace team_tracker {\n\n'
    "const std::array<Letter, kLetters> kFont{{\n" + "\n".join(lines) + "\n}};\n\n}  // namespace team_tracker\n"
)
