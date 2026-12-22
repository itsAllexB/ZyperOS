#!/usr/bin/env python3
"""tools/facts.py and tools/readme-art.py --check on a scratch copy of the
files they read (make check-facts runs it): the tree as it is passes, and
each way a fact goes stale fails, with the file and line that says it, what
the source says now, and what to run or edit.

    python3 tools/facts-check.py

Each case copies what tools/facts.py says it reads (its INPUTS) into a
folder of its own, with the two scripts, changes one thing there, and runs
them there, so nothing in the tree is touched. The Discord bot's answers are
read through Node when it is here (they are made from discord/worker/src/
facts.js as the Worker runs); without Node that case says it skipped.
"""
import json
import re
import shutil
import subprocess
import sys
import tempfile
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT / "tools"))
import facts  # noqa: E402

failures = 0


def ck(cond, what):
    global failures
    if not cond:
        failures += 1
        print("  FAIL: " + what)


def tree(tmp, name):
    """A copy of every file the scripts read, under tmp/name: the README's
    pictures' own inputs too, as res/readme/readme-art.json lists them"""
    out = Path(tmp) / name
    drawn = json.loads((ROOT / "res/readme/readme-art.json").read_text(encoding="utf-8")).get("inputs", {})
    for pattern in facts.INPUTS + ["tools/facts.py", "tools/readme-art.py"] + sorted(drawn):
        for src in ROOT.glob(pattern):
            if src.is_file():
                dst = out / src.relative_to(ROOT)
                dst.parent.mkdir(parents=True, exist_ok=True)
                shutil.copy2(src, dst)
    return out


def run(t, script, *args):
    r = subprocess.run([sys.executable, "-B", str(t / "tools" / script), *args], capture_output=True, text=True, cwd=t)
    return r.returncode, r.stdout + r.stderr


def edit(t, path, old, new, count=1):
    p = t / path
    text = p.read_text(encoding="utf-8")
    if old not in text:
        raise SystemExit(f"facts-check: {path} no longer has {old!r}: the case needs a new anchor")
    p.write_text(text.replace(old, new, count), encoding="utf-8")


def says(out, *parts):
    """Some line of the output has every part"""
    return any(all(p in line for p in parts) for line in out.splitlines())


def main():
    with tempfile.TemporaryDirectory() as tmp:
        f = facts.facts(ROOT)
        systems, handhelds, langs, release = len(f["systems"]), len(f["handhelds"]), len(f["languages"]), f["release"]

        # The tree as it is
        t = tree(tmp, "clean")
        rc, out = run(t, "facts.py", "--check")
        ck(rc == 0, "the tree as it is: facts.py --check failed:\n" + out)
        rc, out = run(t, "readme-art.py", "--check")
        ck(rc == 0, "the tree as it is: readme-art.py --check failed:\n" + out)
        rc, out = run(t, "facts.py")
        shown = json.loads(out) if rc == 0 else {}
        ck(shown.get("counts") == {"systems": systems, "handhelds": handhelds, "languages": langs},
           f"facts.py prints the counts it checks: {shown.get('counts')}")

        # A new system on the shelves: every place that counts them, the
        # README's pictures and the bot's facts
        t = tree(tmp, "system")
        with open(t / "config/systems.cfg", "a", encoding="utf-8") as cfg:
            cfg.write("sys|Test Console|Test Console|testcore|TESTC|TESTC.png|123456|tst\n")
        rc, out = run(t, "facts.py", "--check")
        n = systems + 1
        ck(rc == 1, "a new system: facts.py --check passed")
        ck(says(out, "README.md:", f"{systems} systems", f"{n}", "config/systems.cfg"),
           "a new system: no line for the README's count:\n" + out)
        ck(says(out, "site/index.html:", f"{systems} systems", f"{n}"), "a new system: no line for the landing page's count:\n" + out)
        ck(says(out, "README.md:", "Test Console", "Supported systems"), "a new system: the README's Supported systems not held to it:\n" + out)
        ck(says(out, "docs/guide.md:", "Roms/Test Console"), "a new system: the guide's table not held to it:\n" + out)
        ck(says(out, "site/index.html", "data-art", "TESTC"), "a new system: the landing page's art not held to it:\n" + out)
        rc, out = run(t, "readme-art.py", "--check")
        ck(rc == 1 and says(out, "numbers", f"{systems}", f"{n}", "tools/readme-art.py"),
           "a new system: readme-art.py --check did not ask for new pictures:\n" + out)

        # A count reworded by hand
        t = tree(tmp, "reworded")
        edit(t, "README.md", f"One system for {handhelds} handhelds", f"One system for {handhelds + 1} handhelds")
        rc, out = run(t, "facts.py", "--check")
        ck(rc == 1 and says(out, "README.md:9:", f"{handhelds + 1} handhelds", f"{handhelds}", "site/handhelds"),
           "a count edited by hand: not caught:\n" + out)

        # A new sentence with a count, where no one listed it
        t = tree(tmp, "newplace")
        edit(t, "site/handhelds/r36h.html", "\n---\n", "\n---\n<p>All 44 systems are on its shelves.</p>\n")
        rc, out = run(t, "facts.py", "--check")
        ck(rc == 1 and says(out, "site/handhelds/r36h.html:", "44 systems", f"{systems}"), "a new count in a page: not caught:\n" + out)
        # ... and a count of something else, in the list of those, passes
        t = tree(tmp, "other")
        edit(t, "site/handhelds/r36h.html", "\n---\n", "\n---\n<p>Sync keeps two handhelds the same.</p>\n")
        rc, out = run(t, "facts.py", "--check")
        ck(rc == 0, "two handhelds (not the total) failed:\n" + out)

        # A new language
        t = tree(tmp, "language")
        edit(t, "tools/i18n.py", '    ("ko", "한국어", "LANG_KO", "none"),\n',
             '    ("ko", "한국어", "LANG_KO", "none"),\n    ("nl", "Nederlands", "LANG_NL", "n1"),\n')
        rc, out = run(t, "facts.py", "--check")
        ck(rc == 1 and says(out, "README.md:", "languages", f"{langs + 1}", "tools/i18n.py"), "a new language: the README not held to it:\n" + out)
        ck(says(out, "site/index.html:", "inLanguage", '"nl"'), "a new language: the landing page's inLanguage not held to it:\n" + out)

        # A new handheld's page: the counts, the new ones and the lists
        t = tree(tmp, "handheld")
        page = (t / "site/handhelds/r36xx.html").read_text(encoding="utf-8")
        page = re.sub(r"^name: .*$", "name: Test Handheld", page, count=1, flags=re.M)
        page = re.sub(r"^short: .*$", "short: Testheld", page, count=1, flags=re.M)
        page = re.sub(r"^since: .*$", f"since: {release}", page, count=1, flags=re.M)
        (t / "site/handhelds/testheld.html").write_text(page, encoding="utf-8")
        rc, out = run(t, "facts.py", "--check")
        ck(rc == 1 and says(out, "README.md:9:", f"{handhelds} handhelds", f"{handhelds + 1}"), "a new handheld: the README's count:\n" + out)
        ck(says(out, "README.md:", "more handhelds", f"{len(f['new_handhelds']) + 1}"), "a new handheld: the README's New in:\n" + out)
        ck(says(out, "README.md:", "Testheld"), "a new handheld: the README's handhelds not held to it:\n" + out)
        ck(says(out, "site/llms.txt:", "Testheld"), "a new handheld: llms.txt not held to it:\n" + out)
        # ... but a clone board's page is not a handheld of its own
        t = tree(tmp, "clone")
        (t / "site/handhelds/testclone.html").write_text(page.replace("\n---\n", "\nclone: yes\n---\n", 1), encoding="utf-8")
        rc, out = run(t, "facts.py", "--check")
        ck(rc == 0, "a clone board's page counted as a handheld:\n" + out)

        # A release: its notes are in, nothing else moved
        t = tree(tmp, "release")
        shutil.copy2(t / f"docs/releases/v{release}.md", t / "docs/releases/v9.9.9.md")
        rc, out = run(t, "facts.py", "--check")
        ck(rc == 1 and says(out, "README.md:", f"New in {release}", "9.9.9", "docs/releases"), "a release: the README's New in:\n" + out)
        ck(says(out, "site/release.json", release, "9.9.9"), "a release: site/release.json:\n" + out)
        ck(says(out, "site/llms.txt:", release, "9.9.9"), "a release: llms.txt:\n" + out)
        rc, out = run(t, "readme-art.py", "--check")
        ck(rc == 1 and says(out, release, "9.9.9"), "a release: the README's Download button and banner:\n" + out)
        # ... and a release candidate's notes are not a release
        t = tree(tmp, "candidate")
        shutil.copy2(t / f"docs/releases/v{release}.md", t / "docs/releases/v9.9.9-rc.1.md")
        rc, out = run(t, "facts.py", "--check")
        ck(rc == 0, "a release candidate's notes counted as a release:\n" + out)

        # Generated text edited by hand
        t = tree(tmp, "byhand")
        edit(t, "discord/worker/src/facts.js", f'"update_battery": {f["update_battery"]}', '"update_battery": 1')
        rc, out = run(t, "facts.py", "--check")
        ck(rc == 1 and says(out, "discord/worker/src/facts.js", "python3 tools/facts.py --write"), "the bot's facts edited by hand:\n" + out)
        t = tree(tmp, "picture")
        with open(t / "res/readme/numbers-light.png", "ab") as png:
            png.write(b"\0")
        rc, out = run(t, "readme-art.py", "--check")
        ck(rc == 1 and says(out, "res/readme/numbers-light.png", "tools/readme-art.py"), "a picture changed by hand:\n" + out)
        # What the pictures are drawn from, changed under them: the page, an
        # icon, a handheld's render, a font, a glyph
        for path in ("tools/readme-art.html", "site/pixel/icons/sd.png", "design/handhelds/models/pixel2-poster.webp",
                     "design/fonts/title.ttf", "design/pixel/glyphs/bug.txt"):
            t = tree(tmp, "drawn-from-" + Path(path).name)
            if not (t / path).is_file():
                ck(False, f"{path}: not among what res/readme/readme-art.json says the pictures were drawn from")
                continue
            with open(t / path, "ab") as changed:
                changed.write(b"\n")
            rc, out = run(t, "readme-art.py", "--check")
            ck(rc == 1 and says(out, path, "python3 tools/readme-art.py"), f"{path} changed under the pictures:\n" + out)
        # ... and a record that does not say what they were drawn from
        t = tree(tmp, "drawn-from-none")
        stamp = json.loads((t / "res/readme/readme-art.json").read_text(encoding="utf-8"))
        stamp.pop("inputs", None)
        (t / "res/readme/readme-art.json").write_text(json.dumps(stamp), encoding="utf-8")
        rc, out = run(t, "readme-art.py", "--check")
        ck(rc == 1 and says(out, "res/readme/readme-art.json", "python3 tools/readme-art.py"),
           "a record without what the pictures were drawn from:\n" + out)

        # Lists written by hand
        t = tree(tmp, "card")
        readme = (t / "README.md").read_text(encoding="utf-8")
        card = re.search(r'<td align="center"><a href="https://zyperos.com/handhelds/batlexp-g350/">.*?</td>\n', readme).group(0)
        (t / "README.md").write_text(readme.replace(card, ""), encoding="utf-8")
        rc, out = run(t, "facts.py", "--check")
        ck(rc == 1 and says(out, "README.md", "batlexp-g350", "site/devices.json"), "a handheld's card gone from the README:\n" + out)
        t = tree(tmp, "supported")
        edit(t, "README.md", "ColecoVision, Vectrex,", "ColecoVision,")
        rc, out = run(t, "facts.py", "--check")
        ck(rc == 1 and says(out, "README.md", "Vectrex", "config/systems.cfg"), "a system gone from the README's Supported systems:\n" + out)
        t = tree(tmp, "types")
        edit(t, "docs/guide.md", "| `Roms/Vectrex` | `.vec` `.bin` `.zip` |", "| `Roms/Vectrex` | `.vec` `.zip` |")
        rc, out = run(t, "facts.py", "--check")
        ck(rc == 1 and says(out, "docs/guide.md:", "Roms/Vectrex", ".bin"), "a file type gone from the guide's table:\n" + out)
        t = tree(tmp, "blogtypes")
        edit(t, "site/blog/zyperos-systems-and-folders.html", "<code>Roms/Vectrex</code></td><td><code>.vec</code> <code>.bin</code>",
             "<code>Roms/Vectrex</code></td><td><code>.vec</code>")
        rc, out = run(t, "facts.py", "--check")
        ck(rc == 1 and says(out, "site/blog/zyperos-systems-and-folders.html:", "Roms/Vectrex", ".bin"), "a file type gone from the blog's table:\n" + out)
        t = tree(tmp, "art")
        edit(t, "site/index.html", 'data-art="VB"', 'data-art="VBX"')
        rc, out = run(t, "facts.py", "--check")
        ck(rc == 1 and says(out, "site/index.html", "data-art", "VB"), "a system's art gone from the landing page:\n" + out)
        t = tree(tmp, "llms")
        edit(t, "site/llms.txt", f"The latest release, {release},", "The latest release, 1.0.0,")
        rc, out = run(t, "facts.py", "--check")
        ck(rc == 1 and says(out, "site/llms.txt:3:", "1.0.0", release), "llms.txt's latest release:\n" + out)
        t = tree(tmp, "battery")
        edit(t, "src/sysupdate.h", "#define SU_MIN_BATTERY ", "#define SU_MIN_BATTERY 1")
        rc, out = run(t, "facts.py", "--check")
        ck(rc == 1 and says(out, "docs/guide.md:", "% battery", "src/sysupdate.h"), "System Update's battery floor in the guide:\n" + out)
        ck(says(out, "discord/worker/src/facts.js", "tools/facts.py --write"), "System Update's battery floor in the bot's facts:\n" + out)
        run(t, "facts.py", "--write")
        rc, out = run(t, "facts.py", "--check")
        ck(rc == 1 and not says(out, "discord/worker/src/facts.js") and says(out, "docs/guide.md:"),
           "--write did not make the bot's facts current, or made the guide's text:\n" + out)
        t = tree(tmp, "same")
        edit(t, "src/p2.c", '"ARCADE", "MAME",', '"ARCADE", "MAME", "N64",')
        rc, out = run(t, "facts.py", "--check")
        ck(rc == 1 and says(out, "README.md:", "Same Buttons", f"{len(f['same_buttons']) + 1}", "src/p2.c"),
           "a system more for Same Buttons: the README's count of them:\n" + out)
        t = tree(tmp, "bios")
        edit(t, "discord/worker/src/answers.js", "`scph5501.bin`", "`scph9999.bin`")
        rc, out = run(t, "facts.py", "--check")
        ck(rc == 1 and says(out, "discord/worker/src/answers.js:", "scph9999.bin", "docs/guide.md"), "a BIOS file the guide does not name, in the bot:\n" + out)

        # The bot's answers, as the Worker makes them from its facts
        node = shutil.which("node")
        if not node:
            print("  skipped: the bot's answers (no Node)")
        else:
            src = (ROOT / "discord/worker/src/answers.js").as_uri()
            r = subprocess.run([node, "--input-type=module", "-e",
                                f"import {{ ANSWERS }} from {json.dumps(src)}; console.log(JSON.stringify(ANSWERS))"],
                               capture_output=True, text=True)
            answers = json.loads(r.stdout) if r.returncode == 0 else {}
            ck(r.returncode == 0, "the bot's answers do not load:\n" + r.stderr)
            if answers:
                for name in f["installer"]:
                    ck(name["name"] in answers["install"]["text"], f"the bot's install answer does not name the {name['name']}")
                for p in f["profiles"]:
                    ck(p["name"] in answers["wifi"]["text"], f"the bot's Wi-Fi answer does not name the {p['name']}")
                ck(f"{f['update_battery']}% battery" in answers["update"]["text"], "the bot's update answer: not System Update's battery floor")
                for a in answers.values():
                    ck(len(a["text"]) <= 4096, f"{a['title']}: over Discord's 4096 characters an embed")

    if failures:
        print(f"facts-check: {failures} failed")
        return 1
    print("facts-check: the tree passes; a new system, handheld, language and release, counts and lists edited by hand, "
          "generated text and pictures edited by hand, and what the pictures are drawn from, each fail with the place and the fix")
    return 0


if __name__ == "__main__":
    sys.exit(main())
