#!/usr/bin/env python3
"""zyperos.com's blog: every post in site/blog/, laid out as pages under /blog/.

A post is one file, site/blog/<slug>.html: a few `key: value` lines, a line of
three dashes, then the article as plain HTML. The slug is the file's name and
the page's address, https://zyperos.com/blog/<slug>/. The keys:

    title        the page's title and its heading, 60 characters at most
    description  for search results and shared links, 155 characters at most
    summary      the line under the title on the blog's index and in llms.txt
    topic        compare, guide, or story
    published    the first day it was on the site, YYYY-MM-DD
    updated      the day its facts last changed, YYYY-MM-DD (the sitemap's lastmod)
    image        a screenshot in res/readme/, by name without .png: the index's card
    image_alt    what that screenshot shows
    crumb        optional: a shorter name for the breadcrumb
    related      optional: up to three slugs for Read next, comma-separated
    weight       optional: lower comes first among posts of the same day (50)
    device       optional: the handheld a guide is for, an id in site/devices.json
                 (pixel2); its side box points to that handheld's install guide

In the article, the first paragraph is the lead, and the ZyperOS box goes
after it. Every <h2> is a line in On this page. An <img src="/img/NAME.png">
is a screenshot from res/readme/, light theme only, copied beside the page,
with its size filled in. In a table cell, [yes: what it has], [no: what it
lacks] and [unk] (or [unk: why]) become the landing page's tick, cross and
dash, the words as the mark's tooltip. Comparison posts end with a Sources section.
First-party guides can explain the product without a research section.
A post written ahead of the release it describes waits in site/blog/drafts/,
which nothing here reads; it goes live when it moves up to site/blog/ with
its days set.

It also writes a page for each handheld a release carries, from
site/handhelds/ (the keys are at "The handheld pages" below), and their hub,
/handhelds/, each page with its share card from site/og/.

mk/site.sh runs this with --out after it lays out the landing page, so
Cloudflare Pages builds the blog with it: python3's standard library only, as
the build image has nothing else. It writes the posts, the index, the RSS
feed, the handheld pages and each one's llms.txt, the sitemap (the landing
page's line included), Handhelds and Blog sections at the end of llms.txt,
and llms-full.txt, which is llms.txt's own top and then every handheld page
and every post's article as text, all from the same files, so none of them
can miss a page.

    python3 mk/blog.py --out DIR [--home-lastmod YYYY-MM-DD]
    python3 mk/blog.py --check    builds the whole site in a scratch folder and
                                  checks it (make check-blog)
"""

import argparse
import hashlib
import importlib.util
import html
from html.parser import HTMLParser
import json
import re
import shutil
import struct
import subprocess
import sys
import tempfile
from datetime import date, datetime, timezone
from email.utils import format_datetime
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent
SRC = ROOT / "site" / "blog"
SHOTS = ROOT / "res" / "readme"
SITE = "https://zyperos.com"
AUTHOR = {"@type": "Person", "@id": SITE + "/#tarik", "name": "Tarik Caramanico", "url": "https://github.com/tarikbc"}
TOPICS = {"compare": ("Comparison", "Comparisons"), "guide": ("Guide", "Guides"), "story": ("Story", "Stories")}
REQUIRED = ("title", "description", "summary", "topic", "published", "updated", "image", "image_alt")
TITLE_MAX, DESC_MAX = 60, 155
INDEX_TITLE = "GKD Pixel 2 and R36S Guides and Comparisons | ZyperOS Blog"
INDEX_DESC = ("Guides and firmware comparisons for the GKD Pixel 2, and installing on the R36S: Wi-Fi, "
              "adding games, PortMaster, box art, and how ZyperOS compares.")

TICK = '<svg viewBox="0 0 24 24" aria-hidden="true"><path d="M5 12.5l4.5 4.5L19 7.5"/></svg>'
CROSS = '<svg viewBox="0 0 24 24" aria-hidden="true"><path d="M7 7l10 10M17 7L7 17"/></svg>'
UNKNOWN = "No source I read says either way."


class Fail(Exception):
    pass


def esc(text):
    return html.escape(text, quote=True)


def long_day(day):
    d = date.fromisoformat(day)
    return "%d %s %d" % (d.day, d.strftime("%B"), d.year)


def version(path):
    """?v= of a file's content; styles, scripts and screenshots keep their names."""
    return hashlib.sha1(path.read_bytes()).hexdigest()[:8]


def png_size(path):
    head = path.read_bytes()[:24]
    if head[:8] != b"\x89PNG\r\n\x1a\n":
        raise Fail("%s is not a PNG" % path)
    return struct.unpack(">II", head[16:24])


# --- Reading the posts ------------------------------------------------------

def keys_and_body(path, required):
    """A post's or a handheld page's key lines, checked, and its article."""
    raw = path.read_text(encoding="utf-8")
    head, sep, body = raw.partition("\n---\n")
    if not sep:
        raise Fail("%s: no line of three dashes after the keys" % path.name)
    meta = {}
    for line in head.splitlines():
        if not line.strip():
            continue
        key, colon, value = line.partition(":")
        if not colon:
            raise Fail("%s: %r is not a key: value line" % (path.name, line))
        meta[key.strip()] = value.strip()
    for key in required:
        if not meta.get(key):
            raise Fail("%s: no %s" % (path.name, key))
    for key in ("published", "updated"):
        if not re.fullmatch(r"\d{4}-\d{2}-\d{2}", meta[key]):
            raise Fail("%s: %s is not YYYY-MM-DD" % (path.name, key))
    if meta["updated"] < meta["published"]:
        raise Fail("%s: updated is before published" % path.name)
    if len(meta["title"]) > TITLE_MAX:
        raise Fail("%s: the title has %d characters, %d at most" % (path.name, len(meta["title"]), TITLE_MAX))
    if len(meta["description"]) > DESC_MAX:
        raise Fail("%s: the description has %d characters, %d at most" % (path.name, len(meta["description"]), DESC_MAX))
    meta["slug"] = path.stem
    meta["body"] = body.strip()
    return meta


def parse(path):
    meta = keys_and_body(path, REQUIRED)
    for key in REQUIRED:
        if not meta.get(key):
            raise Fail("%s: no %s" % (path.name, key))
    if meta["topic"] not in TOPICS:
        raise Fail("%s: unknown topic %s" % (path.name, meta["topic"]))
    if not (SHOTS / (meta["image"] + ".png")).is_file():
        raise Fail("%s: no res/readme/%s.png" % (path.name, meta["image"]))
    if meta.get("device") and meta["device"] not in INSTALL:
        raise Fail("%s: device %s has no install guide in INSTALL" % (path.name, meta["device"]))
    meta["url"] = "%s/blog/%s/" % (SITE, path.stem)
    meta["weight"] = int(meta.get("weight", "50"))
    meta["related"] = [s.strip() for s in meta.get("related", "").split(",") if s.strip()]
    return meta


def load_posts():
    posts = [parse(p) for p in sorted(SRC.glob("*.html"))]
    slugs = {p["slug"] for p in posts}
    for p in posts:
        for s in p["related"]:
            if s not in slugs:
                raise Fail("%s: related names %s, which is not a post" % (p["slug"], s))
    # Newest first; among a day's posts, the lower weight first
    posts.sort(key=lambda p: (-int(p["published"].replace("-", "")), p["weight"], p["slug"]))
    return posts


# --- The article's own HTML -------------------------------------------------

def mark(kind, words):
    if kind == "unk":
        words = words or UNKNOWN
        return ('<span class="ic unk" tabindex="0" role="img" aria-label="Unknown. %s" data-tip="%s">–</span>'
                % (words, words))
    words = words or ("Yes" if kind == "yes" else "No")
    return ('<span class="ic %s" tabindex="0" role="img" aria-label="%s. %s" data-tip="%s">%s</span>'
            % (kind, "Yes" if kind == "yes" else "No", words, words, TICK if kind == "yes" else CROSS))


def expand_marks(body):
    return re.sub(r"\[(yes|no|unk)(?::\s*([^\]]*))?\]", lambda m: mark(m.group(1), (m.group(2) or "").strip()), body)


def text_of(fragment):
    return html.unescape(re.sub(r"<[^>]+>", "", fragment)).strip()


def slugify(text):
    return re.sub(r"[^a-z0-9]+", "-", text.lower()).strip("-")


def headings(body):
    """Ids for every <h2> without one; the list of (id, text) for On this page."""
    toc = []
    seen = set()

    def one(m):
        attrs, inner = m.group(1), m.group(2)
        found = re.search(r'\bid="([^"]+)"', attrs)
        hid = found.group(1) if found else slugify(text_of(inner))
        if hid in seen:
            raise Fail("two headings have the id %s" % hid)
        seen.add(hid)
        toc.append((hid, text_of(inner)))
        if found:
            return m.group(0)
        return '<h2 id="%s"%s>%s</h2>' % (hid, attrs, inner)
    body = re.sub(r"<h2([^>]*)>(.*?)</h2>", one, body, flags=re.S)
    return body, toc


def captures():
    """The folders of handhelds' own captures in res/readme/ (site/devices.json's
    captures), light theme; mk/site_devices.py copies them beside the page."""
    data = json.loads((ROOT / "site" / "devices.json").read_text(encoding="utf-8"))
    return {d["captures"] for d in data["devices"] if d.get("captures")}


def images(body, used):
    """Size, lazy loading and a copy beside the page, for each screenshot: one
    of res/readme/ itself, or of a handheld's own captures there (NAME or
    CAPTURES/NAME, light theme both)."""
    def one(m):
        tag = m.group(0)
        src = re.search(r'\bsrc="/img/([^"?#]+)\.png"', tag)
        if not src:
            raise Fail("an image that is not a screenshot from res/readme/: %s" % tag[:80])
        name = src.group(1)
        if "/" in name and name.split("/")[0] not in captures() or name.count("/") > 1:
            raise Fail("/img/%s.png: screenshots are light theme, from res/readme/ itself or a handheld's captures" % name)
        path = SHOTS / (name + ".png")
        if not path.is_file():
            raise Fail("no res/readme/%s.png" % name)
        if not re.search(r'\balt="', tag):
            raise Fail("/img/%s.png has no alt text" % name)
        used.add(name)
        w, h = png_size(path)
        extra = ""
        if "width=" not in tag:
            extra += ' width="%d" height="%d"' % (w, h)
        if "loading=" not in tag:
            extra += ' loading="lazy"'
        if "decoding=" not in tag:
            extra += ' decoding="async"'
        tag = tag.replace(src.group(0), 'src="/img/%s.png?v=%s"' % (name, version(path)), 1)
        return tag[:-1].rstrip("/").rstrip() + extra + ">"
    return re.sub(r"<img\b[^>]*>", one, body)


def words(fragment):
    return len(re.findall(r"\w+", text_of(fragment)))


# --- Pieces every page shares -----------------------------------------------

def lockup(cls, href=None, eager=False):
    pic = ('<picture><source media="(prefers-color-scheme: dark)" srcset="/img/lockup.png">'
           '<img src="/img/lockup-light.png" width="1405" height="400" alt="ZyperOS"%s></picture>'
           % ("" if eager else ' loading="lazy"'))
    if href:
        return '<a class="%s" href="%s" aria-label="ZyperOS home">%s</a>' % (cls, href, pic.replace('alt="ZyperOS"', 'alt=""'))
    return '<span class="%s">%s</span>' % (cls, pic)


# The share card every page has unless it has its own: site/og.png, the Pixel 2
OG = ("/og.png", "ZyperOS, custom firmware for retro handhelds: Pick up. Play on., beside five handhelds it runs on")


def head(title, desc, url, og_type, graph, assets, extra="", og=OG):
    return """<!doctype html>
<!-- Written by mk/blog.py: change the post in site/blog/, or the script. -->
<html lang="en">
<head>
<meta charset="utf-8">
<meta name="viewport" content="width=device-width, initial-scale=1, viewport-fit=cover">
<title>{t}</title>
<meta name="description" content="{d}">
<link rel="canonical" href="{u}">
<meta property="og:title" content="{t}">
<meta property="og:description" content="{d}">
<meta property="og:url" content="{u}">
<meta property="og:type" content="{ot}">
<meta property="og:site_name" content="ZyperOS">
<meta property="og:locale" content="en_US">
<meta property="og:image" content="{s}{og}">
<meta property="og:image:width" content="1200">
<meta property="og:image:height" content="630">
<meta property="og:image:alt" content="{oa}">
{extra}<meta name="twitter:card" content="summary_large_image">
<meta name="twitter:title" content="{t}">
<meta name="twitter:description" content="{d}">
<meta name="twitter:image" content="{s}{og}">
<meta name="twitter:image:alt" content="{oa}">
<meta name="color-scheme" content="light dark">
<meta name="theme-color" content="#e6e4da" media="(prefers-color-scheme: light)">
<meta name="theme-color" content="#111310" media="(prefers-color-scheme: dark)">
<link rel="icon" href="/favicon.ico" sizes="48x48">
<link rel="icon" href="/favicon.svg" type="image/svg+xml">
<link rel="icon" href="/favicon-96.png" type="image/png" sizes="96x96">
<link rel="apple-touch-icon" href="/apple-touch-icon.png">
<link rel="manifest" href="/site.webmanifest">
<link rel="alternate" type="application/rss+xml" title="ZyperOS Blog" href="/blog/feed.xml">
<script type="application/ld+json">
{ld}
</script>
<link rel="preconnect" href="https://fonts.googleapis.com">
<link rel="preconnect" href="https://fonts.gstatic.com" crossorigin>
<link rel="stylesheet" href="https://fonts.googleapis.com/css2?family=Lexend:wght@400;600&display=swap">
<link rel="stylesheet" href="/blog.css?v={cv}">
<script src="/blog.js?v={jv}" defer></script>
</head>
<body>
""".format(t=esc(title), d=esc(desc), u=url, ot=og_type, s=SITE, extra=extra, og=og[0], oa=esc(og[1]),
           ld=json.dumps({"@context": "https://schema.org", "@graph": graph}, indent=1, ensure_ascii=False),
           cv=assets["css"], jv=assets["js"])


def nav(active="Blog", current="page"):
    # mk/site_header.py renders this same component for every site page.
    return '<!-- site-header active="%s" current="%s" -->\n' % (active, current)


def footer():
    return """<footer>
  <div class="in">
    %s
    <span class="meta">ZyperOS is free and open source, under GPL-3.0.</span>
    <span class="links">
      <a href="/">Home</a>
      <a href="/handhelds/">Handhelds</a>
      <a href="/blog/">Blog</a>
      <a href="/blog/about-zyperos/">About</a>
      <a href="/blog/zyperos-guide/">Guide</a>
      <a href="/blog/zyperos-guide/#license-and-name">License</a>
      <a href="/blog/zyperos-guide/#license-and-name">Trademark</a>
    </span>
  </div>
</footer>
</body>
</html>
""" % lockup("lockup")


def crumb_graph(trail):
    return {"@type": "BreadcrumbList", "itemListElement": [
        {"@type": "ListItem", "position": i + 1, "name": name, "item": url} for i, (name, url) in enumerate(trail)]}


# --- The pages --------------------------------------------------------------

ZBOX = """<aside class="zbox" aria-label="ZyperOS guides">
  <img src="/img/zyper.svg" width="90" height="87" alt="">
  <div>
    <p><b>Your handheld, made yours.</b> Find the next step in the ZyperOS guide.</p>
    <span class="row"><a class="btn go" href="/blog/zyperos-guide/">Open the guide</a><a class="btn alt" href="/">Explore ZyperOS</a></span>
  </div>
</aside>"""

ZMINI = """<div class="zmini">
  <img src="/img/zyper.svg" width="60" height="58" alt="">
  <b>ZyperOS</b>
  <p>Ready to start? Install ZyperOS on your {short}.</p>
  <a class="btn go" href="/blog/{install}">Installation guide</a>{page}
</div>"""

# Each handheld's install guide, for the side box of a post with that device
INSTALL = {"pixel2": "install-custom-firmware-gkd-pixel-2/#installing-zyperos",
           "r36s": "install-custom-firmware-r36s/#write-zyperos-to-the-card"}


def handhelds():
    """site/devices.json's handhelds that a release carries: {id: (name, short)}."""
    data = json.loads((ROOT / "site" / "devices.json").read_text(encoding="utf-8"))
    return {d["id"]: (d["name"], d["short"]) for d in data["devices"] if not d.get("test")}


def zmini(post):
    device = post.get("device") or "pixel2"
    card = og_card(device)
    link = ""
    if card != OG:
        link = '\n  <a href="/handhelds/%s/">What works on the %s</a>' % (card[0][4:-4], esc(handhelds()[device][1]))
    return ZMINI.format(short=esc(handhelds()[device][1]), install=INSTALL[device], page=link)


def related_for(post, posts):
    by_slug = {p["slug"]: p for p in posts}
    picks = [by_slug[s] for s in post["related"]][:3]
    for p in sorted(posts, key=lambda p: (p["topic"] != post["topic"], p["weight"], p["slug"])):
        if len(picks) == 3:
            break
        if p["slug"] != post["slug"] and p not in picks:
            picks.append(p)
    return picks


def render_post(post, posts, assets, used):
    body = expand_marks(post["body"])
    body = images(body, used)
    body, toc = headings(body)
    if post["topic"] == "compare" and "sources" not in [hid for hid, _ in toc]:
        raise Fail("%s: no <h2>Sources</h2>" % post["slug"])
    lead = re.match(r"\s*<p>(.*?)</p>", body, re.S)
    if not lead:
        raise Fail("%s: the article does not start with its lead paragraph" % post["slug"])
    rest = body[lead.end():].strip()
    minutes = max(1, round(words(body) / 220))
    label = TOPICS[post["topic"]][0]
    crumb = post.get("crumb") or post["title"]
    toc_items = "".join('<li><a href="#%s">%s</a></li>' % (hid, esc(t)) for hid, t in toc)
    when = '<time datetime="%s">%s</time>' % (post["published"], long_day(post["published"]))
    if post["updated"] != post["published"]:
        when += ' · Updated <time datetime="%s">%s</time>' % (post["updated"], long_day(post["updated"]))
    rel = "".join('<li><a href="/blog/%s/"><span class="topic">%s</span><b>%s</b></a></li>'
                  % (p["slug"], TOPICS[p["topic"]][0], esc(p["title"])) for p in related_for(post, posts))
    graph = [
        {"@type": "BlogPosting", "@id": post["url"] + "#article", "headline": post["title"],
         "description": post["description"], "datePublished": post["published"],
         "dateModified": post["updated"], "author": AUTHOR, "publisher": AUTHOR,
         "image": "%s/img/%s.png" % (SITE, post["image"]), "mainEntityOfPage": post["url"],
         "inLanguage": "en", "articleSection": label, "wordCount": words(body),
         "isPartOf": {"@type": "Blog", "@id": SITE + "/blog/#blog", "name": "ZyperOS Blog", "url": SITE + "/blog/"},
         "about": {"@type": "SoftwareApplication", "@id": SITE + "/#software", "name": "ZyperOS",
                   "operatingSystem": ", ".join(n for n, _ in handhelds().values()),
                   "applicationCategory": "GameApplication"}},
        crumb_graph([("ZyperOS", SITE + "/"), ("Blog", SITE + "/blog/"), (crumb, post["url"])]),
    ]
    extra = ('<meta property="article:published_time" content="%s">\n'
             '<meta property="article:modified_time" content="%s">\n'
             '<meta property="article:section" content="%s">\n' % (post["published"], post["updated"], label))
    if 'data-downloads' in body:
        extra += '<script src="/downloads.js?v=%s" defer></script>\n' % version(ROOT / 'site/downloads.js')
    page = head(post["title"], post["description"], post["url"], "article", graph, assets, extra, og_card(post.get("device")))
    active = "Guide" if post["topic"] == "guide" else "Blog"
    exact_page = post["slug"] == "zyperos-guide"
    page += nav(active, "page" if exact_page else "true")
    page += """<main class="in post">
<article>
  <nav class="crumbs" aria-label="Breadcrumb"><ol><li><a href="/">ZyperOS</a></li><li><a href="/blog/">Blog</a></li><li aria-current="page">{crumb}</li></ol></nav>
  <header class="post-head">
    <span class="topic">{label}</span>
    <h1>{title}</h1>
    <p class="meta">By Tarik Caramanico · {when} · {mins} min read</p>
  </header>
  <p class="lead">{lead}</p>
{zbox}
  <details class="toc-inline"><summary>On this page</summary><ol>{toc}</ol></details>
  <div class="prose">
{rest}
  </div>
  <section class="related" aria-labelledby="read-next"><h2 id="read-next">Read next</h2><ul>{rel}</ul></section>
</article>
<aside class="side" aria-label="On this page">
  <nav class="toc"><b>On this page</b><ol>{toc}</ol></nav>
{zmini}
</aside>
</main>
""".format(crumb=esc(crumb), label=label, title=esc(post["title"]), when=when, mins=minutes,
           lead=lead.group(1).strip(), zbox=ZBOX if post["topic"] == "compare" else "",
           toc=toc_items, rest=rest, rel=rel, zmini="" if post["topic"] == "story" else zmini(post))
    return page + footer()


def render_index(posts, assets):
    url = SITE + "/blog/"
    cards = []
    for i, p in enumerate(posts):
        w, h = png_size(SHOTS / (p["image"] + ".png"))
        lazy = "" if i < 3 else ' loading="lazy"'
        fit = ' class="image-contain"' if p.get("image_fit") == "contain" else ""
        cards.append('<li data-topic="%s"><a class="card" href="/blog/%s/"><img src="/img/%s.png?v=%s" width="%d" height="%d" alt=""%s%s decoding="async">'
                     '<span class="topic">%s</span><b>%s</b><span class="soft">%s</span>'
                     '<span class="meta"><time datetime="%s">%s</time></span></a></li>'
                     % (p["topic"], p["slug"], p["image"], version(SHOTS / (p["image"] + ".png")), w, h, fit, lazy, TOPICS[p["topic"]][0], esc(p["title"]),
                        esc(p["summary"]), p["published"], long_day(p["published"])))
    chips = '<button type="button" data-topic="all" aria-pressed="true">All</button>' + "".join(
        '<button type="button" data-topic="%s" aria-pressed="false">%s</button>' % (t, TOPICS[t][1]) for t in TOPICS)
    graph = [
        {"@type": "Blog", "@id": SITE + "/blog/#blog", "name": "ZyperOS Blog", "url": url,
         "description": INDEX_DESC, "inLanguage": "en", "publisher": AUTHOR,
         "blogPost": [{"@type": "BlogPosting", "headline": p["title"], "url": p["url"],
                       "datePublished": p["published"], "dateModified": p["updated"]} for p in posts]},
        crumb_graph([("ZyperOS", SITE + "/"), ("Blog", url)]),
    ]
    page = head(INDEX_TITLE, INDEX_DESC, url, "website", graph, assets)
    page += nav()
    page += """<main class="in">
  <header class="blog-head">
    <h1>Guides and comparisons for the GKD Pixel 2 and the R36S</h1>
    <p class="soft">How to set up the GKD Pixel 2 and the R36S, and how ZyperOS compares with the other systems for the Pixel 2, with a source for every claim about them.</p>
    <div class="chips" role="group" aria-label="Show" hidden>{chips}</div>
  </header>
  <ul class="cards">
{cards}
  </ul>
</main>
<script>document.querySelector(".chips").hidden = false;</script>
""".format(chips=chips, cards="\n".join(cards))
    return page + footer()


def render_feed(posts):
    items = []
    for p in posts:
        when = datetime.fromisoformat(p["published"] + "T12:00:00").replace(tzinfo=timezone.utc)
        items.append("""  <item>
    <title>{t}</title>
    <link>{u}</link>
    <guid isPermaLink="true">{u}</guid>
    <pubDate>{d}</pubDate>
    <category>{c}</category>
    <description>{s}</description>
  </item>""".format(t=esc(p["title"]), u=p["url"], d=format_datetime(when), c=TOPICS[p["topic"]][0],
                    s=esc(p["description"])))
    newest = max(p["updated"] for p in posts)
    build = datetime.fromisoformat(newest + "T12:00:00").replace(tzinfo=timezone.utc)
    return """<?xml version="1.0" encoding="UTF-8"?>
<rss version="2.0" xmlns:atom="http://www.w3.org/2005/Atom">
<channel>
  <title>ZyperOS Blog</title>
  <link>{s}/blog/</link>
  <atom:link href="{s}/blog/feed.xml" rel="self" type="application/rss+xml"/>
  <description>{d}</description>
  <language>en</language>
  <lastBuildDate>{b}</lastBuildDate>
{items}
</channel>
</rss>
""".format(s=SITE, d=esc(INDEX_DESC), b=format_datetime(build), items="\n".join(items))


# --- The handheld pages -------------------------------------------------------
#
# One page for each handheld ZyperOS runs on, at /handhelds/<slug>/, from
# site/handhelds/<slug>.html: key lines, three dashes and the article, as a
# post. Its keys:
#
#     title, description, summary, published, updated   as a post's
#     device     optional: its id in site/devices.json, for its poster and
#                captures; a handheld with none there (a board the R36S's
#                image carries) names itself with name and short, and wears
#                the R36S's poster until it has a model of its own
#     name, short   its name and short name, when it has no device
#     crumb      its short name, for the breadcrumb
#     family     its group on the hub: TrimUI, R36S, GKD or More
#     clone      optional: yes on a page about the R36S's clone boards, which
#                are R36S, not a handheld of their own in the count the README
#                and the site state (tools/facts.py)
#     card       the line under its name on its share card (site/og/<slug>.png,
#                tools/site-og-handhelds.sh)
#     since      the first release that runs it, X.Y.Z
#     version    the release the page describes, X.Y.Z
#     image      the card image that carries it (R36S, TrimUI Brick, or its own)
#     guides     the blog's posts for it, by slug, comma-separated (may be empty)
#     weight     optional: its place among its family's on the hub, lower first (50)
#     install    optional: its install guide's slug, for the side box
#
# site/release.json says which release is out (latest, and its day once it
# is known) and which is in testing (candidate, or null). A page about a
# release candidate says so under its lead, with where it is.
#
# In the article: the first paragraph is the lead; the <ol class="steps">
# under an <h2> is that heading's HowTo, its steps; and <h2 id="questions">
# holds the questions, each an <h3> with its answer after it, the FAQPage.

HSRC = ROOT / "site" / "handhelds"
HREQUIRED = ("title", "description", "summary", "published", "updated", "crumb", "family", "card",
             "since", "version", "image")
# The hub's groups, in the site's order of handhelds: TrimUI, the R36S, GKD, the rest
FAMILIES = (("TrimUI", "TrimUI"), ("R36S", "The R36S family"), ("GKD", "GKD"), ("More", "More handhelds"))
HUB_TITLE = "Handhelds ZyperOS Runs On: TrimUI, R36S Family, GKD Pixel 2"
HUB_DESC = ("Every handheld ZyperOS runs on: TrimUI Brick and Smart Pro, the R36S, its clones, R36S Plus and R36H, "
            "GKD Pixel 2, BatleXP G350, RGB20S and RG35XX SP.")
# The hub's own order of those groups: the R36S family last
HUB_ORDER = ("TrimUI", "GKD", "More", "R36S")
# A handheld with no model of its own wears this one's poster
PLACEHOLDER = "r36s"
RELEASES = "https://github.com/tarikbc/ZyperOS/releases"


def vkey(v):
    return tuple(int(n) for n in v.split("."))


def release():
    """site/release.json: the release that is out, its day, and the one in testing."""
    r = json.loads((ROOT / "site" / "release.json").read_text(encoding="utf-8"))
    if not re.fullmatch(r"\d+\.\d+\.\d+", r["latest"]) or (r.get("day") and not re.fullmatch(r"\d{4}-\d{2}-\d{2}", r["day"])):
        raise Fail("site/release.json: latest is X.Y.Z and day YYYY-MM-DD or null")
    if r.get("candidate") and vkey(r["candidate"]) <= vkey(r["latest"]):
        raise Fail("site/release.json: the candidate is not newer than the latest release")
    return r


def device_model(device):
    data = json.loads((ROOT / "site" / "devices.json").read_text(encoding="utf-8"))
    return next((d for d in data["devices"] if d["id"] == device), None)


def load_handhelds(posts):
    rel = release()
    slugs = {p["slug"] for p in posts}
    pages = []
    for path in sorted(HSRC.glob("*.html")):
        if path.name.startswith("_"):
            continue
        page = keys_and_body(path, HREQUIRED)
        for key in ("since", "version"):
            if not re.fullmatch(r"\d+\.\d+\.\d+", page[key]):
                raise Fail("%s: %s is X.Y.Z" % (path.name, key))
        if vkey(page["version"]) > vkey(rel["latest"]) and page["version"] != rel.get("candidate"):
            raise Fail("%s: version %s is neither the latest release nor the one in testing" % (path.name, page["version"]))
        if page["family"] not in dict(FAMILIES):
            raise Fail("%s: family is one of %s" % (path.name, ", ".join(dict(FAMILIES))))
        if page.get("device"):
            d = device_model(page["device"])
            if not d:
                raise Fail("%s: device %s is not in site/devices.json" % (path.name, page["device"]))
            page.setdefault("name", d["name"])
            page.setdefault("short", d["short"])
            page["model"] = d["model"]
        elif not page.get("name") or not page.get("short"):
            raise Fail("%s: no device, so name and short" % path.name)
        else:
            page["model"] = device_model(PLACEHOLDER)["model"]
            page["placeholder"] = True
        page["guides"] = [s.strip() for s in page.get("guides", "").split(",") if s.strip()]
        for s in page["guides"] + ([page["install"]] if page.get("install") else []):
            if s not in slugs:
                raise Fail("%s: %s is not a post" % (path.name, s))
        page["url"] = "%s/handhelds/%s/" % (SITE, page["slug"])
        page["out"] = vkey(page["version"]) <= vkey(rel["latest"])
        page["new"] = vkey(page["since"]) > vkey(rel["latest"])
        pages.append(page)
    if len({p["device"] for p in pages if p.get("device")}) != len([p for p in pages if p.get("device")]):
        raise Fail("two handheld pages for one handheld")
    order = [f for f, _ in FAMILIES]
    pages.sort(key=lambda p: (order.index(p["family"]), int(p.get("weight", "50")), p["slug"]))
    return pages


def og_card(device):
    """A handheld's own share card (tools/site-og-handhelds.sh draws it), if a
    page for it has one, else the site's."""
    for path in sorted(HSRC.glob("*.html")) if device else ():
        head = path.read_text(encoding="utf-8").partition("\n---\n")[0]
        if re.search(r"^device:\s*%s\s*$" % re.escape(device), head, re.M) and (ROOT / "site" / "og" / (path.stem + ".png")).is_file():
            name = re.search(r"^crumb:\s*(.+)$", head, re.M).group(1).strip()
            return ("/og/%s.png" % path.stem, "ZyperOS, custom firmware for the %s" % name)
    return OG


def page_card(page):
    if (ROOT / "site" / "og" / (page["slug"] + ".png")).is_file():
        return ("/og/%s.png" % page["slug"], "ZyperOS, custom firmware for the %s" % page["name"])
    return OG


def howto(body, page):
    """The steps of the article's one <ol class="steps">, and the heading over it."""
    lists = list(re.finditer(r'<ol class="steps">(.*?)</ol>', body, re.S))
    if len(lists) != 1:
        raise Fail("%s: one <ol class=\"steps\"> for its install steps, not %d" % (page["slug"], len(lists)))
    over = re.findall(r"<h2[^>]*>(.*?)</h2>", body[:lists[0].start()], re.S)
    if not over:
        raise Fail("%s: its steps have no heading over them" % page["slug"])
    steps = [text_of(s) for s in re.findall(r"<li>(.*?)</li>", lists[0].group(1), re.S)]
    if len(steps) < 2:
        raise Fail("%s: its steps have fewer than two items" % page["slug"])
    return text_of(over[-1]), steps


def questions(body, page):
    """The questions under <h2 id="questions">, each its <h3> and the answer after it."""
    m = re.search(r'<h2 id="questions">.*?</h2>(.*?)(?=<h2\b|\Z)', body, re.S)
    if not m:
        raise Fail('%s: no <h2 id="questions">' % page["slug"])
    parts = re.split(r"<h3[^>]*>(.*?)</h3>", m.group(1), flags=re.S)
    pairs = [(text_of(parts[i]), " ".join(text_of(parts[i + 1]).split())) for i in range(1, len(parts) - 1, 2)]
    if not pairs or any(not q or not a for q, a in pairs):
        raise Fail("%s: a question with no answer, or no questions" % page["slug"])
    return pairs


def testing_note(page):
    """The page's top note while the release it describes is in testing."""
    rel = release()
    if page["out"]:
        return ""
    if page["new"]:
        runs = "ZyperOS %s, the latest release, does not run on the %s yet." % (rel["latest"], page["short"])
    else:
        runs = "ZyperOS %s, the latest release, runs on it already, as the page's install steps say." % rel["latest"]
    return ('<p class="note"><strong>ZyperOS %s is in testing.</strong> %s Until %s is out, its release candidate '
            'is on <a href="%s">the releases page</a>: there, download ZyperOS Installer and the %s card image, and '
            'choose that image at the installer\'s <strong>Which ZyperOS?</strong> step. A handheld on ZyperOS '
            'already gets it from <strong>MENU &gt; System Update</strong> with <strong>MENU &gt; System &gt; '
            'Update Channel</strong> on Test.</p>' % (page["version"], runs, page["version"], RELEASES, esc(page["image"])))


def render_handheld(page, pages, posts, assets, used):
    rel = release()
    body = expand_marks(page["body"])
    body = images(body, used)
    body, toc = headings(body)
    lead = re.match(r"\s*<p>(.*?)</p>", body, re.S)
    if not lead:
        raise Fail("%s: the article does not start with its lead paragraph" % page["slug"])
    rest = body[lead.end():].strip()
    steps_name, steps = howto(body, page)
    faq = questions(body, page)
    by_slug = {p["slug"]: p for p in posts}
    shots = ["%s/img/%s.png" % (SITE, s) for s in re.findall(r'src="/img/([^"?]+)\.png', body)]
    card = page_card(page)
    software = {
        "@type": "SoftwareApplication", "@id": page["url"] + "#software", "name": "ZyperOS",
        "description": page["description"], "applicationCategory": "GameApplication",
        "applicationSubCategory": "Custom firmware for retro handhelds", "operatingSystem": page["name"],
        "softwareVersion": page["version"], "downloadUrl": SITE + "/download/",
        "installUrl": page["url"] + "#" + slugify(steps_name),
        "license": "https://www.gnu.org/licenses/gpl-3.0.html", "isAccessibleForFree": True,
        "offers": {"@type": "Offer", "price": "0", "priceCurrency": "USD"},
        "author": AUTHOR, "url": page["url"], "image": SITE + card[0],
        "sameAs": ["https://github.com/tarikbc/ZyperOS"]}
    if page["out"]:
        software["releaseNotes"] = "https://github.com/tarikbc/ZyperOS/releases/tag/v" + page["version"]
        if page["version"] == rel["latest"] and rel.get("day"):
            software["datePublished"] = rel["day"]
    if shots:
        software["screenshot"] = shots
    graph = [
        {"@type": "WebPage", "@id": page["url"] + "#page", "url": page["url"], "name": page["title"],
         "description": page["description"], "inLanguage": "en", "datePublished": page["published"],
         "dateModified": page["updated"], "author": AUTHOR, "mainEntity": {"@id": software["@id"]},
         "breadcrumb": {"@id": page["url"] + "#crumbs"},
         "isPartOf": {"@type": "WebSite", "@id": SITE + "/#website", "name": "ZyperOS", "url": SITE + "/"}},
        software,
        {"@type": "HowTo", "@id": page["url"] + "#install", "name": steps_name,
         "step": [{"@type": "HowToStep", "position": i + 1, "text": s} for i, s in enumerate(steps)]},
        {"@type": "FAQPage", "@id": page["url"] + "#questions", "mainEntity": [
            {"@type": "Question", "name": q, "acceptedAnswer": {"@type": "Answer", "text": a}} for q, a in faq]},
        dict(crumb_graph([("ZyperOS", SITE + "/"), ("Handhelds", SITE + "/handhelds/"), (page["crumb"], page["url"])]),
             **{"@id": page["url"] + "#crumbs"}),
    ]
    if page["out"] and page["version"] == rel["latest"] and rel.get("day"):
        when = 'For ZyperOS %s, released <time datetime="%s">%s</time>' % (page["version"], rel["day"], long_day(rel["day"]))
    else:
        when = "For ZyperOS %s" % page["version"]
    when += ' · Updated <time datetime="%s">%s</time>' % (page["updated"], long_day(page["updated"]))
    toc_items = "".join('<li><a href="#%s">%s</a></li>' % (hid, esc(t)) for hid, t in toc)
    guides = ""
    if page["guides"]:
        guides = ('<section class="related" aria-labelledby="guides"><h2 id="guides">Guides for the %s</h2><ul>%s</ul></section>'
                  % (esc(page["short"]), "".join('<li><a href="/blog/%s/"><span class="topic">%s</span><b>%s</b></a></li>'
                                                  % (s, TOPICS[by_slug[s]["topic"]][0], esc(by_slug[s]["title"])) for s in page["guides"])))
    family = [p for p in pages if p is not page and p["family"] == page["family"]]
    others = [p for p in pages if p is not page and p["family"] != page["family"]]
    elsewhere = ""
    if family:
        elsewhere += '<p class="meta">On the same card or family: %s.</p>' % joined(
            ['<a href="/handhelds/%s/">the %s</a>' % (p["slug"], esc(p["name"])) for p in family])
    if others:
        elsewhere += '<p class="meta">ZyperOS also runs on %s.</p>' % joined(
            ['<a href="/handhelds/%s/">the %s</a>' % (p["slug"], esc(p["name"])) for p in others])
    side_install = ('<a class="btn go" href="/blog/%s/">Installation guide</a>' % page["install"]) if page.get("install") \
        else '<a class="btn go" href="#%s">Install it</a>' % slugify(steps_name)
    pw, ph = page["model"]["poster_px"]
    poster = ('<img class="handheld-poster" src="/%s" width="%d" height="%d" alt="%s running ZyperOS" fetchpriority="high">'
              % (page["model"]["poster"], pw, ph, esc(page["model"]["label"])))
    head_class = "post-head handheld-head"
    label = "Handheld"
    out = head(page["title"], page["description"], page["url"], "website", graph, assets, og=card)
    out += nav("Handhelds")
    out += """<main class="in post">
<article>
  <nav class="crumbs" aria-label="Breadcrumb"><ol><li><a href="/">ZyperOS</a></li><li><a href="/handhelds/">Handhelds</a></li><li aria-current="page">{crumb}</li></ol></nav>
  <header class="{head_class}">
    <div>
      <span class="topic">{label}</span>
      <h1>ZyperOS, custom firmware for the {name}</h1>
      <p class="meta">By Tarik Caramanico · {when}</p>
    </div>
    {poster}
  </header>
  <p class="lead">{lead}</p>
  {note}
  <details class="toc-inline"><summary>On this page</summary><ol>{toc}</ol></details>
  <div class="prose">
{rest}
  </div>
  {guides}
  {elsewhere}
</article>
<aside class="side" aria-label="On this page">
  <nav class="toc"><b>On this page</b><ol>{toc}</ol></nav>
<div class="zmini">
  <img src="/img/zyper.svg" width="60" height="58" alt="">
  <b>ZyperOS {version}</b>
  <p>Free and open source, for your {short}.</p>
  {side_install}
  <a class="btn alt" href="/download/">Download</a>
</div>
</aside>
</main>
""".format(crumb=esc(page["crumb"]), name=esc(page["name"]), short=esc(page["short"]), when=when, head_class=head_class,
           label=label, poster=poster, note=testing_note(page), lead=lead.group(1).strip(), toc=toc_items,
           rest=rest, guides=guides, elsewhere=elsewhere, version=page["version"], side_install=side_install)
    return out + footer()


def joined(items):
    return items[0] if len(items) == 1 else ", ".join(items[:-1]) + " and " + items[-1]


def render_hub(pages, assets):
    rel = release()
    url = SITE + "/handhelds/"
    sections = []
    for family in HUB_ORDER:
        title = dict(FAMILIES)[family]
        cards = []
        for p in (p for p in pages if p["family"] == family):
            pw, ph = p["model"]["poster_px"]
            pic = '<img src="/%s" width="%d" height="%d" alt="" decoding="async" loading="lazy">' % (p["model"]["poster"], pw, ph)
            tag = "ZyperOS %s" % p["version"]
            if p["since"] == p["version"]:
                tag = "New in ZyperOS %s" % p["since"]
            cards.append('<li><a class="card handheld-card" href="/handhelds/%s/">%s'
                         '<span class="topic">%s</span><b>%s</b><span class="soft">%s</span></a></li>'
                         % (p["slug"], pic, esc(tag), esc(p["name"]), esc(p["summary"])))
        if cards:
            sections.append('<h2 class="hub-family">%s</h2>\n  <ul class="cards handheld-cards">\n%s\n  </ul>' % (esc(title), "\n".join(cards)))
    graph = [
        {"@type": "CollectionPage", "@id": url + "#page", "url": url, "name": HUB_TITLE, "description": HUB_DESC,
         "inLanguage": "en", "author": AUTHOR,
         "mainEntity": {"@type": "ItemList", "itemListElement": [
             {"@type": "ListItem", "position": i + 1, "name": p["name"], "url": p["url"]}
             for i, p in enumerate(sorted(pages, key=lambda p: HUB_ORDER.index(p["family"])))]}},
        crumb_graph([("ZyperOS", SITE + "/"), ("Handhelds", url)]),
    ]
    if rel.get("candidate"):
        intro = ("Each page is about ZyperOS %s, in testing now: until it is out, its release candidate is on "
                 '<a href="%s">the releases page</a>. ZyperOS %s, the latest release, runs on the GKD Pixel 2, the TrimUI '
                 "Brick, the TrimUI Smart Pro and the R36S. Pick yours for how to install it, what works on it and its "
                 "guides." % (rel["candidate"], RELEASES, rel["latest"]))
    else:
        intro = ("ZyperOS %s, the latest release, runs on every handheld below. Pick yours for how to install it, "
                 "what works on it and its guides." % rel["latest"])
    out = head(HUB_TITLE, HUB_DESC, url, "website", graph, assets)
    out += nav("Handhelds")
    out += """<main class="in">
  <header class="blog-head">
    <nav class="crumbs" aria-label="Breadcrumb"><ol><li><a href="/">ZyperOS</a></li><li aria-current="page">Handhelds</li></ol></nav>
    <h1>The handhelds ZyperOS runs on</h1>
    <p class="soft">{intro}</p>
  </header>
  {sections}
</main>
""".format(intro=intro, sections="\n  ".join(sections))
    return out + footer()


def handheld_text(page, posts):
    """A handheld page as Markdown, for its own llms.txt and for llms-full.txt."""
    by_slug = {p["slug"]: p for p in posts}
    rel = release()
    if page["out"]:
        state = "for ZyperOS %s" % page["version"] + (", released %s" % long_day(rel["day"]) if rel.get("day") and page["version"] == rel["latest"] else "")
    else:
        state = "for ZyperOS %s, in testing (release candidates on %s)" % (page["version"], RELEASES)
    guides = "\n".join("- [%s](%s)" % (by_slug[s]["title"], by_slug[s]["url"]) for s in page["guides"])
    text = ("# ZyperOS, custom firmware for the %s\n\n> %s\n\n%s · %s · updated %s\n\n%s\n"
            % (page["name"], page["description"], page["url"], state, long_day(page["updated"]), plain(page["body"])))
    if guides:
        text += "\n#### Guides for the %s\n\n%s\n" % (page["short"], guides)
    return text


def render_sitemap(posts, home_day, pages=()):
    # The home page in each of its languages (site/i18n/languages.json; mk/site_i18n.py writes them)
    homes = [(SITE + "/" + (L["dir"] + "/" if L["dir"] else ""), home_day)
             for L in json.loads((ROOT / "site" / "i18n" / "languages.json").read_text(encoding="utf-8"))["languages"]]
    urls = homes + [(SITE + "/tip/", home_day), (SITE + "/download/", home_day),
                    (SITE + "/blog/", max(p["updated"] for p in posts))]
    urls += [(p["url"], p["updated"]) for p in posts]
    if pages:
        urls += [(SITE + "/handhelds/", max(p["updated"] for p in pages))] + [(p["url"], p["updated"]) for p in pages]
    lines = "\n".join("  <url><loc>%s</loc><lastmod>%s</lastmod></url>" % u for u in urls)
    return ('<?xml version="1.0" encoding="UTF-8"?>\n'
            '<urlset xmlns="http://www.sitemaps.org/schemas/sitemap/0.9">\n%s\n</urlset>\n' % lines)


def llms_order(posts):
    """The posts as llms.txt and llms-full.txt list them: by topic, then weight."""
    return [p for topic in TOPICS
            for p in sorted((p for p in posts if p["topic"] == topic), key=lambda p: (p["weight"], p["slug"]))]


def handhelds_section(pages):
    """llms.txt's Handhelds section: each handheld page, and its own llms.txt."""
    if not pages:
        return ""
    out = ["", "## Handhelds", "- [Every handheld](%s/handhelds/): the handhelds ZyperOS runs on." % SITE]
    for p in pages:
        out.append("- [ZyperOS for the %s](%s): %s As text: %sllms.txt" % (p["name"], p["url"], p["summary"], p["url"]))
    return "\n".join(out) + "\n"


def handhelds_full(pages, posts):
    """What llms-full.txt has before the blog: every handheld page as text."""
    if not pages:
        return ""
    return "\n## Handhelds\n\n" + "\n".join(handheld_text(p, posts).replace("# ZyperOS, custom", "### ZyperOS, custom", 1)
                                           for p in pages)


def llms_section(posts):
    out = ["", "## Blog", "- [Blog index](%s/blog/): guides and comparisons for the GKD Pixel 2, and installing on the R36S." % SITE]
    for p in llms_order(posts):
        out.append("- [%s](%s): %s" % (p["title"], p["url"], p["summary"]))
    return "\n".join(out) + "\n"


class PlainText(HTMLParser):
    """A post's article as text for llms-full.txt: an <h2> or <h3> as a
    Markdown heading under the post's own, each paragraph, list item and
    table row a line of its own, a link as [words](address), code in
    backticks and a <pre> fenced; the pictures left out."""

    HEADS = {"h2": "#### ", "h3": "##### "}

    def __init__(self):
        super().__init__(convert_charrefs=True)
        self.blocks = []    # a paragraph, a list or a table each
        self.words = []     # the line being read
        self.prefix = ""    # its start: a heading's hashes, an item's mark
        self.tight = False  # the last block a list or a table, which the next line joins
        self.lists = []     # the open lists: [tag, items so far]
        self.cells = None   # the cells of the row being read
        self.rows = 0       # the table's rows so far
        self.hrefs = []
        self.pre = False

    def add(self, text, tight=False):
        if tight and self.tight:
            self.blocks[-1] += "\n" + text
        else:
            self.blocks.append(text)
        self.tight = tight

    def flush(self):
        text = re.sub(r"\s+", " ", "".join(self.words)).strip()
        self.words = []
        if text:
            self.add(self.prefix + text, tight=bool(self.lists))

    def handle_starttag(self, tag, attrs):
        if tag in ("p", "h2", "h3", "figcaption", "summary", "li", "ul", "ol", "table", "tr", "pre"):
            self.flush()
        if tag in ("ul", "ol"):
            self.lists.append([tag, 0])
        elif tag == "li" and self.lists:
            self.lists[-1][1] += 1
            kind, n = self.lists[-1]
            self.prefix = "  " * (len(self.lists) - 1) + ("%d. " % n if kind == "ol" else "- ")
        elif tag in self.HEADS:
            self.prefix = self.HEADS[tag]
        elif tag == "table":
            self.rows, self.tight = 0, False
        elif tag == "tr":
            self.cells = []
        elif tag in ("td", "th"):
            self.words = []
        elif tag == "a":
            href = dict(attrs).get("href") or ""
            href = SITE + href if href.startswith("/") else href if re.match(r"https?:", href) else ""
            self.hrefs.append(href)
            if href:
                self.words.append("[")
        elif tag == "code" and not self.pre:
            self.words.append("`")
        elif tag == "pre":
            self.pre = True
        elif tag == "br":
            self.words.append(" ")

    def handle_endtag(self, tag):
        if tag in ("p", "h2", "h3", "figcaption", "summary", "li"):
            self.flush()
            self.prefix = ""
        elif tag in ("ul", "ol"):
            self.flush()
            self.lists.pop()
            self.tight = self.tight and bool(self.lists)
        elif tag in ("td", "th") and self.cells is not None:
            self.cells.append(re.sub(r"\s+", " ", "".join(self.words)).strip().replace("|", "\\|"))
            self.words = []
        elif tag == "tr" and self.cells is not None:
            row = "| " + " | ".join(self.cells) + " |"
            if not self.rows:
                row += "\n|" + " --- |" * len(self.cells)
            self.add(row, tight=self.rows > 0)
            self.tight = True
            self.rows += 1
            self.cells = None
        elif tag == "table":
            self.tight = False
        elif tag == "a":
            href = self.hrefs.pop() if self.hrefs else ""
            if href:
                self.words.append("](%s)" % href)
        elif tag == "code" and not self.pre:
            self.words.append("`")
        elif tag == "pre":
            self.add("```\n%s\n```" % "".join(self.words).strip("\n"))
            self.words, self.pre = [], False

    def handle_data(self, data):
        self.words.append(data)


def plain(body):
    """A post's article as llms-full.txt has it: a mark as its words (Yes,
    No or Unknown, its tooltip after it), then PlainText."""
    def mark(m):
        words = (m.group(2) or "").strip()
        if m.group(1) == "unk":
            return "Unknown" + (" (%s)" % words if words else "")
        return ("Yes" if m.group(1) == "yes" else "No") + (" (%s)" % words if words else "")
    t = PlainText()
    t.feed(re.sub(r"\[(yes|no|unk)(?::\s*([^\]]*))?\]", mark, body))
    t.close()
    t.flush()
    return "\n\n".join(t.blocks)


def llms_full(posts):
    """What llms-full.txt has after llms.txt's own top: every post's whole
    article as text, in llms.txt's order, under its title, address and days."""
    out = ["", "## Blog", "", "Every post on %s/blog/, in full." % SITE]
    for p in llms_order(posts):
        when = "published " + long_day(p["published"])
        if p["updated"] != p["published"]:
            when += ", updated " + long_day(p["updated"])
        out += ["", "### " + p["title"], "", "%s · %s · %s" % (p["url"], TOPICS[p["topic"]][0], when),
                "", plain(p["body"])]
    return "\n".join(out) + "\n"


def build(out, home_day):
    posts = load_posts()
    if not posts:
        raise Fail("no posts in site/blog/")
    assets = {"css": version(ROOT / "site" / "blog.css"), "js": version(ROOT / "site" / "blog.js")}
    used = {p["image"] for p in posts} | {"lockup", "lockup-light"}
    (out / "blog").mkdir(parents=True, exist_ok=True)
    for p in posts:
        d = out / "blog" / p["slug"]
        d.mkdir(exist_ok=True)
        (d / "index.html").write_text(render_post(p, posts, assets, used), encoding="utf-8")
    (out / "blog" / "index.html").write_text(render_index(posts, assets), encoding="utf-8")
    (out / "blog" / "feed.xml").write_text(render_feed(posts), encoding="utf-8")
    pages = load_handhelds(posts)
    if pages:
        (out / "handhelds").mkdir(exist_ok=True)
        (out / "handhelds" / "index.html").write_text(render_hub(pages, assets), encoding="utf-8")
        for page in pages:
            d = out / "handhelds" / page["slug"]
            d.mkdir(exist_ok=True)
            (d / "index.html").write_text(render_handheld(page, pages, posts, assets, used), encoding="utf-8")
            (d / "llms.txt").write_text(handheld_text(page, posts), encoding="utf-8")
    download = out / "download" / "index.html"
    if download.is_file():
        rel, note = release(), ""
        if rel.get("candidate"):
            note = ('<p class="release-candidate">ZyperOS %s is in testing. Its release candidate, with its own ZyperOS '
                    'Installer and card images, is on <a href="%s">the releases page</a>, and a handheld on ZyperOS gets it '
                    'from <strong>MENU &gt; System Update</strong> with <strong>MENU &gt; System &gt; Update Channel</strong> '
                    'on Test.</p>' % (rel["candidate"], RELEASES))
        download.write_text(download.read_text(encoding="utf-8").replace("<!--release:candidate-->", note), encoding="utf-8")
    if (ROOT / "site" / "og").is_dir():
        shutil.copytree(ROOT / "site" / "og", out / "og", dirs_exist_ok=True)
    (out / "sitemap.xml").write_text(render_sitemap(posts, home_day, pages), encoding="utf-8")
    (out / "img").mkdir(exist_ok=True)
    for name in sorted(used):
        dest = out / "img" / (name + ".png")
        if not dest.exists():
            dest.parent.mkdir(parents=True, exist_ok=True)
            shutil.copyfile(SHOTS / (name + ".png"), dest)
    llms = out / "llms.txt"
    if llms.exists():
        top = llms.read_text(encoding="utf-8").rstrip("\n") + "\n"
        llms.write_text(top + handhelds_section(pages) + llms_section(posts), encoding="utf-8")
        (out / "llms-full.txt").write_text(top + handhelds_full(pages, posts) + llms_full(posts), encoding="utf-8")
    return posts


# --- make check-blog ----------------------------------------------------------

VOID = {"area", "base", "br", "col", "embed", "hr", "img", "input", "link", "meta", "source", "track", "wbr"}


class Balance(HTMLParser):
    """Every element a post opens, closed in order: a </td> for a <th> or a
    lost </li> is a page a browser repairs its own way."""

    def __init__(self):
        super().__init__(convert_charrefs=True)
        self.stack, self.errors = [], []

    def handle_starttag(self, tag, attrs):
        if tag not in VOID:
            self.stack.append((tag, self.getpos()[0]))

    def handle_endtag(self, tag):
        if tag in VOID:
            return
        if not self.stack or self.stack[-1][0] != tag:
            want = self.stack[-1] if self.stack else ("nothing", 0)
            self.errors.append("line %d: </%s> where <%s> from line %d is open"
                               % (self.getpos()[0], tag, want[0], want[1]))
            return
        self.stack.pop()


def balance(body):
    b = Balance()
    b.feed(body)
    b.close()
    return b.errors + ["<%s> from line %d never closed" % t for t in b.stack]


def tokens(css):
    """The custom properties of the first :root block and of the dark one."""
    light = re.search(r":root\s*\{(.*?)\}", css, re.S)
    dark = re.search(r"prefers-color-scheme:\s*dark\)\s*\{\s*:root\s*\{(.*?)\}", css, re.S)
    if not light or not dark:
        raise Fail("no light or dark :root block")
    read = lambda block: dict(re.findall(r"(--[\w-]+)\s*:\s*([^;]+);", block))
    return read(light.group(1)), read(dark.group(1))


def target(out, page, href, base=None):
    """The file an absolute or relative link on `page` reaches, and its #part;
    a relative one from the page's <base href> when it has one."""
    path, _, frag = href.partition("#")
    path = path.partition("?")[0]
    if base and not path.startswith("/"):
        path = base.rstrip("/") + "/" + path
    if not path:
        return page, frag
    if path.startswith("/"):
        f = out / path.lstrip("/")
    else:
        f = page.parent / path
    if path.endswith("/") or f.is_dir():
        f = f / "index.html"
    return f, frag


def redirects(out):
    """The paths Cloudflare's _redirects answers (its first field, such as
    /tip): a link to one reaches a page that is not a file in the build."""
    f = out / "_redirects"
    if not f.is_file():
        return set()
    return {line.split()[0] for line in f.read_text(encoding="utf-8").splitlines()
            if line.strip() and not line.lstrip().startswith("#")}


def check(out, posts):
    problems = []
    redirected = redirects(out)
    for src in sorted(SRC.glob("*.html")) + sorted(HSRC.glob("*.html")):
        text = src.read_text(encoding="utf-8")
        if "—" in text:
            problems.append("%s: an em dash; use a comma, a colon or two sentences" % src.name)
        # The license story names ZyperOS's first license on purpose, as history
        if re.search(r"polyform", text, re.I) and src.name != "zyperos-license-record.html":
            problems.append("%s: names PolyForm; ZyperOS is open source, under GPL-3.0" % src.name)
        if re.search(r"\b(?:is|are)\s+(?:not|no longer)\s+open[ -]source", text, re.I):
            problems.append("%s: says ZyperOS is not open source; it is, under GPL-3.0" % src.name)
        if re.search(r"\]\(https?://", text):
            problems.append("%s: a Markdown link; posts are HTML" % src.name)
        body = text.partition("\n---\n")[2]
        offset = text[:len(text) - len(body)].count("\n")
        for e in balance(body):
            problems.append("%s: %s" % (src.name, re.sub(r"line (\d+)", lambda m: "line %d" % (int(m.group(1)) + offset), e)))
    landing = (ROOT / "site" / "index.html").read_text(encoding="utf-8")
    css = (ROOT / "site" / "blog.css").read_text(encoding="utf-8")
    style = re.search(r"<style>(.*?)</style>", landing, re.S).group(1)
    for name, a, b in zip(("light", "dark"), tokens(style), tokens(css)):
        if a != b:
            diff = sorted(set(a.items()) ^ set(b.items()))
            problems.append("site/blog.css's %s colors differ from site/index.html's: %s" % (name, diff))
    sitemap = (out / "sitemap.xml").read_text(encoding="utf-8")
    locs = re.findall(r"<loc>([^<]+)</loc>", sitemap)
    for p in posts:
        if p["url"] not in locs:
            problems.append("sitemap.xml has no %s" % p["url"])
    for loc in locs:
        f, _ = target(out, out / "index.html", loc[len(SITE):] or "/")
        if not f.is_file():
            problems.append("sitemap.xml lists %s, which is not in the build" % loc)
    llms = (out / "llms.txt").read_text(encoding="utf-8")
    for p in posts:
        if p["url"] not in llms:
            problems.append("llms.txt has no line for %s" % p["slug"])
    pages = load_handhelds(posts)
    for p in pages:
        if p["url"] not in locs:
            problems.append("sitemap.xml has no %s" % p["url"])
        if "(%s)" % p["url"] not in llms:
            problems.append("llms.txt has no line for the %s's page" % p["name"])
        text = (out / "handhelds" / p["slug"] / "index.html").read_text(encoding="utf-8")
        found = set()
        for ld in re.findall(r'<script type="application/ld\+json">(.*?)</script>', text, re.S):
            found |= {n.get("@type") for n in json.loads(ld).get("@graph", [])}
        for kind in ("SoftwareApplication", "HowTo", "FAQPage", "BreadcrumbList"):
            if kind not in found:
                problems.append("handhelds/%s: no %s in its structured data" % (p["slug"], kind))
        if not (out / "handhelds" / p["slug"] / "llms.txt").is_file():
            problems.append("handhelds/%s: no llms.txt" % p["slug"])
        if not (ROOT / "site" / "og" / (p["slug"] + ".png")).is_file():
            problems.append("handhelds/%s: no site/og/%s.png (sh tools/site-og-handhelds.sh)" % (p["slug"], p["slug"]))
        if 'href="/handhelds/%s/"' % p["slug"] not in (out / "handhelds" / "index.html").read_text(encoding="utf-8"):
            problems.append("handhelds/: no link to the %s's page" % p["name"])
    full = (out / "llms-full.txt").read_text(encoding="utf-8")
    if not full.startswith(llms.partition("\n## Handhelds\n")[0].partition("\n## Blog\n")[0]):
        problems.append("llms-full.txt does not start with llms.txt's own top")
    for p in posts:
        if "\n### %s\n\n%s " % (p["title"], p["url"]) not in full:
            problems.append("llms-full.txt has no text for %s" % p["slug"])
    left = re.search(r"</?(?:a|p|li|ul|ol|table|thead|tbody|tr|td|th|h[1-6]|div|figure|figcaption|img"
                     r"|strong|em|code|kbd|pre|span|br)\b[^>]*>", full)
    if left:
        problems.append("llms-full.txt has HTML in it: %s" % left.group(0))
    pages = sorted(out.rglob("*.html"))
    ids = {}
    for page in pages:
        text = page.read_text(encoding="utf-8")
        ids[page] = set(re.findall(r'\bid="([^"]+)"', text))
    for page in pages:
        text = page.read_text(encoding="utf-8")
        rel = page.relative_to(out)
        if re.search(r'href="https://github\.com/tarikbc/ZyperOS/(?:blob|raw)/[^\"]+\.md(?:[#?][^\"]*)?"', text):
            problems.append("%s: a GitHub Markdown help link; use an on-site guide" % rel)
        for ld in re.findall(r'<script type="application/ld\+json">(.*?)</script>', text, re.S):
            try:
                json.loads(ld)
            except ValueError as e:
                problems.append("%s: its structured data is not JSON (%s)" % (rel, e))
        base = re.search(r'<base href="(/[^"]*)">', text)
        base = base.group(1) if base else None
        for href in re.findall(r'\b(?:href|src|srcset)="([^"]+)"', text):
            if re.match(r"(https?:|mailto:|data:)", href):
                continue
            if href.partition("#")[0].partition("?")[0] in redirected:
                continue
            # The ZyperOS Board is a Worker on zyperos.com/board (portal/), not a page here
            if re.match(r"/board(?:[/?#]|$)", href):
                continue
            f, frag = target(out, page, href, base)
            if not f.is_file():
                problems.append("%s: %s goes nowhere" % (rel, href))
            elif frag and f in ids and frag not in ids[f]:
                problems.append("%s: %s, no such id there" % (rel, href))
        if page.parent != out:
            m = re.search(r"<title>(.*?)</title>", text)
            if not m or len(html.unescape(m.group(1))) > TITLE_MAX:
                problems.append("%s: the title is missing or over %d characters" % (rel, TITLE_MAX))
            d = re.search(r'<meta name="description" content="([^"]*)"', text)
            if not d or len(html.unescape(d.group(1))) > DESC_MAX:
                problems.append("%s: the description is missing or over %d characters" % (rel, DESC_MAX))
    if 'href="/blog/"' not in landing:
        problems.append("site/index.html does not link to /blog/")
    return problems


def crc16(text):
    """CRC-16/CCITT-FALSE (polynomial 0x1021, from 0xFFFF), the BR Code's own."""
    crc = 0xFFFF
    for byte in text.encode("ascii"):
        crc ^= byte << 8
        for _ in range(8):
            crc = ((crc << 1) ^ 0x1021 if crc & 0x8000 else crc << 1) & 0xFFFF
    return crc


def emv(text):
    """A BR Code's fields (EMV MPM: two digits of id, two of length, the
    value), in order; Fail on one that runs past the end."""
    fields, i = [], 0
    while i < len(text):
        if not re.fullmatch(r"\d{4}", text[i:i + 4]) or i + 4 + int(text[i + 2:i + 4]) > len(text):
            raise Fail("a field at %d runs past the end" % i)
        n = int(text[i + 2:i + 4])
        fields.append((text[i:i + 2], text[i + 4:i + 4 + n]))
        i += 4 + n
    return fields


def pix_problems(code, key):
    """A static Pix code (Pix copia e cola) as the BR Code manual has it: its
    fields in their lengths, Pix's id and this key, no amount (the payer picks
    it), real in Brazil, and the CRC over everything before it."""
    if not code.isascii():
        return ["the Pix code has a character that is not ASCII"]
    try:
        fields = emv(code)
    except Fail as e:
        return ["the Pix code: %s" % e]
    got = dict(fields)
    problems = []
    if fields[0] != ("00", "01"):
        problems.append("the Pix code does not start with 000201")
    if fields[-1][0] != "63" or len(fields[-1][1]) != 4 or fields[-1][1] != "%04X" % crc16(code[:-4]):
        problems.append("the Pix code's CRC (field 63) is not %04X" % crc16(code[:-4]))
    try:
        account = dict(emv(got.get("26", "")))
    except Fail:
        account = {}
    if account.get("00", "").lower() != "br.gov.bcb.pix" or account.get("01") != key:
        problems.append("the Pix code's field 26 is not br.gov.bcb.pix with the key the page shows")
    for tag, want in (("52", "0000"), ("53", "986"), ("58", "BR")):
        if got.get(tag) != want:
            problems.append("the Pix code's field %s is not %s" % (tag, want))
    if "54" in got:
        problems.append("the Pix code has an amount (field 54); the payer chooses it")
    if not 1 <= len(got.get("59", "")) <= 25 or not 1 <= len(got.get("60", "")) <= 15:
        problems.append("the Pix code's name (59) must be 1-25 characters and its city (60) 1-15")
    return problems


def qr_text(svg):
    """What zbarimg reads from a QR code drawn as qr-svg draws it (a white
    square, one path of row runs "M{x} {y}h{w}v1h-{w}z"), 8 pixels a module;
    None without zbarimg."""
    if not shutil.which("zbarimg"):
        return None
    side = re.search(r'viewBox="0 0 (\d+) \1"', svg)
    path = re.search(r'<path[^>]* d="([^"]*)"', svg)
    if not side or not path:
        raise Fail("not a QR code drawn in row runs")
    side = int(side.group(1))
    runs = re.findall(r"M(\d+) (\d+)h(\d+)v1h-\3z", path.group(1))
    if "".join("M%s %sh%sv1h-%sz" % r for r in ((x, y, w, w) for x, y, w in runs)) != path.group(1):
        raise Fail("not a QR code drawn in row runs")
    dark = [bytearray(b"\xff" * side) for _ in range(side)]
    for x, y, w in runs:
        dark[int(y)][int(x):int(x) + int(w)] = b"\0" * int(w)
    with tempfile.TemporaryDirectory() as tmp:
        pgm = Path(tmp) / "qr.pgm"
        pgm.write_bytes(b"P5\n%d %d\n255\n" % (side * 8, side * 8)
                        + b"".join(bytes(b for b in row for _ in range(8)) * 8 for row in dark))
        read = subprocess.run(["zbarimg", "-q", "--raw", str(pgm)], capture_output=True, text=True)
    return read.stdout.rstrip("\n")


def tip_problems(out):
    """The tip page's currencies: a choice of USD, EUR and BRL, each with its
    part of the card; a Stripe Payment Link each for USD and EUR, and not the
    same one; Pix by its key and, once the page has one, a static Pix code and
    its QR code, read back by zbarimg where installed; and the note that a
    tip is not a donation."""
    rel = "tip/index.html"
    text = (out / rel).read_text(encoding="utf-8")
    problems = []
    for cur in ("usd", "eur", "brl"):
        if len(re.findall(r'<input type="radio" name="currency" value="%s"' % cur, text)) != 1:
            problems.append("%s: no one choice for %s" % (rel, cur.upper()))
        if not re.search(r'<div class="tip-pay[^"]*" data-currency="%s">' % cur, text):
            problems.append("%s: no part of the card for %s" % (rel, cur.upper()))
    links = {}
    for cur in ("usd", "eur"):
        part = re.search(r'<div class="tip-pay" data-currency="%s">(.*?)</div>' % cur, text, re.S)
        href = part and re.search(r'class="tip-checkout" href="([^"]+)"', part.group(1))
        links[cur] = href.group(1) if href else ""
        if "TODO" in links[cur]:
            problems.append("%s: the %s Payment Link is still a placeholder (%s)" % (rel, cur.upper(), links[cur]))
        elif not re.fullmatch(r"https://buy\.stripe\.com/[A-Za-z0-9]+", links[cur]):
            problems.append("%s: the %s checkout is not a Stripe Payment Link (%s)"
                            % (rel, cur.upper(), links[cur] or "none"))
    if links["usd"] and links["usd"] == links["eur"]:
        problems.append("%s: USD and EUR use the same Payment Link" % rel)
    key = re.search(r'<div class="tip-pix-key">.*?<code>([^<]*)</code>', text, re.S)
    key = key.group(1) if key else ""
    if not re.fullmatch(r"[0-9a-f]{8}-[0-9a-f]{4}-4[0-9a-f]{3}-[89ab][0-9a-f]{3}-[0-9a-f]{12}", key):
        problems.append("%s: the Pix key shown is not a random key (%s)" % (rel, key or "none"))
    copies = re.findall(r'class="[^"]*\btip-pix-copy\b[^"]*"[^>]*data-copy="([^"]*)"', text)
    if key not in copies:
        problems.append("%s: no button copies the Pix key shown" % rel)
    codes = [html.unescape(c) for c in copies if c != key]
    qr = re.findall(r'<img class="tip-pix-qr" src="(/tip/[\w.-]+\.svg)"', text)
    if any("TODO" in c for c in codes):
        problems.append("%s: the Pix code (and its QR code) is still a placeholder" % rel)
    elif len(codes) > 1 or len(qr) > 1 or bool(codes) != bool(qr):
        problems.append("%s: one Pix code needs one QR code, and the other way round" % rel)
    elif codes:
        problems += ["%s: %s" % (rel, p) for p in pix_problems(codes[0], key)]
        try:
            read = qr_text((out / qr[0].lstrip("/")).read_text(encoding="utf-8"))
        except (OSError, Fail) as e:
            problems.append("%s: %s: %s" % (rel, qr[0], e))
        else:
            if read is None:
                print("check-blog: note: no zbarimg here, the Pix QR code is not read back", file=sys.stderr)
            elif read != codes[0]:
                problems.append("%s: %s reads as %r, not the Pix code" % (rel, qr[0], read))
    if "This is a tip, not a charitable donation." not in text:
        problems.append("%s: the note that a tip is not a charitable donation is gone" % rel)
    return problems


def run_check():
    posts = load_posts()
    with tempfile.TemporaryDirectory() as tmp:
        out = Path(tmp) / "site"
        subprocess.run(["sh", str(ROOT / "mk" / "site.sh"), str(out)], check=True, stdout=subprocess.DEVNULL)
        # The home page's languages: every text of the page in each (mk/site_i18n.py)
        spec = importlib.util.spec_from_file_location("site_i18n", ROOT / "mk" / "site_i18n.py")
        site_i18n = importlib.util.module_from_spec(spec)
        spec.loader.exec_module(site_i18n)
        problems = check(out, posts) + tip_problems(out) + site_i18n.check(out)
    for p in problems:
        print("check-blog: " + p, file=sys.stderr)
    if problems:
        return 1
    print("check-blog: %d posts, their index, feed, sitemap, llms.txt lines and llms-full.txt text, "
          "every link reaching a page, the tip page's currencies, the home page in each language" % len(posts))
    return 0


def main():
    ap = argparse.ArgumentParser(description=__doc__.split("\n\n")[0])
    ap.add_argument("--out", type=Path, help="the site being built (mk/site.sh's OUT)")
    ap.add_argument("--home-lastmod", default=date.today().isoformat(), help="the landing page's lastmod")
    ap.add_argument("--check", action="store_true", help="build in a scratch folder and check it")
    args = ap.parse_args()
    try:
        if args.check:
            return run_check()
        if not args.out:
            ap.error("--out or --check")
        posts = build(args.out, args.home_lastmod)
        print("blog: %d posts" % len(posts))
        return 0
    except Fail as e:
        print("blog: %s" % e, file=sys.stderr)
        return 1


if __name__ == "__main__":
    sys.exit(main())
