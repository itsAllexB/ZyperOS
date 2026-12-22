#!/usr/bin/env python3
"""tools/readme-art.py's drawing, tried (make check-readme-art): it draws
every picture of the README into a scratch folder (--out), twice, and each
run must

  - end, with Chrome's output kept out of its own (a Chrome that leaves a
    process behind, such as Google Chrome's updater, holding the pipes must
    not hold the run),
  - draw all of PICTURES, at their sizes, clear at the rounded corners and
    solid inside them, with the record of what they were drawn from: the
    facts, and each file the page loaded (the page, its fonts, icons and
    renders) and each glyph, the same files res/readme/readme-art.json
    records,
  - and give the same bytes as the other run: a redraw that changes nothing
    changes no file, so `--check`'s SHA-256s only move when a picture does.

res/readme itself is left as it is. It needs Chrome (CHROME, else where
tools/readme-shots.py finds it); without one it says so and passes.

    python3 tools/readme-art-check.py
"""
import importlib.util
import json
import struct
import subprocess
import sys
import tempfile
import zlib
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
spec = importlib.util.spec_from_file_location("readme_art", ROOT / "tools/readme-art.py")
art = importlib.util.module_from_spec(spec)
sys.path.insert(0, str(ROOT / "tools"))
spec.loader.exec_module(art)

# A whole draw of the 14 pictures takes seconds; this is only the end of a
# run that hangs, so the check fails with what it saw instead of waiting on
LIMIT = 300

failures = []


def ck(cond, what):
    if not cond:
        failures.append(what)


def rgba_rows(path, upto):
    """An 8-bit RGBA PNG's size and its first `upto` rows of bytes, no Pillow"""
    data = path.read_bytes()
    w, h, depth, ctype = struct.unpack(">IIBB", data[16:26])
    if (depth, ctype) != (8, 6):
        return (w, h), None
    at, idat = 8, b""
    while at < len(data):
        n = struct.unpack(">I", data[at:at + 4])[0]
        if data[at + 4:at + 8] == b"IDAT":
            idat += data[at + 8:at + 8 + n]
        at += 12 + n
    raw, stride, rows, prev = zlib.decompress(idat), w * 4, [], bytearray(w * 4)
    for y in range(min(upto, h)):
        f, line = raw[y * (stride + 1)], bytearray(raw[y * (stride + 1) + 1:(y + 1) * (stride + 1)])
        for i in range(stride):
            a, b, c = (line[i - 4] if i >= 4 else 0), prev[i], (prev[i - 4] if i >= 4 else 0)
            if f == 1:
                line[i] = (line[i] + a) & 255
            elif f == 2:
                line[i] = (line[i] + b) & 255
            elif f == 3:
                line[i] = (line[i] + (a + b) // 2) & 255
            elif f == 4:
                p = a + b - c
                pa, pb, pc = abs(p - a), abs(p - b), abs(p - c)
                line[i] = (line[i] + (a if pa <= pb and pa <= pc else b if pb <= pc else c)) & 255
        rows.append(line)
        prev = line
    return (w, h), rows


def draw(out):
    """One run of the tool into `out`, its output read through pipes as a
    caller's would be: what it said, or why it did not end"""
    try:
        run = subprocess.run([sys.executable, "-B", str(ROOT / "tools/readme-art.py"), "--out", str(out)],
                             capture_output=True, text=True, timeout=LIMIT)
    except subprocess.TimeoutExpired as e:
        return f"did not end in {LIMIT} s; it said:\n{e.stdout or ''}{e.stderr or ''}"
    if run.returncode:
        return f"failed ({run.returncode}):\n{run.stdout}{run.stderr}"
    return None


def main():
    chrome = art.shots().CHROME
    if not Path(chrome).exists():
        print(f"readme-art-check: SKIP, no Chrome at {chrome} (set CHROME)")
        return 0
    names = [f"{kind}-{theme}.png" for kind in art.PICTURES for theme in ("light", "dark")]
    before = {p.name: p.read_bytes() for p in art.OUT.iterdir() if p.is_file()}
    committed = json.loads(art.STAMP.read_text())
    with tempfile.TemporaryDirectory(prefix="zyperos-readme-art-") as tmp:
        runs = [Path(tmp) / "one", Path(tmp) / "two"]
        for out in runs:
            problem = draw(out)
            ck(problem is None, f"tools/readme-art.py --out {out.name} {problem}")
            if problem:
                break
        else:
            for out in runs:
                ck((out / "readme-art.json").is_file(), f"run {out.name}: no readme-art.json beside the pictures")
                if (out / "readme-art.json").is_file():
                    stamp = json.loads((out / "readme-art.json").read_text())
                    ck(stamp["drawn_from"] == art.drawn_from(), f"run {out.name}: readme-art.json says it drew "
                       f"{stamp['drawn_from']}, not the facts {art.drawn_from()}")
                    ck(sorted(stamp["pictures"]) == sorted(names), f"run {out.name}: readme-art.json records "
                       f"{sorted(stamp['pictures'])}")
                    # What the page loaded, and the glyphs the tool hands it
                    inputs = stamp.get("inputs", {})
                    for path in ("tools/readme-art.html", "design/fonts/menu.ttf", "design/fonts/title.ttf",
                                 "site/pixel/icons/sd.png", "design/handhelds/models/pixel2-poster.webp", "design/pixel/glyphs/bug.txt"):
                        ck(path in inputs, f"run {out.name}: readme-art.json does not record {path} among what the "
                           "pictures were drawn from")
                    ck(inputs == committed.get("inputs"), f"run {out.name}: drew from {sorted(inputs)}, but "
                       f"res/readme/readme-art.json records {sorted(committed.get('inputs', {}))}")
            for name in names:
                one, two = runs[0] / name, runs[1] / name
                if not (one.is_file() and two.is_file()):
                    ck(False, f"{name}: not drawn (run one: {one.is_file()}, run two: {two.is_file()})")
                    continue
                ck(one.read_bytes() == two.read_bytes(), f"{name}: the two runs drew different bytes "
                   f"({one.stat().st_size} and {two.stat().st_size}): the drawing is not the same each time")
                want = art.PICTURES[name.rsplit("-", 1)[0]]
                size, rows = rgba_rows(one, want[1] // 2 + 1)
                ck(size == want, f"{name}: {size[0]}x{size[1]}, not {want[0]}x{want[1]}")
                if rows is None:
                    ck(False, f"{name}: not an 8-bit RGBA PNG, so not clear outside its shape")
                    continue
                if size == want:
                    ck(rows[0][3] == 0, f"{name}: its top left corner is not clear (alpha {rows[0][3]}), "
                       "so it shows a box on GitHub's page")
                    # 40 px in on the middle row: inside the panel, the first
                    # number's tile and the button alike, past their rounding
                    inside = rows[want[1] // 2][40 * 4 + 3]
                    ck(inside == 255, f"{name}: not solid inside its shape (alpha {inside} at 40, {want[1] // 2})")
    after = {p.name: p.read_bytes() for p in art.OUT.iterdir() if p.is_file()}
    ck(before == after, "res/readme changed: --out must leave the tree's pictures alone")
    for f in failures:
        print("  FAIL " + f)
    if failures:
        return 1
    print(f"readme-art-check: {len(names)} pictures drawn twice into a scratch folder, the same bytes both times, "
          "clear at the corners")
    return 0


if __name__ == "__main__":
    sys.exit(main())
