#!/usr/bin/env python3
"""The Board's pixel scenes, from res/pixel/ (tools/pixelart.py reads it).

Zyper's head is res/web/zyper.svg as tools/genzyper.py draws it; the things
beside him are res/pixel/things/, each with the one cell of outline round it
that he has (DESIGN.md 10.1). Writes:

    web/portal/public/board/dev-art.svg     For developers: Zyper at his laptop
    web/portal/public/board/rank-*.svg      each rank's mark (res/pixel/ranks/):
                                        pup, barker, fetcher, tracker, guard,
                                        leader
    res/readme/board-step-*.png         the blog's five steps of an item:
                                        new, board, progress, test, released

The PNGs are transparent, 3 px a cell, crisp on the blog's light and dark
grounds.

    python3 tools/board-art.py            write them
    python3 tools/board-art.py --check    fail if what is written is stale

Run it again after a sprite or Zyper's head changes, and commit what it
writes.
"""
import re
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
import pixelart as px  # noqa: E402

ROOT = px.ROOT
STEPS = ("new", "board", "progress", "test", "released")
# The ranks in order, as RANKS in web/portal/src/bones.js
RANK_ART = ("pup", "barker", "fetcher", "tracker", "guard", "leader")


def zyper():
    """Zyper's head as rows of palette letters: zyper.svg's paths are whole cells."""
    text = (ROOT / "res/web/zyper.svg").read_text()
    w, h = map(int, re.search(r'viewBox="0 0 (\d+) (\d+)"', text).groups())
    letter = {v.lower(): k for k, v in px.palette().items() if v and v.startswith("#")}
    c = [["."] * w for _ in range(h)]
    for fill, d in re.findall(r'<path fill="(#[0-9A-Fa-f]{6})" d="([^"]+)"', text):
        if fill.lower() not in letter:
            raise SystemExit(f"board-art: Zyper's {fill} is not in res/pixel/palette.txt")
        for x, y, n in re.findall(r"M(\d+) (\d+)h(\d+)", d):
            for i in range(int(n)):
                c[int(y)][int(x) + i] = letter[fill.lower()]
    return ["".join(r) for r in c]


def outputs():
    dev = px.place(61, 29, [(zyper(), 0, 0), (px.outlined(px.load("things/laptop")), 29, 8)])
    yield ROOT / "web/portal/public/board/dev-art.svg", px.svg(dev).encode()
    for name in RANK_ART:
        yield ROOT / f"web/portal/public/board/rank-{name}.svg", px.svg(px.outlined(px.load(f"ranks/{name}"))).encode()
    for name in STEPS:
        yield ROOT / f"res/readme/board-step-{name}.png", px.png(px.outlined(px.load(f"things/step-{name}")), 3)


def main():
    check = "--check" in sys.argv
    stale = []
    for path, data in outputs():
        if check:
            if not path.is_file() or path.read_bytes() != data:
                stale.append(str(path.relative_to(ROOT)))
        else:
            path.write_bytes(data)
    if stale:
        raise SystemExit("board-art: stale, run tools/board-art.py: " + ", ".join(stale))
    print("board-art: " + ("up to date" if check else "dev-art.svg and the blog's board-step-*.png"))


if __name__ == "__main__":
    main()
