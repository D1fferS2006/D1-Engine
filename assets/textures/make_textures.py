#!/usr/bin/env python3
"""Writes the PNGs in this folder.

Kept beside them for the same reason assets/audio/make_music.py is: an asset
nobody can regenerate is a binary blob with no source. Run it from anywhere:

    python3 assets/textures/make_textures.py

It writes a PNG by hand -- a header chunk, one zlib-compressed block of pixel
rows, an end chunk -- because pulling in an imaging library to draw sixteen
squares would be a dependency for the sake of sixteen squares.
"""
import os
import struct
import zlib

HERE = os.path.dirname(os.path.abspath(__file__))


def chunk(tag, data):
    return (struct.pack(">I", len(data)) + tag + data
            + struct.pack(">I", zlib.crc32(tag + data) & 0xffffffff))


def write_png(name, width, height, rows, colour_type=6, bit_depth=8):
    """rows: one bytes object per row, TOP ROW FIRST, no filter byte."""
    raw = b"".join(b"\x00" + bytes(r) for r in rows)
    data = (b"\x89PNG\r\n\x1a\n"
            + chunk(b"IHDR", struct.pack(">IIBBBBB", width, height, bit_depth,
                                         colour_type, 0, 0, 0))
            + chunk(b"IDAT", zlib.compress(raw, 9))
            + chunk(b"IEND", b""))
    path = os.path.join(HERE, name)
    with open(path, "wb") as f:
        f.write(data)
    print(f"  {name}  {width}x{height}  {len(data)} bytes")


# --------------------------------------------------------------- corners.png
# Four pixels, four different colours, used by the tests to pin down the one
# question every image loader has to answer the same way twice: which pixel
# comes out of the decoder first. Red is the TOP-LEFT and nothing else is red.
def corners():
    write_png("corners.png", 2, 2, [
        [255, 0, 0, 255,   0, 255, 0, 255],      # top:    red,  green
        [0, 0, 255, 255,   255, 255, 0, 255],    # bottom: blue, yellow
    ])


# ------------------------------------------------- blocks.png, blocks_alt.png
# A 4x4 sheet of 32-pixel tiles, in two palettes. 19_assets copies one of them
# over the file it is watching, which is what an artist saving a new version
# looks like to a file watcher -- and swapping between two whole palettes is
# what makes a hot reload visible across the entire screen at once.
TILE = 32
GRID = 4

PALETTE_A = [
    (198, 78, 62), (214, 141, 60), (226, 196, 84), (124, 176, 84),
    (74, 158, 148), (66, 122, 186), (104, 92, 176), (158, 84, 160),
    (188, 106, 128), (150, 128, 104), (104, 112, 124), (78, 88, 96),
    (208, 208, 200), (158, 166, 170), (112, 120, 128), (56, 60, 68),
]

PALETTE_B = [
    (58, 92, 140), (64, 128, 154), (78, 164, 152), (108, 188, 140),
    (166, 204, 122), (224, 206, 110), (228, 168, 88), (216, 122, 78),
    (196, 84, 96), (158, 70, 116), (116, 66, 132), (78, 70, 134),
    (238, 238, 230), (182, 190, 196), (124, 134, 144), (44, 50, 62),
]


def shade(colour, amount):
    return tuple(max(0, min(255, int(c + amount))) for c in colour)


def blocks(name, palette):
    size = TILE * GRID
    rows = []
    for y in range(size):
        row = bytearray()
        for x in range(size):
            cell = (y // TILE) * GRID + (x // TILE)
            lx, ly = x % TILE, y % TILE
            base = palette[cell]

            if lx < 2 or ly < 2:
                px = shade(base, 55)          # a lit edge, top and left
            elif lx >= TILE - 2 or ly >= TILE - 2:
                px = shade(base, -55)         # a shaded edge, bottom and right
            else:
                px = base

            # A white notch in the very first tile, so which way up the sheet
            # arrived is a thing you can see rather than a thing you assume.
            if cell == 0 and 6 <= lx < 14 and 6 <= ly < 10:
                px = (245, 245, 245)

            row += bytes([px[0], px[1], px[2], 255])
        rows.append(row)
    write_png(name, size, size, rows)


if __name__ == "__main__":
    print("writing textures:")
    corners()
    blocks("blocks.png", PALETTE_A)
    blocks("blocks_alt.png", PALETTE_B)
