#!/usr/bin/env python3
"""The facts the README, zyperos.com and the Discord bot state about
ZyperOS, worked out from where each one lives in this repository, and every
place that states one held to them.

    python3 tools/facts.py            the facts, as JSON
    python3 tools/facts.py --write    write the text made from them:
                                      discord/worker/src/facts.js
    python3 tools/facts.py --check    every place that disagrees, with its
                                      file and line, what the source says and
                                      the fix (make check-facts)

A fact copied by hand into a page goes stale the day its source changes: the
README said 13 handhelds and drew it in a picture, the landing page said
45 systems in six places, and the bot still named four handhelds and said the
R36S's clone boards had no support a release after they had it. So each fact
has one source, the text made from it is written from here (the bot's
facts.js; the README's pictures, by tools/readme-art.py from facts()), and
the text written by hand is read and checked. A change to a source cannot
merge while a place still says the old fact: make check runs this, before
every merge and on every pull request.

The facts and their sources:

  release        the newest release, the newest docs/releases/vX.Y.Z.md
                 (its notes are committed with it; a candidate's -rc.N
                 notes are not a release), and the one before it
  systems        config/systems.cfg's shelves, the Ports shelf (core
                 "port") aside: their names, tags, art, folders and files
  languages      tools/i18n.py's LANGS: their codes, and each in its own
                 words
  handhelds      zyperos.com's handheld pages (site/handhelds/), the ones
                 about the R36S's clone boards (clone: yes) aside: each
                 model a card runs, the R36XX's included, which has a board
                 row and no profile of its own; and those new in a release
                 (since)
  installer      the handhelds ZyperOS Installer offers, and which need its
                 closed files (installer-data.json, which tools/
                 installer-data.py writes from the installer's tables)
  profiles       each handheld in config/handhelds: its name, short name and
                 Wi-Fi (built in or a USB adapter), from its profile
  update_battery System Update's least battery (src/sysupdate.h)
  same_buttons   the systems Same Buttons is offered on (src/p2.c)

The live numbers (card images written, the Discord's members, GitHub's stars)
are the Board's: it draws them every hour, and nothing here counts them.

What --check reads:

  counts   every "<number> systems", "<number> handhelds" and "<number>
           languages" (in figures or in words, "45 ZyperOS systems" and
           "forty-five of ZyperOS's systems" too) in WATCHED is the total,
           unless NOT_TOTALS lists it as a count of something else: two
           handhelds that Sync keeps the same, another firmware's systems,
           the consoles a picture shows
  versions VERSION_PLACES: the README's New in, its notes' and the Board's
           links, the guide's and llms.txt's latest release,
           site/release.json
  lists    the README's handheld cards (one for each handheld with a model,
           site/devices.json) and its Supported systems; the landing
           page's system art, its list of systems and its structured
           data's languages (inLanguage);
           llms.txt's and the guide's handhelds; the guide's and the
           blog's tables of folders and file types; each handheld's
           systems on the site; the bot's BIOS files, against the guide's
  made     discord/worker/src/facts.js is what --write writes

Standard library only.
"""
import argparse
import ast
import fnmatch
import html
import json
import re
import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]

# Every file read here, as globs from the root (tools/facts-check.py copies
# them into its scratch trees)
SOURCES = ["docs/releases/v*.md", "config/systems.cfg", "config/handhelds", "tools/i18n.py",
           "site/handhelds/*.html", "site/devices.json", "android/app/src/main/assets/installer-data.json",
           "src/device/*_profile.c", "src/sysupdate.h", "src/p2.c"]
# The text checked for counts
WATCHED = ["README.md", "docs/guide.md", "site/*.html", "site/*.js", "site/llms.txt", "site/devices.json",
           "site/handhelds/*.html", "site/blog/*.html", "site/download/*.html",
           "discord/*.py", "discord/*.md", "discord/worker/src/*.js"]
MADE = "discord/worker/src/facts.js"
INPUTS = SOURCES + WATCHED + ["site/release.json", "res/readme/readme-art.json", "res/readme/hero-*.png",
                              "res/readme/numbers-*.png", "res/readme/btn-*.png"]

# Counts that are not the total, as a glob and the words around them. Each
# one says what it counts.
NOT_TOTALS = [
    # Sync, the Link Cable, Two Saves: a pair of handhelds
    ("*", r"\b[Tt]wo (?:ZyperOS )?handhelds\b"),
    # Pictures, described as they are: the landing page's share picture
    # (site/og.png), the tour's poster, the Grid home's eighteen consoles
    # (three rows of six), the favorites of seven systems, the first start's
    # languages in res/readme/tour-language.png
    ("site/*.html", r"beside five handhelds it runs on"),
    ("site/download/*.html", r"beside five handhelds it runs on"),
    ("README.md", r"its nine handhelds in pixel art"),
    ("*", r"eighteen systems(?:' consoles)? in three rows|18 systems at once"),
    ("*", r"every shape from seven systems"),
    ("docs/guide.md", r"beside the eight languages"),
    # The guide's own groups of systems: the shelves L1 and R1 jump, the four
    # whose d-pad turns into the stick, turbo's ten, a save two of them share
    ("docs/guide.md", r"jump three systems on the systems row"),
    ("docs/guide.md", r"those four systems|Ten systems have it|a save two systems' games"),
    # Other firmwares, in the comparisons: ROCKNIX's, plumOS's, MinUI's,
    # ROGUE OS's, muOS's, and how many run on the Pixel 2
    ("site/blog/*.html", r"(?:ROCKNIX\. )?120 systems|86 systems|16 systems and a music player"),
    ("site/blog/zyperos-vs-rogue-os.html", r"twenty languages"),
    ("site/blog/zyperos-vs-muos.html", r"18 handhelds|eighteen handhelds"),
    ("site/blog/best-custom-firmware-gkd-pixel-2.html", r"At least ten systems run on it"),
]

# Where a release is named, and which: the newest ("release") or the one
# before it ("previous"). Each pattern's groups are all that release, and
# each must still be found, so a sentence reworded drops out loudly.
V = r"(\d+\.\d+\.\d+)"
VERSION_PLACES = [
    ("README.md", r"^## .*New in " + V + r"$", "release"),
    ("README.md", r"\[the " + V + r" release notes\]\(https://github\.com/tarikbc/ZyperOS/releases/tag/v" + V + r"\)", "release"),
    ("README.md", r"https://zyperos\.com/board/v/" + V + r"\)", "release"),
    ("README.md", r"each bug and idea that " + V + r" closed", "release"),
    ("README.md", r"The bugs known in " + V + r" are", "release"),
    ("README.md", r"<summary><b>New in " + V + r"</b></summary>", "previous"),
    ("README.md", r"\[The " + V + r" release notes\]\(https://github\.com/tarikbc/ZyperOS/releases/tag/v" + V + r"\)", "previous"),
    ("site/llms.txt", r"The latest release, " + V + ",", "release"),
    ("docs/guide.md", r"ZyperOS " + V + r" is out for", "release"),
]

ONES = ["zero", "one", "two", "three", "four", "five", "six", "seven", "eight", "nine", "ten", "eleven",
        "twelve", "thirteen", "fourteen", "fifteen", "sixteen", "seventeen", "eighteen", "nineteen"]
TENS = ["", "", "twenty", "thirty", "forty", "fifty", "sixty", "seventy", "eighty", "ninety"]
NUMBER = (r"\d+|(?:" + "|".join(TENS[2:]) + r")(?:-(?:" + "|".join(ONES[1:10]) + r"))?|"
          + "|".join(sorted(ONES, key=len, reverse=True)))
COUNT = re.compile(r"\b(" + NUMBER + r")((?:\s|&nbsp;)+(?:of\s+)?(?:ZyperOS(?:'s|’s)?\s+)?)(systems|handhelds|languages)\b",
                   re.I)
# Counts of another fact, as the glob, the words with the count as group 1,
# the fact and its source
SAID = [
    ("*", r"Same Buttons\b[^.\n]*?\bin ((?i:" + NUMBER + r")) systems\b", "same_buttons", "src/p2.c's SAME_SYSTEMS has {n} systems"),
]
MORE = re.compile(r"\b(" + NUMBER + r") more handhelds\b", re.I)
WHERE = {"systems": "config/systems.cfg has {n} systems (the Ports shelf aside)",
         "handhelds": "site/handhelds/ has {n} handhelds (the clone boards' pages aside)",
         "languages": "tools/i18n.py's LANGS has {n} languages"}


def words(n):
    if n < 20:
        return ONES[n]
    if n < 100:
        return TENS[n // 10] + ("-" + ONES[n % 10] if n % 10 else "")
    return str(n)


def number(text):
    t = text.lower()
    if t.isdigit():
        return int(t)
    if t in ONES:
        return ONES.index(t)
    tens, _, one = t.partition("-")
    return TENS.index(tens) * 10 + (ONES.index(one) if one else 0)


def like(said, n):
    """n as said was written: in figures, or in words with its capital"""
    if said.isdigit():
        return str(n)
    w = words(n)
    return w[0].upper() + w[1:] if said[0].isupper() else w


def vkey(v):
    return tuple(int(x) for x in v.split("."))


def read(root, path):
    return (root / path).read_text(encoding="utf-8")


def page_keys(path):
    head = path.read_text(encoding="utf-8").partition("\n---\n")[0]
    keys = {}
    for line in head.splitlines():
        k, colon, v = line.partition(":")
        if colon:
            keys[k.strip()] = v.strip()
    return keys


# ---- The facts --------------------------------------------------------------

def releases(root):
    found = [m.group(1) for p in (root / "docs/releases").glob("v*.md")
             if (m := re.fullmatch(r"v(\d+\.\d+\.\d+)\.md", p.name))]
    return sorted(found, key=vkey)


def shelves(root):
    """config/systems.cfg's shelves, in its order, the Ports shelf with them"""
    out = []
    for line in read(root, "config/systems.cfg").splitlines():
        if line.startswith("sys|"):
            f = line.split("|")
            out.append({"name": f[1], "folder": f[2], "core": f[3], "tag": f[4], "art": f[5].rsplit(".", 1)[0],
                        "types": f[7].split(",")})
    return out


def languages(root):
    """tools/i18n.py's LANGS: (code, name) for each language, in its order"""
    tree = ast.parse(read(root, "tools/i18n.py"))
    for node in tree.body:
        if isinstance(node, ast.Assign) and any(getattr(t, "id", None) == "LANGS" for t in node.targets):
            return [(lang[0], lang[1]) for lang in ast.literal_eval(node.value)]
    raise SystemExit("facts: no LANGS in tools/i18n.py")


def handhelds(root):
    devices = {d["id"]: d for d in json.loads(read(root, "site/devices.json"))["devices"]}
    families = ["TrimUI", "R36S", "GKD", "More"]
    out = []
    for path in sorted((root / "site/handhelds").glob("*.html")):
        if path.name.startswith("_"):
            continue
        k = page_keys(path)
        if k.get("clone") == "yes":
            continue
        d = devices.get(k.get("device", ""), {})
        out.append({"slug": path.stem, "name": k.get("name") or d.get("name"), "short": k.get("short") or d.get("short"),
                    "since": k.get("since"), "device": k.get("device"),
                    "order": (families.index(k["family"]) if k.get("family") in families else 9,
                              int(k.get("weight", "50")), path.stem)})
    out.sort(key=lambda h: h.pop("order"))
    return out


def profiles(root):
    out = []
    for line in read(root, "config/handhelds").splitlines():
        ids = line.split("#", 1)[0].split()
        if not ids:
            continue
        src = read(root, f"src/device/{ids[0]}_profile.c")
        field = lambda name: re.search(r"\." + name + r"\s*=\s*(\"[^\"]*\"|\w+)", src).group(1).strip('"')
        out.append({"id": ids[0], "name": field("name"), "short": field("short_name"),
                    "wifi": {"DEV_WIFI_BUILTIN": "built in", "DEV_WIFI_ADAPTER": "adapter"}.get(field("wifi"), "none")})
    return out


def facts(root=ROOT):
    rel = releases(root)
    if not rel:
        raise SystemExit("facts: no docs/releases/vX.Y.Z.md")
    hh = handhelds(root)
    data = json.loads(read(root, "android/app/src/main/assets/installer-data.json"))
    battery = re.search(r"^#define SU_MIN_BATTERY (\d+)", read(root, "src/sysupdate.h"), re.M)
    return {
        "release": rel[-1],
        "previous": rel[-2] if len(rel) > 1 else None,
        "systems": [s for s in shelves(root) if s["core"] != "port"],
        "shelves": shelves(root),
        "languages": [name for _, name in languages(root)],
        "language_codes": [code for code, _ in languages(root)],
        "handhelds": hh,
        "new_handhelds": [h for h in hh if h["since"] == rel[-1]],
        "installer": [{"id": h["id"], "name": h["name"], "closed": h["closed"]} for h in data["handhelds"] if h["released"]],
        "profiles": profiles(root),
        "update_battery": int(battery.group(1)),
        "same_buttons": re.findall(r'"(\w+)"', re.search(r"SAME_SYSTEMS\[\] = \{(.*?)\};", read(root, "src/p2.c"), re.S).group(1)),
    }


def counts(f):
    return {"systems": len(f["systems"]), "handhelds": len(f["handhelds"]), "languages": len(f["languages"])}


def made(f):
    """discord/worker/src/facts.js, as --write writes it"""
    bot = {"installer": [h["name"] for h in f["installer"]],
           "closed": [h["name"] for h in f["installer"] if h["closed"]],
           "wifi_built_in": [p["name"] for p in f["profiles"] if p["wifi"] == "built in"],
           "wifi_adapter": [p["name"] for p in f["profiles"] if p["wifi"] == "adapter"],
           "update_battery": f["update_battery"]}
    return ("// ZyperOS's facts, as the bot's answers say them (answers.js). tools/facts.py\n"
            "// writes this file from where each one lives in the repository (python3\n"
            "// tools/facts.py --write), and make check-facts fails when it is stale: edit\n"
            "// the sources, never here.\n"
            "export const FACTS = " + json.dumps(bot, indent=2, ensure_ascii=False) + ";\n")


# ---- The places -------------------------------------------------------------

class Report:
    def __init__(self, root):
        self.root, self.problems = root, []

    def text(self, path):
        return read(self.root, path)

    def bad(self, path, text, pos, what):
        line = text.count("\n", 0, pos) + 1 if text is not None else None
        self.problems.append(f"{path}:{line}: {what}" if line else f"{path}: {what}")


def watched(root):
    seen = []
    for g in WATCHED:
        for p in sorted(root.glob(g)):
            rel = p.relative_to(root).as_posix()
            if p.is_file() and rel != MADE and rel not in seen:
                seen.append(rel)
    return seen


def check_counts(r, f):
    n = counts(f)
    used = set()
    for path in watched(r.root):
        text = r.text(path)
        skip = []
        for i, (g, pat) in enumerate(NOT_TOTALS):
            if fnmatch.fnmatch(path, g):
                for m in re.finditer(pat, text):
                    skip.append(m.span())
                    used.add(i)
        for g, pat, key, where in SAID:
            if fnmatch.fnmatch(path, g):
                for m in re.finditer(pat, text):
                    skip.append(m.span())
                    want = len(f[key])
                    if number(m.group(1)) != want:
                        r.bad(path, text, m.start(), f'says "{m.group(0)}"; ' + where.format(n=want) + f": write {like(m.group(1), want)}")
        for m in COUNT.finditer(text):
            if any(a <= m.start() < b for a, b in skip):
                continue
            noun, said = m.group(3).lower(), number(m.group(1))
            if said != n[noun]:
                r.bad(path, text, m.start(), f'says "{html.unescape(m.group(0))}"; ' + WHERE[noun].format(n=n[noun])
                      + f': write {like(m.group(1), n[noun])}, or list it in NOT_TOTALS (tools/facts.py) if it counts something else')
    for i, (g, pat) in enumerate(NOT_TOTALS):
        if i not in used:
            r.bad("tools/facts.py", None, 0, f"NOT_TOTALS has ({g!r}, {pat!r}), which nothing says any more: take it out")


def check_versions(r, f):
    for path, pattern, which in VERSION_PLACES:
        text = r.text(path)
        want = f[which]
        found = list(re.finditer(pattern, text, re.M))
        if not found:
            r.bad(path, None, 0, f"no longer has /{pattern}/: say the {which} release there again, "
                  "or change VERSION_PLACES in tools/facts.py")
        for m in found:
            for got in m.groups():
                if got != want:
                    fix = ("the newest notes are docs/releases/v%s.md: say %s, and keep %s's under a <details> New in" % (want, want, got)
                           if which == "release" else "the release before docs/releases' newest is %s" % want)
                    r.bad(path, text, m.start(), f'says {got} in "{m.group(0)[:140]}"; {fix}')
    rel = json.loads(r.text("site/release.json"))
    if rel.get("latest") != f["release"]:
        r.bad("site/release.json", None, 0, f'says the latest release is {rel.get("latest")}; docs/releases\' newest notes are '
              f'v{f["release"]}.md: make "latest" {f["release"]} (and "candidate" the one in testing)')


def section(text, start, end=r"^## "):
    """text from the line that matches start to the next line that matches end"""
    m = re.search(start, text, re.M)
    if not m:
        return None, 0
    e = re.compile(end, re.M).search(text, m.end())
    return text[m.start():e.start() if e else len(text)], m.start()


def named(name, text):
    return re.search(r"(?<![\w-])" + re.escape(name) + r"(?![\w-])", text) is not None


def check_readme(r, f):
    text = r.text("README.md")
    # New in <release>: N more handhelds, the pages with since = release
    new, at = section(text, r"^## .*New in ")
    if new:
        for m in MORE.finditer(new):
            want = len(f["new_handhelds"])
            if number(m.group(1)) != want:
                r.bad("README.md", text, at + m.start(), f'says "{m.group(0)}"; site/handhelds/ has {want} pages with since: '
                      f'{f["release"]} (the clone boards\' aside): write {like(m.group(1), want)}')
    # The handhelds: a card for each with a model, the rest named
    part, at = section(text, r"^## .*The handhelds")
    if part is None:
        r.bad("README.md", None, 0, 'no "The handhelds" section: change check_readme in tools/facts.py')
    else:
        devices = json.loads(r.text("site/devices.json"))["devices"]
        cards = set(re.findall(r"https://zyperos\.com/handhelds/([a-z0-9-]+)/", part))
        for d in devices:
            if d["page"] not in cards:
                r.bad("README.md", text, at, f'The handhelds has no card for the {d["name"]} (https://zyperos.com/handhelds/{d["page"]}/), '
                      "which site/devices.json has: add one as the others are, with its site/models/" + d["id"] + "-thumb.png")
        for slug in sorted(cards):
            if not (r.root / "site/handhelds" / (slug + ".html")).exists():
                r.bad("README.md", text, at + part.find(slug), f"links https://zyperos.com/handhelds/{slug}/, which site/handhelds/ has no page for")
        for h in f["handhelds"]:
            if h["slug"] not in cards and not named(h["short"], part):
                r.bad("README.md", text, at, f'The handhelds does not name the {h["short"]} (site/handhelds/{h["slug"]}.html): '
                      "name it under the card of the handheld whose card it runs, or give it a card")
    # Supported systems: every shelf, and nothing else
    part, at = section(text, r"^## .*Supported systems")
    if part is None:
        r.bad("README.md", None, 0, 'no "Supported systems" section: change check_readme in tools/facts.py')
        return
    names = {s["name"] for s in f["systems"]}
    said = set()
    for m in re.finditer(r"<td><b>[^<]*</b></td><td>([^<]*)</td>", part):
        for item in html.unescape(m.group(1)).split(", "):
            item = re.sub(r"^and ", "", item.strip())
            base, sep, rest = item.partition(" and ")
            these = {item, base, base + " " + rest} if sep else {item}
            said |= these
            if not these & names and "ports" not in item.lower():
                r.bad("README.md", text, at + m.start(), f'Supported systems names "{item}", which config/systems.cfg has no shelf for')
    for s in f["systems"]:
        if s["name"] not in said:
            r.bad("README.md", text, at, f'Supported systems does not name {s["name"]}, which config/systems.cfg has: add it to its maker\'s row')


def check_site(r, f):
    text = r.text("site/index.html")
    arts = {s["art"] for s in f["systems"]}
    on_page = re.findall(r'data-art="([A-Za-z0-9]+)"', text)
    for a in sorted(arts - set(on_page)):
        r.bad("site/index.html", text, text.find('data-art="'), f"no data-art button for {a} (config/systems.cfg's {a}.png): "
              "add one as the others are")
    for a in sorted(set(on_page) - arts):
        r.bad("site/index.html", text, text.find(f'data-art="{a}"'), f'a data-art button for {a}, which no shelf in config/systems.cfg has')
    chips = re.findall(r'<li data-system="(\w+)"', text)
    for s in f["systems"]:
        if s["tag"] not in chips and s["art"] not in chips:
            r.bad("site/index.html", text, text.find("<li data-system="), f'no <li data-system> for {s["name"]} ({s["tag"]}): add it in its place')
    if len(chips) != len(f["systems"]):
        r.bad("site/index.html", text, text.find("<li data-system="), f"{len(chips)} systems in its list; config/systems.cfg has {len(f['systems'])}")
    # The languages ZyperOS speaks, in the page's structured data (its footer's
    # list is made from tools/i18n.py when the site is built)
    m = re.search(r'"inLanguage": (\[[^\]]*\])', text)
    if not m:
        r.bad("site/index.html", None, 0, 'no "inLanguage": [...] list of the languages: change check_site in tools/facts.py')
    elif json.loads(m.group(1)) != f["language_codes"]:
        r.bad("site/index.html", text, m.start(), f'its "inLanguage" is {m.group(1)}; tools/i18n.py\'s LANGS has '
              + json.dumps(f["language_codes"], ensure_ascii=False) + ": write that")
    # Each handheld's systems on the site: its shelves less those it hides
    dtext = r.text("site/devices.json")
    for d in json.loads(dtext)["devices"]:
        want = len(f["systems"]) - len(d.get("hidden_systems", []))
        for fact in d.get("facts", []):
            if fact.get("icon") == "cart" and fact.get("value") != str(want):
                r.bad("site/devices.json", dtext, dtext.find(f'"id": "{d["id"]}"'), f'the {d["name"]}\'s "{fact.get("label")}" fact says '
                      f'{fact.get("value")}; config/systems.cfg has {len(f["systems"])} systems, {len(d.get("hidden_systems", []))} '
                      f'hidden on it: make it "{want}"')
    # Every handheld in llms.txt's summary, and in the guide's
    text = r.text("site/llms.txt")
    m = re.search(r"^> .*$", text, re.M)
    for h in f["handhelds"]:
        if m and not named(h["short"], m.group(0)):
            r.bad("site/llms.txt", text, m.start(), f'its summary does not name the {h["short"]} (site/handhelds/{h["slug"]}.html): add it')


def check_guide(r, f):
    text = r.text("docs/guide.md")
    m = re.search(r"^ZyperOS \d+\.\d+\.\d+ is out for .*$", text, re.M)
    short = {p["id"]: p["short"] for p in f["profiles"]}
    for h in f["installer"]:
        if m and not named(short.get(h["id"], h["name"]), m.group(0)):
            r.bad("docs/guide.md", text, m.start(), f'Installing does not name the {h["name"]}, which ZyperOS Installer offers: add it')
    battery = list(re.finditer(r"\b(\d+)% battery", text))
    if not battery:
        r.bad("docs/guide.md", None, 0, "no longer says System Update's battery (N% battery): change check_guide in tools/facts.py")
    for b in battery:
        if int(b.group(1)) != f["update_battery"]:
            r.bad("docs/guide.md", text, b.start(), f'says "{b.group(0)}"; src/sysupdate.h\'s SU_MIN_BATTERY is {f["update_battery"]}')


def check_tables(r, f):
    """The guide's and the blog's tables of folders and file types: one row a
    shelf, each with the shelf's file types where it lists them"""
    tables = {"docs/guide.md": r"^\| [^|\n]+ \| `Roms/([^`]+)` \| ([^|\n]*) \|",
              "site/blog/zyperos-systems-and-folders.html": r"<tr><th scope=\"row\">.*?</th><td><code>Roms/([^<]+)</code></td><td>(.*?)</td>"}
    want = {s["folder"]: s["types"] for s in f["shelves"]}
    for path, pattern in tables.items():
        text = r.text(path)
        rows = {html.unescape(m.group(1)): m for m in re.finditer(pattern, text, re.M)}
        top = min((m.start() for m in rows.values()), default=0)
        for folder, types in want.items():
            if folder not in rows:
                r.bad(path, text, top, f"its table has no row for Roms/{folder} (config/systems.cfg): add it in the file's order")
                continue
            m = rows[folder]
            listed = re.findall(r"\.(\w+)", re.sub(r"<[^>]+>", " ", m.group(2)))
            if listed and set(listed) != set(types):
                r.bad(path, text, m.start(), f"Roms/{folder} lists " + " ".join("." + t for t in listed)
                      + "; config/systems.cfg has " + " ".join("." + t for t in types))
        for folder, m in rows.items():
            if folder not in want:
                r.bad(path, text, m.start(), f"its table has a row for Roms/{folder}, which config/systems.cfg has no shelf for")


def check_bot(r, f):
    text = r.text("discord/worker/src/answers.js")
    bios, at = section(text, r"^  bios: \{", r"^  \w+: \{|^\};")
    guide, _ = section(r.text("docs/guide.md"), r"^### BIOS files", r"^### ")
    if bios is None or guide is None:
        r.bad("discord/worker/src/answers.js", None, 0, "no bios answer, or no BIOS files in docs/guide.md: change check_bot in tools/facts.py")
        return
    for m in re.finditer(r"`(?:Bios/)?(?:[\w-]+/)*([\w.-]+\.(?:bin|pce|zip|img|rom))`", bios):
        if m.group(1) not in guide:
            r.bad("discord/worker/src/answers.js", text, at + m.start(), f"the BIOS answer names {m.group(1)}, which docs/guide.md's BIOS files "
                  "does not: name the file the guide does")
    have = (r.root / MADE).read_text(encoding="utf-8") if (r.root / MADE).exists() else None
    if have != made(f):
        r.bad(MADE, None, 0, "is not what the sources say now: run python3 tools/facts.py --write")


def check(root=ROOT):
    f = facts(root)
    r = Report(root)
    for step in (check_counts, check_versions, check_readme, check_site, check_guide, check_tables, check_bot):
        step(r, f)
    return f, r.problems


def main():
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("--write", action="store_true", help="write " + MADE)
    ap.add_argument("--check", action="store_true", help="every place that disagrees with the facts")
    a = ap.parse_args()
    if a.write:
        (ROOT / MADE).write_text(made(facts(ROOT)), encoding="utf-8")
        print("facts: wrote " + MADE)
    elif a.check:
        f, problems = check(ROOT)
        for p in problems:
            print("  FAIL " + p)
        if problems:
            print(f"check-facts: {len(problems)} places disagree with the repository")
            return 1
        c = counts(f)
        print(f"check-facts: {f['release']}, {c['systems']} systems, {c['handhelds']} handhelds and {c['languages']} languages, "
              "the same everywhere they are said")
    else:
        f = facts(ROOT)
        print(json.dumps({"release": f["release"], "previous": f["previous"], "counts": counts(f),
                          "systems": [s["name"] for s in f["systems"]], "languages": f["languages"],
                          "handhelds": [h["name"] for h in f["handhelds"]],
                          "new_handhelds": [h["name"] for h in f["new_handhelds"]],
                          "installer": f["installer"], "profiles": f["profiles"],
                          "update_battery": f["update_battery"]}, indent=2, ensure_ascii=False))
    return 0


if __name__ == "__main__":
    sys.exit(main())
