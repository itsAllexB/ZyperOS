#!/usr/bin/env python3
"""SCREENSHOTS, the home's Album group (the Screenshots group until 1.1.3,
whose key it keeps): a placeholder drawn by this script, two prints on a
32-cell grid, each cell 8 pixels of the 256 one. The one behind is a dusk,
the one in front a day outside, a caption under it in ZyperOS's lime. Two
poses, 400 ms each, as Favorites' heart beats: the sun, then the sun a cell
higher. Original work: shapes from code, no source image. A real design
comes later.

    screenshots-card.py OUT_DIR    writes SCREENSHOTS.png (the 512 x 256 atlas,
                                   two poses) and SCREENSHOTS-still.png (the
                                   first, 256)
"""
import sys
from pathlib import Path

from PIL import Image

N, CELL = 32, 8
INK = (28, 26, 36, 255)          # the outline
PAPER = (246, 240, 224, 255)
PAPER_SHADE = (222, 216, 198, 255)
MARK = (201, 199, 188, 255)      # a grey mark on the paper
LIME = (190, 242, 60, 255)       # ZyperOS's, the caption
SKY = (111, 183, 232, 255)
SKY_LIGHT = (143, 202, 240, 255)
SUN = (255, 210, 63, 255)
HILL = (90, 168, 69, 255)
HILL_DARK = (47, 122, 58, 255)
DUSK = (125, 99, 184, 255)
DUSK_DARK = (74, 58, 120, 255)
MOON = (242, 210, 122, 255)


def box(g, x0, y0, x1, y1, color):
    """Cells x0..x1, y0..y1, both ends in"""
    for y in range(y0, y1 + 1):
        for x in range(x0, x1 + 1):
            g[y][x] = color


def sheet(g, x0, y0, x1, y1, fill):
    """A print: its outline, its corners left open, and its paper"""
    for y in range(y0, y1 + 1):
        for x in range(x0, x1 + 1):
            edge_x, edge_y = x in (x0, x1), y in (y0, y1)
            if edge_x and edge_y:
                continue
            g[y][x] = INK if edge_x or edge_y else fill


def pose(up):
    g = [[None] * N for _ in range(N)]
    # The print behind: a dusk, its moon
    sheet(g, 10, 3, 28, 20, PAPER_SHADE)
    box(g, 12, 5, 26, 9, DUSK)
    box(g, 12, 10, 26, 14, DUSK_DARK)
    box(g, 22, 6, 23, 7, MOON)
    # The print in front: a day outside
    sheet(g, 3, 9, 22, 28, PAPER)
    box(g, 5, 11, 20, 21, SKY)
    box(g, 5, 11, 20, 12, SKY_LIGHT)
    sun = 12 if up else 13
    box(g, 16, sun, 17, sun + 1, SUN)
    # Two hills, the nearer one darker
    box(g, 5, 20, 20, 21, HILL)
    box(g, 6, 19, 12, 19, HILL)
    box(g, 7, 18, 11, 18, HILL)
    box(g, 8, 17, 10, 17, HILL)
    box(g, 9, 16, 9, 16, HILL)
    box(g, 13, 21, 20, 21, HILL_DARK)
    box(g, 14, 20, 20, 20, HILL_DARK)
    box(g, 15, 19, 19, 19, HILL_DARK)
    box(g, 16, 18, 18, 18, HILL_DARK)
    # Its caption, in lime, and a mark beside it
    box(g, 5, 24, 12, 25, LIME)
    box(g, 17, 24, 20, 25, MARK)
    img = Image.new('RGBA', (N * CELL, N * CELL), (0, 0, 0, 0))
    px = img.load()
    for y in range(N):
        for x in range(N):
            if g[y][x]:
                for j in range(CELL):
                    for i in range(CELL):
                        px[x * CELL + i, y * CELL + j] = g[y][x]
    return img


def main():
    out = Path(sys.argv[1])
    a, b = pose(False), pose(True)
    atlas = Image.new('RGBA', (512, 256), (0, 0, 0, 0))
    atlas.paste(a, (0, 0))
    atlas.paste(b, (256, 0))
    atlas.save(out / 'SCREENSHOTS.png', optimize=True)
    a.save(out / 'SCREENSHOTS-still.png', optimize=True)


if __name__ == '__main__':
    main()
