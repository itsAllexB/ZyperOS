#!/usr/bin/env python3
"""ZyperOS Discord server setup, safe to run again.

Reads the bot token from ~/.config/zyperos/discord-bot.token (never printed),
finds the bot's one server, and makes it match the PLAN below: server icon and
banner, Community mode, roles, categories, channels (text, announcement,
forums with tags, voice) in their order, their permissions, the welcome and
rules posts, onboarding questions that hand out roles, the welcome screen,
AutoMod rules, the bot's own name and pictures, and one permanent invite.
Anything already there is reused, and changed only where it differs from the
PLAN, never duplicated. Nothing is deleted but Discord's own empty default
categories.

    python3 setup.py            apply
    python3 setup.py --check    say what it would change, change nothing (it only reads)
"""
import base64, difflib, json, os, re, sys, time, urllib.error, urllib.request

HERE = os.path.dirname(os.path.abspath(__file__))
API = "https://discord.com/api/v10"
TOKEN = open(os.path.expanduser("~/.config/zyperos/discord-bot.token")).read().strip()
CHECK = "--check" in sys.argv

# Channel types and permission bits (Discord API v10)
TEXT, VOICE, CATEGORY, NEWS, STAGE, FORUM = 0, 2, 4, 5, 13, 15
HUB = 20  # #server-hub's type: Discord's API docs don't list it, so it is made in Discord's app only
VIEW, SEND, SEND_THREADS, CREATE_PUBLIC_THREADS, ADD_REACTIONS = 1 << 10, 1 << 11, 1 << 38, 1 << 35, 1 << 6

SITE, REPO = "https://zyperos.com", "https://github.com/tarikbc/ZyperOS"
GREY = 0x969998

# Onboarding's "Which handheld do you play on?": answer, its role, the channel of its test builds
HANDHELDS = [
    ("GKD Pixel 2", "GKD Pixel 2", "dev-gkd-pixel"),
    ("TrimUI Brick and Brick Pro", "TrimUI Brick", "dev-trimui-brick"),
    ("TrimUI Smart Pro", "TrimUI Smart Pro", "dev-trimui-smart-pro"),
    ("TrimUI Smart Pro S", "TrimUI Smart Pro S", "dev-trimui-smart-pro"),
    ("R36S and its variants", "R36S", "dev-r36-family"),
    ("RK3326 clones and BatleXP G350", "RK3326 clones", "dev-rk3326-clones"),
    ("Anbernic", "Anbernic", "dev-anbernic-rgxx"),
    ("Other", "Other handheld", None),
]
# Onboarding's "How did you find ZyperOS?": answer and emoji. Each answer gives
# a hidden role, "from: <answer>", only to count them (members.py, and Zyper's
# weekly note in #mod-log)
SOURCES = [
    ("YouTube", "📺"),
    ("Reddit", "👽"),
    ("Google or another search", "🔎"),
    ("A friend", "🤝"),
    ("Another Discord or forum", "💬"),
    ("Other", "✨"),
]
SOURCE_ROLE = "from: {}"

ROLES = [  # name, color, mentionable (by everyone; moderators can mention any role), permissions
    ("Developer", 0xBEF23C, True, None),
    ("Tester", 0x5BC0EB, True, None),
    ("Moderator", 0xE74C3C, False, 8864262206259159),
] + [(role, GREY, False, None) for role in dict.fromkeys(r for _, r, _ in HANDHELDS)] \
  + [(SOURCE_ROLE.format(s), 0, False, None) for s, _ in SOURCES]  # no color: they don't show
RENAMED_ROLES = {"Pixel 2 owner": "GKD Pixel 2"}  # old name -> new, members kept

# category -> [(name, type, topic, options)]; a topic of None is left as it is.
# options: ro (read-only), allow ({role: permissions} on top), tags (forum),
# react (forum's default reaction), staff (hidden), hand (made in Discord's app only)
PLAN = [
    (None, [
        ("server-hub", HUB, None, {"hand": True}),
    ]),
    ("Start here", [
        ("welcome", TEXT, "Start here: what ZyperOS is and where everything lives", {"ro": True}),
        ("rules", TEXT, "How we keep this a friendly place", {"ro": True}),
        ("announcements", NEWS, "News about ZyperOS", {"ro": True, "allow": {"Moderator": 8515634611092561}}),
        ("releases", NEWS, "Every new ZyperOS release, with its notes and downloads", {"ro": True}),
    ]),
    ("Community", [
        ("general", TEXT, "Talk about ZyperOS and your handhelds, and ask your questions", {}),
        ("what-are-you-playing", TEXT, "What are you playing this week, and on which handheld?", {}),
        ("show-your-setup", TEXT, "Screenshots, shelves, themes and your handheld setups", {}),
        ("share-your-pet", TEXT, "Photos and videos of your pets", {}),
        ("music-and-media", TEXT, "MP4, menu music, audiobooks and video clips on your handheld", {}),
        ("off-topic", TEXT, "Anything else, kindly", {}),
    ]),
    ("Device Discussion", [  # the handhelds themselves, by family
        ("discuss-gkd", TEXT, None, {}),
        ("discuss-trimui", TEXT, None, {}),
        ("discuss-r36s-variants", TEXT, None, {}),
        ("discuss-anbernic", TEXT, None, {}),
        ("discuss-other", TEXT, None, {}),
    ]),
    ("Development", [  # each family's test builds go in its channel
        ("dev-general", TEXT, "Building ZyperOS: code, the simulator, plastron and Diatom, and the GKD Pixel 2's test builds. " + REPO, {}),
        ("dev-gkd-pixel", TEXT, "A forum to discuss ZyperOS development on the GKD Pixel 2", {}),
        ("dev-trimui-brick", TEXT, "A forum to discuss ZyperOS development on the TrimUI Brick", {}),
        ("dev-trimui-smart-pro", TEXT, "A forum to discuss ZyperOS development on the TrimUI Smart Pro series", {}),
        ("dev-r36-family", TEXT, 'A forum to discuss ZyperOS development on the "original hardware" R36 device family', {}),
        ("dev-rk3326-clones", TEXT, 'A forum to discuss ZyperOS development on "clone" devices running the rk3326 SoC', {}),
        ("dev-anbernic-rgxx", TEXT, "A forum to discuss ZyperOS development on the Anbernic RG XX series of handhelds", {}),
    ]),
    ("Help", [
        ("technical-support", FORUM, None, {"tags": []}),
        # Closed: bugs and ideas live on the ZyperOS Board. The forums stay to read.
        ("bug-reports", FORUM, "Closed. Bugs and ideas now go on the ZyperOS Board: https://zyperos.com/board . Post there, vote, and follow yours to the release.",
         {"tags": ["Launcher", "Emulator", "Port", "File Transfer", "Update", "Fixed", "In progress"], "react": "👍", "ro": True}),
        ("ideas", FORUM, "Closed. Bugs and ideas now go on the ZyperOS Board: https://zyperos.com/board . Post there, vote, and follow yours to the release.",
         {"tags": ["Idea", "Planned", "Done", "In progress"], "react": "👍", "ro": True}),
    ]),
    ("Testing and QA", [
        ("test-reports", FORUM, None, {"tags": []}),
    ]),
    ("Hangout", [
        ("Hangout", VOICE, None, {}),
    ]),
    ("Staff", [
        ("mod-log", TEXT, "AutoMod alerts and moderator notes", {"staff": True}),
        ("discord-updates", TEXT, "Discord's own notes for Community servers", {"staff": True}),
    ]),
]

# <#{name}> is the channel's mention
WELCOME = """**Welcome to the ZyperOS community!**

ZyperOS is a free and open source OS for retro handhelds: TrimUI, GKD, the R36S family and its clones, and more on the way. It starts fast, puts you back in your game after you turn it off, and works the same way on every handheld. It's named after my dog Zyper, who you'll meet on the first start.

Get it: https://zyperos.com/
Code and releases: https://github.com/tarikbc/ZyperOS

**Where things are**
• <#{general}> for questions and everything ZyperOS
• <#{technical-support}> if something doesn't work the way you expect
• The ZyperOS Board, https://zyperos.com/board, for bugs and ideas: post, vote, and follow each one to its release
• <#{test-reports}> to tell how a test build went on your handheld
• <#{what-are-you-playing}>, <#{show-your-setup}>, <#{share-your-pet}>, <#{music-and-media}> and <#{off-topic}> to hang out, plus the Hangout voice channel
• Device Discussion: a channel for each family (GKD, TrimUI, R36S and its variants, Anbernic, others) to talk about the handhelds themselves
• Development: <#{dev-general}> if you'd like to help build or translate ZyperOS, and a channel for each family's test builds (GKD Pixel, TrimUI Brick, TrimUI Smart Pro, R36 family, RK3326 clones, Anbernic RG)

Pick your handheld and your roles in **Channels & Roles** at the top of the channel list. Have fun, and thanks for being here.
"""

RULES = """**Rules**

1. **Be kind.** Everyone here was new once. No harassment, slurs or personal attacks.
2. **No piracy.** ZyperOS ships no games and no BIOS. Don't post or ask for links to ROMs, BIOS files or anything you don't own.
3. **Post bugs and ideas on the ZyperOS Board** (https://zyperos.com/board), one each, so answers stay findable. It shows similar ones as you type: vote for yours if it is there.
4. **Say your handheld and ZyperOS version** (MENU > About ZyperOS) when you ask for help or report a bug.
5. **No spam or self-promotion.** Sharing your own ZyperOS mods, themes or ports is welcome.
6. **English is the common language,** and every language is welcome. ZyperOS speaks eight of them.
7. **Keep it safe for work.**

Breaking these can get your messages removed or you removed from the server. Questions about the rules go to the moderators.
"""

SERVER_DESCRIPTION = "The community for ZyperOS, the free and open source OS for retro handhelds. Help, bug reports, ideas and development."


def api(method, path, body=None, reason="ZyperOS setup"):
    if CHECK and method != "GET":
        raise SystemExit(f"--check only reads, but asked for {method} {path}")
    data = json.dumps(body).encode() if body is not None else None
    for _ in range(6):
        req = urllib.request.Request(API + path, data=data, method=method, headers={
            "Authorization": "Bot " + TOKEN, "Content-Type": "application/json",
            "User-Agent": "DiscordBot (https://zyperos.com, 1.0)", "X-Audit-Log-Reason": reason})
        try:
            with urllib.request.urlopen(req, timeout=30) as r:
                raw = r.read()
                return json.loads(raw) if raw else None
        except urllib.error.HTTPError as e:
            msg = e.read().decode(errors="replace")
            if e.code == 429:
                time.sleep(json.loads(msg).get("retry_after", 2) + 0.2)
                continue
            raise SystemExit(f"{method} {path}: HTTP {e.code} {msg[:500]}")
    raise SystemExit(f"{method} {path}: rate limited too long")


def change(what, method, path, body=None, details=()):
    print(("would " if CHECK else "") + what)
    for line in details:
        print("    " + line)
    if CHECK:
        return {"id": "0", "name": what}
    return api(method, path, body)


def image(name):
    with open(os.path.join(HERE, name), "rb") as f:
        return "data:image/png;base64," + base64.b64encode(f.read()).decode()


def main():
    guilds = api("GET", "/users/@me/guilds")
    if len(guilds) != 1:
        raise SystemExit(f"the bot is in {len(guilds)} servers, expected 1")
    gid = guilds[0]["id"]
    guild = api("GET", f"/guilds/{gid}")
    me = api("GET", "/users/@me")

    # The bot's own profile
    if me["username"] != "Zyper" or not me.get("avatar"):
        change("set the bot's name to Zyper, its icon and banner", "PATCH", "/users/@me",
               {"username": "Zyper", "avatar": image("zyperos-bot-icon.png"), "banner": image("zyperos-bot-banner.png")})

    # Roles
    roles = {r["name"]: r for r in api("GET", f"/guilds/{gid}/roles")}
    for old, new in RENAMED_ROLES.items():
        if old in roles and new not in roles:
            change(f"rename role {old} to {new}", "PATCH", f"/guilds/{gid}/roles/{roles[old]['id']}", {"name": new})
            roles[new] = dict(roles.pop(old), name=new)
    for name, color, mentionable, perms in ROLES:
        if name not in roles:
            # A role here grants nothing of its own unless it says so: @everyone's permissions apply
            looks = f"color #{color:06X}" if color else "no color"
            roles[name] = change(f"create role {name} ({looks}, not shown apart, "
                                 f"{'mentionable' if mentionable else 'not mentionable'})",
                                 "POST", f"/guilds/{gid}/roles",
                                 {"name": name, "color": color, "hoist": False, "mentionable": mentionable,
                                  "permissions": str(perms or 0)})
            continue
        r, upd = roles[name], {}
        if r["color"] != color:
            upd["color"] = color
        if r["mentionable"] != mentionable:
            upd["mentionable"] = mentionable
        if r["hoist"]:
            upd["hoist"] = False
        if perms is not None and int(r["permissions"]) != perms:
            upd["permissions"] = str(perms)
        if upd:
            change(f"update role {name} ({', '.join(upd)})", "PATCH", f"/guilds/{gid}/roles/{r['id']}", upd)
    everyone = gid  # @everyone's role id is the guild id

    # Categories and channels: forums need Community, which needs #rules
    # first, so a server without it gets two passes
    ids = sync_channels(gid, guild, everyone, roles)
    if "COMMUNITY" not in guild["features"]:
        enable_community(gid, guild, ids)
        guild = api("GET", f"/guilds/{gid}") if not CHECK else dict(guild, features=["COMMUNITY"])
        ids = sync_channels(gid, guild, everyone, roles)
    else:
        enable_community(gid, guild, ids)
    finish(gid, guild, ids, roles, me)


def enable_community(gid, guild, ids):
    want = {"description": SERVER_DESCRIPTION, "verification_level": 1, "explicit_content_filter": 2,
            "default_message_notifications": 1, "rules_channel_id": ids["rules"],
            "public_updates_channel_id": ids["discord-updates"], "system_channel_id": ids["general"],
            "system_channel_flags": 1 << 2 | 1 << 3}  # no boost or setup tips
    want = {k: v for k, v in want.items() if guild.get(k) != v}
    if not guild.get("icon"):
        want["icon"] = image("zyperos-bot-icon.png")
    if "COMMUNITY" not in guild["features"]:
        want["features"] = guild["features"] + ["COMMUNITY"]
    if want:
        change(f"set the server's {', '.join(want)}", "PATCH", f"/guilds/{gid}", want)


def overwrites(over):
    return sorted((o["id"], int(o["type"]), int(o["allow"]), int(o["deny"])) for o in over)


def sync_channels(gid, guild, everyone, roles):
    chans = api("GET", f"/guilds/{gid}/channels")
    community = "COMMUNITY" in guild["features"]
    ids, cats, known = {}, {}, set()
    for cat, items in PLAN:
        staff = any(o.get("staff") for _, _, _, o in items)
        cat_over = [{"id": everyone, "type": 0, "deny": str(VIEW), "allow": "0"}] if staff else []
        cid = None
        if cat:
            c = next((x for x in chans if x["type"] == CATEGORY and x["name"].lower() == cat.lower()), None)
            if not c:
                c = change(f"create category {cat}", "POST", f"/guilds/{gid}/channels",
                           {"name": cat, "type": CATEGORY, "permission_overwrites": cat_over})
            elif overwrites(c.get("permission_overwrites", [])) != overwrites(cat_over):
                change(f"update category {cat} (permissions)", "PATCH", f"/channels/{c['id']}",
                       {"permission_overwrites": cat_over})
            cid = cats[cat] = c["id"]
            known.add(cid)
        for name, typ, topic, opt in items:
            # Reuse a channel of the same name and type anywhere (Discord's default #general included)
            x = next((x for x in chans if x["name"].lower() == name.lower() and
                      (x["type"] == typ or (typ == NEWS and x["type"] == TEXT))), None)
            if x is None and typ == VOICE:
                x = next((x for x in chans if x["type"] == VOICE), None)
            if opt.get("hand"):
                if x is None:
                    print(f"note: #{name} is missing; Discord's API can't make it, so make it in Discord's app")
                else:
                    ids[name] = x["id"]
                    known.add(x["id"])
                continue
            over = list(cat_over)
            if opt.get("ro"):
                over.append({"id": everyone, "type": 0, "allow": "0",
                             "deny": str(SEND | SEND_THREADS | CREATE_PUBLIC_THREADS)})
            for role, allow in opt.get("allow", {}).items():
                over.append({"id": roles[role]["id"], "type": 0, "allow": str(allow), "deny": "0"})
            body = {"name": name, "type": typ, "parent_id": cid, "permission_overwrites": over}
            if topic:
                body["topic"] = topic
            if typ == FORUM:
                body["available_tags"] = [{"name": t, "moderated": t in ("Solved", "Fixed", "Planned", "Done")}
                                          for t in opt["tags"]]
                if opt.get("react"):
                    body["default_reaction_emoji"] = {"emoji_name": opt["react"]}
            if x is None and typ == FORUM and not community:
                continue  # after Community
            if x is None:
                if typ == NEWS and not community:
                    body["type"] = TEXT  # announcement channels need Community; made one below
                x = change(f"create #{name}", "POST", f"/guilds/{gid}/channels", body)
            else:
                upd = {}
                if x["name"] != name:
                    upd["name"] = name
                if x.get("parent_id") != cid:
                    upd["parent_id"] = cid
                if topic and (x.get("topic") or "") != topic:
                    upd["topic"] = topic
                if overwrites(x.get("permission_overwrites", [])) != overwrites(over):
                    upd["permission_overwrites"] = over
                if typ == FORUM:
                    have = {t["name"] for t in x.get("available_tags", [])}
                    new_tags = [t for t in body["available_tags"] if t["name"] not in have]
                    if new_tags:
                        upd["available_tags"] = x.get("available_tags", []) + new_tags
                    react = (x.get("default_reaction_emoji") or {}).get("emoji_name")
                    if opt.get("react") and react != opt["react"]:
                        upd["default_reaction_emoji"] = body["default_reaction_emoji"]
                if upd:
                    change(f"update #{name} ({', '.join(upd)})", "PATCH", f"/channels/{x['id']}", upd)
            ids[name] = x["id"]
            known.add(x["id"])
    if not community:
        return ids

    # Discord's empty default categories go; anything else not in the PLAN stays, and is named here
    for x in chans:
        if x["type"] == CATEGORY and x["name"] in ("Text Channels", "Voice Channels") and \
                not any(y.get("parent_id") == x["id"] for y in api("GET", f"/guilds/{gid}/channels")):
            change(f"delete the empty default category {x['name']}", "DELETE", f"/channels/{x['id']}")
        elif x["id"] not in known:
            what = f"category {x['name']}" if x["type"] == CATEGORY else f"#{x['name']}"
            print(f"note: {what} is on the server but not in the PLAN; left as it is")

    # Announcement channels, now that Community is on
    for x in api("GET", f"/guilds/{gid}/channels"):
        if x["name"] in ("announcements", "releases") and x["type"] == TEXT:
            change(f"make #{x['name']} an announcement channel", "PATCH", f"/channels/{x['id']}", {"type": NEWS})

    order(gid, cats, ids)
    return ids


def order(gid, cats, ids):
    """Categories and channels in the PLAN's order. Discord sorts categories
    by position, and in each category the text-like channels, then the voice
    ones, each by position."""
    pos = {x["id"]: (x["position"], int(x["id"])) for x in api("GET", f"/guilds/{gid}/channels")}
    voice = lambda typ: typ in (VOICE, STAGE)
    want_cats = [cats[c] for c, _ in PLAN if c and cats[c] in pos]
    want = [want_cats]
    for cat, items in PLAN:
        if cat:
            for v in (False, True):
                want.append([ids[n] for n, typ, _, o in items if voice(typ) == v and not o.get("hand")
                             and ids.get(n) in pos])
    if all(seq == sorted(seq, key=pos.get) for seq in want):
        return
    body, n_text, n_voice = [], 0, 0
    for k, c in enumerate(want_cats):
        body.append({"id": c, "position": k})
    for cat, items in PLAN:
        for n, typ, _, o in items:
            if cat and not o.get("hand") and ids.get(n) in pos:
                body.append({"id": ids[n], "position": n_voice if voice(typ) else n_text})
                n_voice, n_text = (n_voice + 1, n_text) if voice(typ) else (n_voice, n_text + 1)
    change("put the categories and channels in the PLAN's order", "PATCH", f"/guilds/{gid}/channels", body)


def finish(gid, guild, ids, roles, me):
    names = {v: k for k, v in ids.items()}
    shown = lambda text: re.sub(r"<#(\d+)>", lambda m: "#" + names.get(m.group(1), m.group(1)), text)

    # The welcome and rules posts, edited in place when they exist
    for chan, text in (("welcome", WELCOME), ("rules", RULES)):
        content = text.format(**ids).strip()
        body = {"content": content, "allowed_mentions": {"parse": []}}
        mine = [m for m in (api("GET", f"/channels/{ids[chan]}/messages?limit=20") if ids[chan] != "0" else [])
                if m["author"]["id"] == me["id"]]
        if not mine:
            change(f"post in #{chan}", "POST", f"/channels/{ids[chan]}/messages", body, shown(content).splitlines())
        elif mine[-1]["content"].strip() != content:
            diff = difflib.unified_diff(shown(mine[-1]["content"]).splitlines(), shown(content).splitlines(),
                                        "now", "new", n=0, lineterm="")
            change(f"edit the #{chan} post", "PATCH", f"/channels/{ids[chan]}/messages/{mine[-1]['id']}", body,
                   list(diff)[2:])

    # Onboarding: questions that hand out roles. Options are matched to the
    # ones on the server by their role, so a renamed answer keeps its id
    def opt(title, desc, emoji, role, chans_=()):
        return {"title": title, "description": desc, "emoji_name": emoji, "roles": [role], "channels": list(chans_)}
    prompts = [{
        "type": 0, "title": "Which handheld do you play on?", "single_select": False,
        "required": False, "in_onboarding": True,
        "options": [  # each with its channel, where its test builds are
            opt(title, f"Its test builds are in #{dev}" if dev else "Tell us which one in #discuss-other",
                "🎮", role, (dev,) if dev else ())
            for title, role, dev in HANDHELDS]}, {
        "type": 0, "title": "What brings you to ZyperOS?", "single_select": False,
        "required": False, "in_onboarding": True,
        "options": [
            opt("I'd like to test new builds", "Try things early and report what breaks", "🧪", "Tester"),
            opt("I write code", "Help build ZyperOS", "🛠️", "Developer", ("dev-general",)),
        ]}, {
        # One answer, and optional: nobody has to answer it to get in
        "type": 0, "title": "How did you find ZyperOS?", "single_select": True,
        "required": False, "in_onboarding": True,
        "options": [opt(s, None, emoji, SOURCE_ROLE.format(s)) for s, emoji in SOURCES]}]
    defaults = ["welcome", "rules", "announcements", "releases", "general", "what-are-you-playing",
                "show-your-setup", "share-your-pet", "music-and-media", "off-topic"]

    cur = api("GET", f"/guilds/{gid}/onboarding")
    role_name = {r["id"]: n for n, r in roles.items()}
    old = {p_["title"]: p_ for p_ in cur.get("prompts", [])}
    lines = []
    if not cur.get("enabled") or cur.get("mode") != 0:
        lines.append("turn onboarding on (default mode)")
    if sorted(cur.get("default_channel_ids", [])) != sorted(ids[c] for c in defaults):
        lines.append("default channels: " + ", ".join(sorted("#" + names.get(c, c) for c in cur.get("default_channel_ids", [])))
                     + " -> " + ", ".join(sorted("#" + c for c in defaults)))
    if [p_["title"] for p_ in cur.get("prompts", [])] != [p_["title"] for p_ in prompts]:
        lines.append("questions: " + " | ".join(p_["title"] for p_ in cur.get("prompts", []))
                     + " -> " + " | ".join(p_["title"] for p_ in prompts))
    fields = ("title", "description", "emoji_name", "roles", "channels")
    show = lambda o: f"{o['title']} [{o['emoji_name'] or 'no emoji'}] ({o['description'] or 'no description'}) " \
                     f"-> role {', '.join(o['roles'])}" + "".join(", #" + c for c in o["channels"])
    for pr in prompts:
        have = old.get(pr["title"])
        if not have:
            lines.append(f"new question: {pr['title']} ({'one answer' if pr['single_select'] else 'any answers'}, "
                         f"{'required' if pr['required'] else 'optional'})")
            lines += ["  + " + show(o) for o in pr["options"]]
            continue
        for k in ("single_select", "required", "in_onboarding"):
            if have[k] != pr[k]:
                lines.append(f"{pr['title']}: {k} {have[k]} -> {pr[k]}")
        ho = [{"id": o["id"], "title": o["title"], "description": o.get("description") or None,
               "emoji_name": (o.get("emoji") or {}).get("name") or o.get("emoji_name"),
               "roles": [role_name.get(r, r) for r in o["role_ids"]],
               "channels": [names.get(c, c) for c in o["channel_ids"]]} for o in have["options"]]
        sub, used = [], set()
        for o in pr["options"]:
            h = next((h for h in ho if h["id"] not in used and h["roles"] == o["roles"]), None) or \
                next((h for h in ho if h["id"] not in used and h["title"] == o["title"]), None)
            if not h:
                sub.append("  + " + show(o))
                continue
            used.add(h["id"])
            o["id"] = h["id"]
            text = lambda k, v: (", ".join(("#" if k == "channels" else "") + x for x in v) if isinstance(v, list)
                                 else v) or "none"
            diff = [f"{k} {text(k, h[k])} -> {text(k, o[k])}" for k in fields if h[k] != o[k]]
            if diff:
                sub.append(f"  ~ {h['title']}: " + "; ".join(diff))
        sub += ["  - " + show(h) for h in ho if h["id"] not in used]
        if [h["id"] for h in ho if h["id"] in used] != [o["id"] for o in pr["options"] if "id" in o]:
            sub.append("  answers in a new order: " + " | ".join(o["title"] for o in pr["options"]))
        if sub:
            lines += [f"question: {pr['title']}"] + sub
    if lines:
        # Discord wants an id on each question and answer: the ones it has, or
        # new snowflake-shaped ones (time << 22, as Discord's own are)
        base = (int(time.time() * 1000) - 1420070400000) << 22
        for i, pr in enumerate(prompts):
            pr["id"] = old[pr["title"]]["id"] if pr["title"] in old else str(base + i * 100)
            for k, o in enumerate(pr["options"]):
                o.setdefault("id", str(base + i * 100 + k + 1))
                o["role_ids"] = [roles[r]["id"] for r in o.pop("roles")]
                o["channel_ids"] = [ids[c] for c in o.pop("channels")]
        change("set up onboarding", "PUT", f"/guilds/{gid}/onboarding", {
            "enabled": True, "mode": 0, "default_channel_ids": [ids[c] for c in defaults], "prompts": prompts}, lines)

    # The welcome screen people see before they join
    screen = {
        "enabled": True, "description": "The community for ZyperOS, the OS for retro handhelds.",
        "welcome_channels": [
            {"channel_id": ids["welcome"], "description": "Start here", "emoji_name": "👋"},
            {"channel_id": ids["general"], "description": "Ask a question", "emoji_name": "🙋"},
            {"channel_id": ids["show-your-setup"], "description": "Show your setup", "emoji_name": "📸"},
            {"channel_id": ids["releases"], "description": "New releases", "emoji_name": "🚀"},
        ]}
    have = api("GET", f"/guilds/{gid}/welcome-screen")
    if "WELCOME_SCREEN_ENABLED" not in guild["features"] or have.get("description") != screen["description"] or \
            [(w["channel_id"], w["description"], w["emoji_name"]) for w in have.get("welcome_channels", [])] != \
            [(w["channel_id"], w["description"], w["emoji_name"]) for w in screen["welcome_channels"]]:
        change("set up the welcome screen", "PATCH", f"/guilds/{gid}/welcome-screen", screen)

    # AutoMod
    rules_now = {r["name"]: r for r in api("GET", f"/guilds/{gid}/auto-moderation/rules")}
    alert = {"type": 2, "metadata": {"channel_id": ids["mod-log"]}}
    automod = [
        {"name": "Spam", "event_type": 1, "trigger_type": 3, "actions": [{"type": 1}, alert]},
        {"name": "Mention spam", "event_type": 1, "trigger_type": 5,
         "trigger_metadata": {"mention_total_limit": 5, "mention_raid_protection_enabled": True},
         "actions": [{"type": 1}, alert]},
        {"name": "Slurs", "event_type": 1, "trigger_type": 4, "trigger_metadata": {"presets": [3]},
         "actions": [{"type": 1}, alert]},
        {"name": "Other servers' invites", "event_type": 1, "trigger_type": 1,
         "trigger_metadata": {"regex_patterns": [r"(discord\.gg|discord(app)?\.com/invite)/[a-z0-9-]+"]},
         "actions": [{"type": 1}, alert]},
    ]
    acts = lambda a: [(x["type"], x.get("metadata") or {}) for x in a]
    for r in automod:
        r["enabled"] = True
        # No role is exempt: onboarding hands every role to whoever picks it
        r["exempt_roles"] = []
        h = rules_now.get(r["name"])
        if h is None:
            change(f"add AutoMod rule {r['name']}", "POST", f"/guilds/{gid}/auto-moderation/rules", r)
        elif not h["enabled"] or h["exempt_roles"] or acts(h["actions"]) != acts(r["actions"]) or \
                any(h["trigger_metadata"].get(k) != v for k, v in r.get("trigger_metadata", {}).items()):
            change(f"update AutoMod rule {r['name']}", "PATCH",
                   f"/guilds/{gid}/auto-moderation/rules/{h['id']}",
                   {k: v for k, v in r.items() if k not in ("event_type", "trigger_type")})

    # One permanent invite, reused
    inv = [i for i in api("GET", f"/guilds/{gid}/invites")
           if i.get("max_age") == 0 and i.get("channel", {}).get("id") == ids["welcome"]]
    if not inv:
        inv = [change("create the permanent invite", "POST", f"/channels/{ids['welcome']}/invites",
                      {"max_age": 0, "max_uses": 0, "unique": False})]
    if not CHECK:
        print("invite: https://discord.gg/" + inv[0]["code"])


if __name__ == "__main__":
    main()
