#!/usr/bin/env python3
"""Write zyperos.com's home page in each of ZyperOS's languages.

python3 mk/site_i18n.py --out OUT          the pages, from OUT/index.html
python3 mk/site_i18n.py --out OUT --check  what a language lacks or keeps unused
python3 mk/site_i18n.py --out OUT --source the English texts, for a translator

mk/site.sh runs it after the shared header is in, on the English page as it
is served. English is the source: site/index.html and the words its scripts
pass to t(). site/i18n/languages.json lists the languages (ZyperOS's own
ten); site/i18n/<code>.json maps each English text to that language. A text
is one of:

- a block's words: an element that holds only words and inline marks (b, a,
  span, br...), whole, its marks kept (the translation keeps them too)
- a loose run of words beside a picture or a control
- an alt, aria-label, title or placeholder, and the page's title, description
  and social card texts
- a handheld's title, line and screenshot descriptions in #device-data
- a word the page's scripts pass to t() (site/*.js), which the page gets in
  #page-words

Each language's page is /<dir>/index.html: its lang, canonical address and
social card locale, a <base> so its pictures and scripts are the home page's,
links to its own sections, hreflang links to every language (on the English
page too), and the language list (<!--i18n:languages-->). A text with no
translation stays English on the page; --check (and mk/blog.py --check)
fails on it, and on a translation no text uses any more.
"""
import argparse
import html
import json
import re
import sys
from html.parser import HTMLParser
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
SITE = "https://zyperos.com"
DATA = ROOT / "site" / "i18n"
LANGS = json.loads((DATA / "languages.json").read_text(encoding="utf-8"))["languages"]
INLINE = {"a", "b", "strong", "i", "em", "span", "br", "small", "sup", "sub", "code", "kbd", "abbr", "s", "u", "mark", "q", "time"}
SKIP = {"script", "style", "svg", "noscript", "template", "textarea"}
VOID = {"area", "base", "br", "col", "embed", "hr", "img", "input", "link", "meta", "source", "track", "wbr"}
ATTRS = ("alt", "aria-label", "title", "placeholder")
META = {"description", "og:title", "og:description", "og:image:alt", "twitter:title", "twitter:description", "twitter:image:alt"}
SCRIPTS = ("landing.js", "hero.js", "player-two.js", "music.js", "header.js")
WORDS = re.compile(r"""\bt\((['"])((?:\\.|(?!\1).)*)\1\)""")


def fail(message):
    print("site_i18n:", message, file=sys.stderr)
    sys.exit(1)


def key(text):
    return re.sub(r"\s+", " ", text).strip()


def letters(text):
    return re.search(r"[^\W\d_]", html.unescape(text)) is not None


class Tree(HTMLParser):
    """The page's elements with their places in the text: where each start tag
    begins and ends, and where its end tag begins and ends"""

    def __init__(self, text):
        super().__init__(convert_charrefs=False)
        self.text, self.lines = text, [0] + [m.end() for m in re.finditer("\n", text)]
        self.root = {"tag": "#root", "attrs": {}, "children": []}
        self.stack = [self.root]
        self.feed(text)
        self.close()

    def at(self):
        line, col = self.getpos()
        return self.lines[line - 1] + col

    def handle_starttag(self, tag, attrs, closed=False):
        start = self.at()
        node = {"tag": tag, "attrs": dict(attrs), "start": start, "open_end": start + len(self.get_starttag_text()), "children": []}
        self.stack[-1]["children"].append(node)
        if tag in VOID or closed:
            node["close_start"] = node["close_end"] = node["open_end"]
        else:
            self.stack.append(node)

    def handle_startendtag(self, tag, attrs):
        self.handle_starttag(tag, attrs, closed=True)

    def handle_endtag(self, tag):
        start = self.at()
        for i in range(len(self.stack) - 1, 0, -1):
            if self.stack[i]["tag"] == tag:
                for open_node in self.stack[i + 1:]:
                    open_node["close_start"] = open_node["close_end"] = start
                self.stack[i]["close_start"], self.stack[i]["close_end"] = start, self.text.index(">", start) + 1
                del self.stack[i:]
                return

    def _text(self, raw):
        self.stack[-1]["children"].append({"tag": "#text", "start": self.at(), "raw": raw})

    def handle_data(self, data):
        self._text(data)

    def handle_entityref(self, name):
        self._text(f"&{name};")

    def handle_charref(self, name):
        self._text(f"&#{name};")


def inline_only(node):
    for c in node["children"]:
        if c["tag"] == "#text":
            continue
        if c["tag"] in SKIP or c["tag"] not in INLINE or not inline_only(c):
            return False
    return True


def segments(page):
    """Every text of the page: (kind, start, end, English) by its place"""
    tree, out = Tree(page), []

    def attrs(node):
        a = node["attrs"]
        raw = page[node["start"]:node["open_end"]]
        names = list(ATTRS)
        if node["tag"] == "meta" and (a.get("name") in META or a.get("property") in META):
            names.append("content")
        for name in names:
            value = a.get(name)
            if not value or not letters(value):
                continue
            m = re.search(rf'\s{name}="([^"]*)"', raw)
            if m:
                out.append(("attr", node["start"] + m.start(1), node["start"] + m.end(1), html.unescape(m.group(1))))

    def walk(node):
        if node["tag"] in SKIP or node["attrs"].get("translate") == "no":
            return
        if node["tag"] != "#root":
            attrs(node)
        if node["tag"] not in ("#root", "#text") and node["children"] and inline_only(node):
            inner = page[node["open_end"]:node["close_start"]]
            if letters(inner):
                lead = len(inner) - len(inner.lstrip())
                body = inner.strip()
                out.append(("block", node["open_end"] + lead, node["open_end"] + lead + len(body), body))
                return
        for c in node["children"]:
            if c["tag"] == "#text":
                body = c["raw"].strip()
                if body and letters(body):
                    lead = len(c["raw"]) - len(c["raw"].lstrip())
                    out.append(("text", c["start"] + lead, c["start"] + lead + len(body), body))
            else:
                walk(c)

    walk(tree.root)
    return out


def device_texts(data):
    for d in data["devices"]:
        for field in ("title", "line"):
            if d.get(field):
                yield d[field]
        yield from (v for v in d.get("alts", {}).values() if v)


def script_words():
    words = []
    for name in SCRIPTS:
        f = ROOT / "site" / name
        if f.is_file():
            for m in WORDS.finditer(f.read_text(encoding="utf-8")):
                w = m.group(2).encode().decode("unicode_escape") if "\\" in m.group(2) else m.group(2)
                if w not in words:
                    words.append(w)
    return words


DEVICE_DATA = re.compile(r'(<script type="application/json" id="device-data">)(.*?)(</script>)', re.S)
LINKED_DATA = re.compile(r'(<script type="application/ld\+json">)(.*?)(</script>)', re.S)
SAID_IN_DATA = ("description", "applicationSubCategory")


def data_texts(data):
    """The words a search engine reads in the page's structured data"""
    for node in data.get("@graph", []):
        if node.get("@type") == "SoftwareApplication":
            yield from (node[f] for f in SAID_IN_DATA if node.get(f))


QUESTION = re.compile(r"<details\b[^>]*\bdata-faq\b[^>]*>(.*?)</details>", re.S)


def plain(fragment):
    """A piece of the page as the words a reader sees, its marks hidden from screen readers left out"""
    fragment = re.sub(r'<span aria-hidden="true">.*?</span>', "", fragment, flags=re.S)
    text = re.sub(r"<[^>]+>", "", re.sub(r"</(p|span|li|div)>", r"</\1> ", fragment))
    return re.sub(r"\s+", " ", html.unescape(text)).strip()


def questions(page):
    """The page's questions (<details data-faq>) and their answers (its paragraphs; a line each
    handheld has its own of joins them all, since each names its handheld)"""
    for m in QUESTION.finditer(page):
        asked = re.search(r"<summary>(.*?)</summary>", m.group(1), re.S)
        if not asked:
            fail("a question of the page has no summary")
        answer = " ".join(plain(p) for p in re.findall(r"<p\b[^>]*>(.*?)</p>", m.group(1)[asked.end():], re.S))
        if not answer:
            fail(f"the page's question '{plain(asked.group(1))}' has no answer")
        yield plain(asked.group(1)), answer


def linked_data(page, lang, say=None):
    """The structured data in this language: the firmware's words in it, and the page itself as a
    WebPage in it (the site is English; this page is in its own language)"""
    m = LINKED_DATA.search(page)
    if not m:
        fail("the home page has no structured data")
    data = json.loads(m.group(2))
    for node in data["@graph"]:
        if say and node.get("@type") == "SoftwareApplication":
            for f in SAID_IN_DATA:
                if node.get(f) and say(node[f]) is not None:
                    node[f] = say(node[f])
    title = re.search(r"<title>(.*?)</title>", page, re.S)
    url = f'{SITE}/{lang["dir"]}/' if lang["dir"] else f"{SITE}/"
    data["@graph"].append({"@type": "WebPage", "@id": f"{url}#webpage", "url": url,
                           "name": html.unescape(title.group(1)) if title else "ZyperOS",
                           "inLanguage": lang["hreflang"], "isPartOf": {"@id": f"{SITE}/#website"},
                           "about": {"@id": f"{SITE}/#software"}})
    asked = [{"@type": "Question", "name": q, "acceptedAnswer": {"@type": "Answer", "text": a}}
             for q, a in questions(page)]
    if asked:
        data["@graph"].append({"@type": "FAQPage", "@id": f"{url}#questions", "url": url,
                               "inLanguage": lang["hreflang"], "isPartOf": {"@id": f"{SITE}/#website"},
                               "mainEntity": asked})
    text = json.dumps(data, ensure_ascii=False, indent=1).replace("</", "<\\/")
    return page[:m.start(2)] + "\n" + text + "\n" + page[m.end(2):]


def source_texts(page):
    texts = [key(s[3]) for s in segments(page)]
    m = DEVICE_DATA.search(page)
    if m:
        texts += [key(t) for t in device_texts(json.loads(m.group(2).replace("<\\/", "</")))]
    m = LINKED_DATA.search(page)
    if m:
        texts += [key(t) for t in data_texts(json.loads(m.group(2)))]
    texts += script_words()
    seen, out = set(), []
    for t in texts:
        if t and t not in seen:
            seen.add(t)
            out.append(t)
    return out


def table(code):
    f = DATA / f"{code}.json"
    return json.loads(f.read_text(encoding="utf-8")) if f.is_file() else {}


def languages_list(current):
    links = "".join(
        f'<a href="/{L["dir"] + "/" if L["dir"] else ""}" hreflang="{L["hreflang"]}" lang="{L["hreflang"]}" translate="no"'
        + (' aria-current="page"' if L["code"] == current else "") + f'>{html.escape(L["name"])}</a>' for L in LANGS)
    offer = json.dumps([{k: L[k] for k in ("code", "dir", "hreflang", "name", "offer", "close")} for L in LANGS],
                       ensure_ascii=False, separators=(",", ":")).replace("</", "<\\/")
    return links + f'<script type="application/json" id="languages">{offer}</script>'


def alternates():
    tags = [f'<link rel="alternate" hreflang="{L["hreflang"]}" href="{SITE}/{L["dir"] + "/" if L["dir"] else ""}">' for L in LANGS]
    return "\n".join(tags + [f'<link rel="alternate" hreflang="x-default" href="{SITE}/">'])


def head_and_links(page, lang):
    """The parts every language's page gets: the list, the alternates"""
    if page.count("<!--i18n:languages-->") != 1:
        fail("site/index.html needs one <!--i18n:languages--> (the footer's language list)")
    page = page.replace("<!--i18n:languages-->", languages_list(lang["code"]))
    canonical = re.search(r'<link rel="canonical" href="[^"]*">', page)
    if not canonical:
        fail("the home page has no canonical link")
    return page[:canonical.end()] + "\n" + alternates() + page[canonical.end():]


def translate(page, lang):
    words, missing = table(lang["code"]), set()

    def say(english):
        k = key(english)
        if k in words and words[k]:
            return words[k]
        missing.add(k)
        return None

    out = page
    for kind, start, end, english in sorted(segments(page), key=lambda s: s[1], reverse=True):
        said = say(english)
        if said is not None:
            out = out[:start] + (html.escape(said, quote=True) if kind == "attr" else said) + out[end:]
    m = DEVICE_DATA.search(out)
    if m:
        data = json.loads(m.group(2).replace("<\\/", "</"))
        for d in data["devices"]:
            for field in ("title", "line"):
                if d.get(field) and say(d[field]) is not None:
                    d[field] = say(d[field])
            d["alts"] = {k: (say(v) or v) for k, v in d.get("alts", {}).items()}
        text = json.dumps(data, ensure_ascii=False, separators=(",", ":")).replace("</", "<\\/")
        out = out[:m.start(2)] + text + out[m.end(2):]
    out = linked_data(out, lang, say)
    page_words = {w: words[w] for w in script_words() if words.get(w)}
    missing |= {w for w in script_words() if not words.get(w)}
    here = f'/{lang["dir"]}/'
    out = out.replace('<html lang="en"', f'<html lang="{lang["hreflang"]}"', 1)
    out = re.sub(r'(<link rel="canonical" href=")[^"]*(")', rf"\g<1>{SITE}{here}\2", out, count=1)
    out = re.sub(r'(<meta property="og:url" content=")[^"]*(")', rf"\g<1>{SITE}{here}\2", out, count=1)
    out = re.sub(r'(<meta property="og:locale" content=")[^"]*(")', rf'\g<1>{lang["og"]}\2', out, count=1)
    # Its pictures, styles and scripts are the home page's; its own sections' links stay on it
    out = out.replace('<meta charset="utf-8">', '<meta charset="utf-8">\n<base href="/">', 1)
    out = re.sub(r'href="/?#', f'href="{here}#', out)
    # The header's home is this language's home
    out = re.sub(r'(class="zy-site-header__home" href=")/(")', rf"\g<1>{here}\2", out)
    words_json = json.dumps(page_words, ensure_ascii=False, separators=(",", ":")).replace("</", "<\\/")
    out = out.replace("</head>", f'<script type="application/json" id="page-words">{words_json}</script>\n</head>', 1)
    return out, missing


def build(out):
    index = out / "index.html"
    english = index.read_text(encoding="utf-8")
    lines = {}
    for lang in LANGS:
        page = head_and_links(english, lang)
        if not lang["dir"]:
            index.write_text(linked_data(page, lang), encoding="utf-8")
            continue
        page, missing = translate(page, lang)
        (out / lang["dir"]).mkdir(exist_ok=True)
        (out / lang["dir"] / "index.html").write_text(page, encoding="utf-8")
        lines[lang["code"]] = len(missing)
    gaps = ", ".join(f"{c} {n} untranslated" for c, n in lines.items() if n)
    print(f"i18n: {len(LANGS)} languages" + (f" ({gaps}, shown in English)" if gaps else ""))


def check(out):
    """What each language lacks, and what it keeps that no text uses"""
    english = (out / "index.html").read_text(encoding="utf-8")
    texts = set(source_texts(english))
    problems = []
    for lang in LANGS[1:]:
        words = table(lang["code"])
        lacks = sorted(t for t in texts if not words.get(t))
        unused = sorted(w for w in words if w not in texts)
        if lacks:
            problems.append(f"site/i18n/{lang['code']}.json lacks {len(lacks)}: " + " | ".join(t[:60] for t in lacks[:5]))
        if unused:
            problems.append(f"site/i18n/{lang['code']}.json keeps {len(unused)} no text uses: " + " | ".join(t[:60] for t in unused[:5]))
        # A translation keeps the English text's marks and links, as they are
        tags = lambda t: sorted(re.findall(r"<[^>]+>", t))
        changed = [t for t in texts if words.get(t) and tags(t) != tags(words[t])]
        if changed:
            problems.append(f"site/i18n/{lang['code']}.json changes the marks of {len(changed)}: " + " | ".join(t[:60] for t in changed[:5]))
        if not (out / lang["dir"] / "index.html").is_file():
            problems.append(f"no /{lang['dir']}/ page in the build")
    return problems


if __name__ == "__main__":
    ap = argparse.ArgumentParser(description=__doc__.split("\n")[0])
    ap.add_argument("--out", type=Path, required=True, help="mk/site.sh's OUT")
    ap.add_argument("--check", action="store_true")
    ap.add_argument("--source", action="store_true", help="print the English texts as JSON")
    a = ap.parse_args()
    if a.source:
        page = (a.out / "index.html").read_text(encoding="utf-8")
        print(json.dumps(source_texts(page), ensure_ascii=False, indent=1))
    elif a.check:
        found = check(a.out)
        for p in found:
            print("site_i18n:", p)
        sys.exit(1 if found else 0)
    else:
        build(a.out)
