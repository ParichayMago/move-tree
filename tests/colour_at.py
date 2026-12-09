#!/usr/bin/env python3
"""Prints the colour of one pixel of a screenshot, as "#rrggbb".

usage: colour_at.py SHOT.png X Y
"""

import sys

import gi

gi.require_version("GdkPixbuf", "2.0")
from gi.repository import GdkPixbuf  # noqa: E402


def main():
    shot = GdkPixbuf.Pixbuf.new_from_file(sys.argv[1])
    x, y = int(sys.argv[2]), int(sys.argv[3])
    offset = y * shot.get_rowstride() + x * shot.get_n_channels()
    print("#%02x%02x%02x" % tuple(shot.get_pixels()[offset:offset + 3]))


if __name__ == "__main__":
    main()
