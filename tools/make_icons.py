#!/usr/bin/env python3
"""Generate extensionless RGBA PNGs. Usage: make_icons.py [OUT] [--small]."""
import argparse
import struct
import zlib
from pathlib import Path

# Original pixel-art gamepad. Keep pixels aligned at both NAC tile sizes.
PAD = (
    "   #####       #####   ",
    "  ###################  ",
    " ##################### ",
    " ####..##########..### ",
    " ####..##########..### ",
    " ##......######..##### ",
    " ##......######..##### ",
    " ####..############### ",
    " ####..############### ",
    "#########     #########",
    "#######         #######",
    "######           ######",
    " ####             #### ",
)


def chunk(tag, data):
    return struct.pack(">I", len(data)) + tag + data + struct.pack(">I", zlib.crc32(tag + data))


def icon(width, height, scale, color):
    pixels = bytearray((width * 4 + 1) * height)
    left = (width - len(PAD[0]) * scale) // 2
    top = (height - len(PAD) * scale) // 2
    for y, row in enumerate(PAD):
        for x, cell in enumerate(row):
            if cell == "#":
                for dy in range(scale):
                    i = (top + y * scale + dy) * (width * 4 + 1) + 1 + (left + x * scale) * 4
                    pixels[i:i + scale * 4] = bytes(color) * scale
    header = struct.pack(">IIBBBBB", width, height, 8, 6, 0, 0, 0)
    return (b"\x89PNG\r\n\x1a\n" + chunk(b"IHDR", header)
            + chunk(b"IDAT", zlib.compress(pixels, 9)) + chunk(b"IEND", b""))


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("out", type=Path, nargs="?", default=Path("icons"))
    parser.add_argument("--small", action="store_true", help="120x88 for 800x480 screens")
    args = parser.parse_args()
    args.out.mkdir(parents=True, exist_ok=True)
    size = (120, 88, 4) if args.small else (192, 141, 6)
    for suffix, color in [("", (237, 237, 255, 255)), ("_click", (255, 255, 255, 255)),
                          ("_disable", (110, 116, 130, 255))]:
        (args.out / ("doom" + suffix)).write_bytes(icon(*size, color))
