#!/usr/bin/env python3
"""The README's drawn pictures, from the design system.

    res/readme/hero-light.png, hero-dark.png       the handhelds' banner: their
                                                   3D renders (design/handhelds/models/),
                                                   the lockup and one line
    res/readme/numbers-light.png, numbers-dark.png 2 s back in your game, and
                                                   the systems, handhelds and
                                                   languages, each with its
                                                   icon from site/pixel/icons/
    res/readme/btn-<name>-light.png, -dark.png     the README's buttons:
                                                   download, board, discord,
                                                   bug, idea

tools/readme-art.html draws each one, and headless Chrome takes it at 1x, as
tools/readme-shots.py takes the File Transfer page. The PNGs are transparent
outside their rounded shapes, so they sit on GitHub's light and dark pages.
The README picks the file for each theme with <picture>.

    python3 tools/readme-art.py [--chrome PATH]   draw them all
    python3 tools/readme-art.py --check           fail if one is stale
                                                  (make check-facts)

The version on the Download button and the banner, and the systems,
handhelds and languages they count, are tools/facts.py's: the newest release
notes, config/systems.cfg's shelves, zyperos.com's handheld pages and
tools/i18n.py's languages. Each drawing writes what it was drawn from, and
each picture's SHA-256, to res/readme/readme-art.json, and --check holds
them to the facts as they are now: a release, a new system, handheld or
language, or a picture changed by other hands, asks for this to run again.
It needs Google Chrome, so make check only checks; run it, after
the handhelds' renders change too, and commit what it writes. The two live
pictures, the Board's state and the community's numbers, are drawn by the
Board itself (portal/, /board/readme*.png).
"""
import argparse
import hashlib
import json
import os
import subprocess
import sys
import tempfile
from pathlib import Path

import facts

ROOT = Path(__file__).resolve().parents[1]
CHROME = "/Applications/Google Chrome.app/Contents/MacOS/Google Chrome"
OUT = ROOT / "res/readme"
STAMP = OUT / "readme-art.json"

# kind -> (width, height)
PICTURES = {"hero": (1280, 600), "numbers": (1280, 230),
            **{f"btn-{b}": (360, 76) for b in ("download", "board", "discord", "bug", "idea")}}
# The facts each picture shows
SHOWS = {"hero": ("release", "handhelds", "systems"), "numbers": ("systems", "handhelds", "languages"),
         "btn-download": ("release",)}


def drawn_from():
    f = facts.facts(ROOT)
    return {"release": f["release"], **facts.counts(f)}


def sha(path):
    return hashlib.sha256(path.read_bytes()).hexdigest()


def stale():
    """Each way the pictures and their record disagree with the facts now"""
    if not STAMP.exists():
        return [f"no {STAMP.relative_to(ROOT)}: run python3 tools/readme-art.py and commit what it writes"]
    stamp = json.loads(STAMP.read_text(encoding="utf-8"))
    now, problems = drawn_from(), []
    for key, value in now.items():
        was = stamp["drawn_from"].get(key)
        if was != value:
            kinds = [k for k, shows in SHOWS.items() if key in shows]
            problems.append(f"res/readme/{{{','.join(kinds)}}}-*.png show {was} for {key}; the repository has {value} "
                            "(tools/facts.py): run python3 tools/readme-art.py (Google Chrome) and commit the pictures")
    for name, digest in stamp["pictures"].items():
        path = OUT / name
        if not path.exists() or sha(path) != digest:
            problems.append(f"res/readme/{name} is not the picture tools/readme-art.py drew (its SHA-256 in "
                            f"{STAMP.relative_to(ROOT)} differs): run python3 tools/readme-art.py and commit it")
    for kind in PICTURES:
        for theme in ("light", "dark"):
            if f"{kind}-{theme}.png" not in stamp["pictures"]:
                problems.append(f"{STAMP.relative_to(ROOT)} has no {kind}-{theme}.png: run python3 tools/readme-art.py")
    return problems


def glyphs(*names):
    """design/pixel/glyphs' sprites, as rows, for the page to draw"""
    out = {}
    for n in names:
        rows = (ROOT / f"design/pixel/glyphs/{n}.txt").read_text().splitlines()
        out[n] = [r for r in rows if r and not r.startswith("#")]
    return out


def main():
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("--chrome", default=os.environ.get("CHROME", CHROME))
    ap.add_argument("--check", action="store_true", help="fail if a picture is stale (no Chrome needed)")
    a = ap.parse_args()
    if a.check:
        problems = stale()
        for p in problems:
            print("  FAIL " + p)
        if problems:
            return 1
        print(f"readme-art: res/readme's pictures show {', '.join(f'{v} {k}' for k, v in drawn_from().items())}, as the repository says")
        return 0
    now = drawn_from()
    page = (ROOT / "tools/readme-art.html").as_uri()
    query = {"v": now["release"], "g": json.dumps(glyphs("bug", "idea"), separators=(",", ":")),
             **{k: str(v) for k, v in now.items() if k != "release"}}
    from urllib.parse import urlencode
    with tempfile.TemporaryDirectory() as profile:
        for kind, (w, h) in PICTURES.items():
            for theme in ("light", "dark"):
                out = OUT / f"{kind}-{theme}.png"
                before = out.stat().st_mtime if out.exists() else 0
                # A profile of its own: a shared one can hold a second headless Chrome forever
                subprocess.run([a.chrome, "--headless=new", "--disable-gpu", "--hide-scrollbars", "--no-first-run",
                                f"--user-data-dir={profile}", "--allow-file-access-from-files",
                                "--default-background-color=00000000", "--force-device-scale-factor=1",
                                "--virtual-time-budget=3000", f"--window-size={w},{h}", f"--screenshot={out}",
                                page + "?" + urlencode({**query, "k": kind, "t": theme})],
                               capture_output=True, timeout=120)
                # Chrome can exit non-zero after it wrote the picture: judge by the file
                if not out.exists() or out.stat().st_mtime <= before:
                    sys.exit(f"readme-art: Chrome did not draw {out.relative_to(ROOT)}")
                print(out.relative_to(ROOT))
    record(now)
    print(STAMP.relative_to(ROOT))
    return 0


def record(now):
    """Write what the pictures were drawn from, and each one's SHA-256"""
    pictures = {f"{kind}-{theme}.png": sha(OUT / f"{kind}-{theme}.png") for kind in PICTURES for theme in ("light", "dark")}
    STAMP.write_text(json.dumps({"about": "What tools/readme-art.py drew res/readme's pictures from, and each one's SHA-256: "
                                          "--check (make check-facts) holds them to tools/facts.py's facts. Written by it; never by hand.",
                                 "drawn_from": now, "pictures": pictures}, indent=2) + "\n", encoding="utf-8")


if __name__ == "__main__":
    sys.exit(main())
