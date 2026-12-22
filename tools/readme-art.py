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

tools/readme-art.html draws each one, and one headless Chrome takes them all
at 1x, over the DevTools protocol as tools/readme-shots.py takes the File
Transfer page: each once the page says it is drawn (its fonts in, its
pictures decoded, its labels fitted), so a run gives the same bytes each
time. The PNGs are transparent outside their rounded shapes, so they sit on
GitHub's light and dark pages. The README picks the file for each theme
with <picture>.

    python3 tools/readme-art.py [--chrome PATH]   draw them all
    python3 tools/readme-art.py --out DIR         draw them into DIR instead
                                                  (tools/readme-art-check.py)
    python3 tools/readme-art.py --check           fail if one is stale
                                                  (make check-facts)

The version on the Download button and the banner, and the systems,
handhelds and languages they count, are tools/facts.py's: the newest release
notes, config/systems.cfg's shelves, zyperos.com's handheld pages and
tools/i18n.py's languages. Each drawing writes what it was drawn from to
res/readme/readme-art.json: those facts, the SHA-256 of the page and of
every file it loaded (the fonts, the lockup, the handhelds' renders, the
icons) and of the glyphs handed to it, and each picture's SHA-256. --check
holds them to the tree as it is now: a release, a new system, handheld or
language, a changed icon, render, font or glyph, a change to the page, or a
picture changed by other hands, asks for this to run again. It needs Google
Chrome, so make check only checks; run it and commit what it writes. The two live
pictures, the Board's state and the community's numbers, are drawn by the
Board itself (portal/, /board/readme*.png).
"""
import argparse
import base64
import hashlib
import importlib.util
import json
import os
import queue
import subprocess
import sys
import tempfile
import threading
import time
from pathlib import Path
from urllib.parse import unquote, urlencode, urlparse

import facts

ROOT = Path(__file__).resolve().parents[1]
OUT = ROOT / "res/readme"
STAMP = OUT / "readme-art.json"

# kind -> (width, height)
PICTURES = {"hero": (1280, 600), "numbers": (1280, 230),
            **{f"btn-{b}": (360, 76) for b in ("download", "board", "discord", "bug", "idea")}}
# The glyphs the tool hands the page (design/pixel/glyphs/<name>.txt)
GLYPHS = ("bug", "idea")
# The facts each picture shows
SHOWS = {"hero": ("release", "handhelds", "systems"), "numbers": ("systems", "handhelds", "languages"),
         "btn-download": ("release",)}


def drawn_from():
    f = facts.facts(ROOT)
    return {"release": f["release"], **facts.counts(f)}


def shown(path):
    """A path as the tree names it, when it is in the tree"""
    path = path.resolve()
    return path.relative_to(ROOT) if path.is_relative_to(ROOT) else path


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
    if not stamp.get("inputs"):
        problems.append(f"{STAMP.relative_to(ROOT)} does not say which files the pictures were drawn from (the page "
                        "and what it loads): run python3 tools/readme-art.py (Google Chrome) and commit what it writes")
    for path, digest in stamp.get("inputs", {}).items():
        if not (ROOT / path).is_file():
            problems.append(f"{path}, which res/readme's pictures were drawn from, is gone: run python3 "
                            "tools/readme-art.py (Google Chrome) and commit the pictures")
        elif sha(ROOT / path) != digest:
            problems.append(f"{path} changed since res/readme's pictures were drawn from it (its SHA-256 in "
                            f"{STAMP.relative_to(ROOT)} differs): run python3 tools/readme-art.py (Google Chrome) "
                            "and commit the pictures")
    return problems


def shots():
    """tools/readme-shots.py, for its Chrome (find_chrome) and its DevTools
    client; loaded only to draw, so --check needs neither"""
    spec = importlib.util.spec_from_file_location("readme_shots", ROOT / "tools/readme-shots.py")
    rs = importlib.util.module_from_spec(spec)
    spec.loader.exec_module(rs)
    return rs


# Chrome lowers the priority of a renderer it does not count as in front,
# and with a headless window of a button's size (360 x 76) it did: on macOS
# the renderers then ran as background processes (PRI 4), which a busy Mac
# gives no time, and the picture never came (2026-12-20, at load 270: 3 of 6
# such runs hung past 60 s and 2 took 20 s, their renderers at PRI 4 and 0%
# CPU; a 600 x 200 window, or --disable-renderer-backgrounding, drew 6 of 6
# in a second). These keep the page's renderer at the priority of one in
# front, as tools/play-check.py's CHROME_FLAGS do.
IN_FRONT = ["--disable-renderer-backgrounding", "--disable-background-timer-throttling",
            "--disable-backgrounding-occluded-windows"]


def ended(pids, seconds):
    """Wait until none of these processes, Chrome's and not ours, runs:
    the ones that still do when `seconds` are over"""
    end = time.monotonic() + seconds
    while True:
        left = []
        for pid in pids:
            try:
                os.kill(pid, 0)
            except ProcessLookupError:
                continue
            left.append(pid)
        if not left or time.monotonic() > end:
            return left
        time.sleep(0.02)


def draw(chrome, out, now):
    """Every picture into `out`, in one headless Chrome over DevTools, and
    the files of the tree the pages loaded, as paths from its top. Chrome's
    output goes to a file of its own, never to ours: Google Chrome starts
    its updater with it, which lives on 20 s or more after Chrome, so
    whoever reads our output to its end would wait for the updater too."""
    rs = shots()

    class Tab(rs.DevTools):
        """readme-shots.py's DevTools, keeping the events a call reads past"""

        def __init__(self, url):
            super().__init__(url)
            self.events, self.loaded = [], set()

        def seen(self, m):
            self.events.append(m)
            if m.get("method") == "Network.requestWillBeSent":
                self.loaded.add(m["params"]["request"]["url"])

        def _message(self):
            while True:
                text = super()._message()
                m = json.loads(text)
                if "id" in m:
                    return text
                self.seen(m)

        def load(self, url):
            """Open url, and return once the load event of that very page
            (its loader's) has fired"""
            went = self.call("Page.navigate", url=url)
            if went.get("errorText"):
                raise RuntimeError(f"{url}: {went['errorText']}")

            def loaded():
                return any(e.get("method") == "Page.lifecycleEvent" and e["params"]["name"] == "load"
                           and e["params"]["loaderId"] == went["loaderId"] for e in self.events)
            while not loaded():
                m = json.loads(rs.DevTools._message(self))
                if "method" in m:
                    self.seen(m)
            self.events.clear()

    page = (ROOT / "tools/readme-art.html").as_uri()
    query = {"v": now["release"], "g": json.dumps(glyphs(*GLYPHS), separators=(",", ":")),
             **{k: str(v) for k, v in now.items() if k != "release"}}
    out.mkdir(parents=True, exist_ok=True)
    with tempfile.TemporaryDirectory(prefix="zyperos-readme-art-") as tmp:
        log = Path(tmp) / "chrome.txt"
        # Chrome says where its DevTools listen on its stderr, which comes
        # here line by line and goes on to the log: read until that line, or
        # until Chrome ends without it, a minute at most (a loaded Mac starts
        # Chrome slowly, as tools/portal-check.py found)
        browser = subprocess.Popen([chrome, "--headless=new", "--remote-debugging-port=0",
                                    f"--user-data-dir={Path(tmp) / 'profile'}", "--no-first-run",
                                    "--no-default-browser-check", "--disable-gpu", "--hide-scrollbars",
                                    "--allow-file-access-from-files", "--disable-background-networking",
                                    "--disable-component-update", "--disable-sync", "--no-pings", *IN_FRONT],
                                   stdin=subprocess.DEVNULL, stdout=subprocess.DEVNULL, stderr=subprocess.PIPE)
        lines = queue.Queue()

        def keep():
            with open(log, "wb") as f:
                for line in browser.stderr:
                    f.write(line)
                    f.flush()
                    lines.put(line)
            lines.put(None)
        threading.Thread(target=keep, daemon=True).start()
        # Chrome's processes beside the browser, as it lists them itself: its
        # network service keeps the profile's cache and state
        others = []
        try:
            while True:
                try:
                    line = lines.get(timeout=60)
                except queue.Empty:
                    line = None
                if line is None:
                    raise RuntimeError(rs.chrome_failed(log, browser.poll()))
                if line.startswith(b"DevTools listening on ws://"):
                    break
            where = line.split(b"ws://", 1)[1].decode().strip()
            host = where.split("/", 1)[0]
            whole = rs.DevTools("ws://" + where)
            target = whole.call("Target.createTarget", url="about:blank")["targetId"]
            tab = Tab(f"ws://{host}/devtools/page/{target}")
            tab.call("Page.enable")
            tab.call("Page.setLifecycleEventsEnabled", enabled=True)
            tab.call("Network.enable")
            for kind, (w, h) in PICTURES.items():
                for theme in ("light", "dark"):
                    name = f"{kind}-{theme}.png"
                    try:
                        tab.call("Emulation.setDeviceMetricsOverride", width=w, height=h, deviceScaleFactor=1, mobile=False)
                        tab.load(page + "?" + urlencode({**query, "k": kind, "t": theme}))
                        drawn = tab.call("Runtime.evaluate", expression="drawn", awaitPromise=True)
                        if "exceptionDetails" in drawn:
                            raise RuntimeError(f"the page did not draw: {drawn['exceptionDetails']}")
                        # Clear where the page draws nothing, as GitHub's page shows through there
                        tab.call("Emulation.setDefaultBackgroundColorOverride", color={"r": 0, "g": 0, "b": 0, "a": 0})
                        shot = tab.call("Page.captureScreenshot", format="png",
                                        clip={"x": 0, "y": 0, "width": w, "height": h, "scale": 1})
                    except (RuntimeError, OSError, EOFError) as e:
                        raise RuntimeError(f"{name}: {e or type(e).__name__}") from e
                    (out / name).write_bytes(base64.b64decode(shot["data"]))
                    print(shown(out / name))
                    others = [p["id"] for p in whole.call("SystemInfo.getProcessInfo")["processInfo"]
                              if p["id"] != browser.pid]
            files = set()
            for url in tab.loaded:
                u = urlparse(url)
                if u.scheme != "file":
                    continue
                path = Path(unquote(u.path)).resolve()
                if not path.is_relative_to(ROOT):
                    raise RuntimeError(f"the page loaded {path}, outside the tree")
                files.add(path.relative_to(ROOT).as_posix())
            return files
        finally:
            browser.terminate()
            try:
                browser.wait(timeout=30)
            except subprocess.TimeoutExpired:
                browser.kill()
                browser.wait()
            # The browser does not wait for its network service, which still
            # writes into the profile as it ends: the folder is removed once
            # they are all gone, not while one writes there
            left = ended(others, 30)
            if left:
                raise RuntimeError(f"Chrome's processes {left} still run 30 s after it ended")


def glyphs(*names):
    """design/pixel/glyphs' sprites, as rows, for the page to draw"""
    out = {}
    for n in names:
        rows = (ROOT / f"design/pixel/glyphs/{n}.txt").read_text().splitlines()
        out[n] = [r for r in rows if r and not r.startswith("#")]
    return out


def main():
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("--chrome", help="the browser (default: CHROME, else Google Chrome, else one on the PATH)")
    ap.add_argument("--check", action="store_true", help="fail if a picture is stale (no Chrome needed)")
    ap.add_argument("--out", type=Path, default=OUT, help="draw into this folder instead of res/readme")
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
    try:
        files = draw(a.chrome or shots().CHROME, a.out, now)
    except (RuntimeError, OSError, EOFError) as e:
        sys.exit(f"readme-art: Chrome did not draw the pictures: {e}")
    record(a.out, now, files | {f"design/pixel/glyphs/{n}.txt" for n in GLYPHS})
    print(shown(a.out / STAMP.name))
    return 0


def record(out, now, files):
    """Write what the pictures in `out` were drawn from (the facts, and each
    of `files` with its SHA-256), and each picture's SHA-256"""
    pictures = {f"{kind}-{theme}.png": sha(out / f"{kind}-{theme}.png") for kind in PICTURES for theme in ("light", "dark")}
    inputs = {path: sha(ROOT / path) for path in sorted(files)}
    (out / STAMP.name).write_text(json.dumps({"about": "What tools/readme-art.py drew res/readme's pictures from (tools/facts.py's "
                                              "facts, and the page and every file it loaded), and each picture's SHA-256: --check "
                                              "(make check-facts) holds them to the tree. Written by it; never by hand.",
                                              "drawn_from": now, "inputs": inputs, "pictures": pictures}, indent=2) + "\n",
                                  encoding="utf-8")


if __name__ == "__main__":
    sys.exit(main())
