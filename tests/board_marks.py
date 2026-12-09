#!/usr/bin/env python3
"""Prints how a screenshot marks the last move, as departure>arrival: "g8>f6".

usage: board_marks.py SHOT.png BOARD_X BOARD_Y SQUARE_SIZE [flipped]

Each square is sampled at two points that are clear of the piece and of the
coordinate labels: one in the band just inside the square's edge and one
further in. Gold at both is the solid arrival square. Gold in the band around
the square's own untouched colour is the outlined departure square. Nothing is
printed when no square is marked; a square that is neither cleanly solid nor
cleanly outlined is printed with a "?" so the caller fails.
"""

import sys

import gi

gi.require_version("GdkPixbuf", "2.0")
from gi.repository import GdkPixbuf  # noqa: E402

GOLD = [(0xF8, 0xDC, 0x4E), (0xE9, 0xC2, 0x2E)]
PLAIN_LIGHT = (240, 217, 181)
PLAIN_DARK = (181, 135, 99)
TOLERANCE = 6

BAND_POINT = (0.30, 0.09)
INNER_POINT = (0.84, 0.16)


def close(colour, target):
    return all(abs(a - b) <= TOLERANCE for a, b in zip(colour, target))


def main():
    path = sys.argv[1]
    left, top, size = (int(value) for value in sys.argv[2:5])
    flipped = len(sys.argv) > 5

    shot = GdkPixbuf.Pixbuf.new_from_file(path)
    pixels = shot.get_pixels()
    stride = shot.get_rowstride()
    channels = shot.get_n_channels()

    def colour_at(col, row, point):
        x = left + col * size + int(size * point[0])
        y = top + row * size + int(size * point[1])
        offset = y * stride + x * channels
        return tuple(pixels[offset:offset + 3])

    departed, arrived, unclear = [], [], []
    for rank in range(8):
        for file in range(8):
            name = "abcdefgh"[file] + str(rank + 1)
            col = 7 - file if flipped else file
            row = rank if flipped else 7 - rank
            band = colour_at(col, row, BAND_POINT)
            inner = colour_at(col, row, INNER_POINT)
            plain = PLAIN_LIGHT if (file + rank) % 2 else PLAIN_DARK
            if not any(close(band, gold) for gold in GOLD):
                continue
            if any(close(inner, gold) for gold in GOLD):
                arrived.append(name)
            elif close(inner, plain):
                departed.append(name)
            else:
                unclear.append("?" + name)

    if departed or arrived or unclear:
        print(",".join(sorted(departed) + unclear) + ">" + ",".join(sorted(arrived)))


if __name__ == "__main__":
    main()
