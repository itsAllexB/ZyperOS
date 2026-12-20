#!/usr/bin/env python3
"""How many members picked each answer in onboarding: each handheld role and
each hidden "from: ..." role (How did you find ZyperOS?). Read only: it
changes nothing on the server.

    python3 members.py

Reads the bot token from ~/.config/zyperos/discord-bot.token (never printed).
Listing the members needs the bot's Server Members Intent, on the bot's page
in Discord's Developer Portal.
"""
import json, os, sys, time, urllib.error, urllib.request

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)
from setup import HANDHELDS, SOURCES, SOURCE_ROLE, TOKEN  # noqa: E402  the roles, as setup.py makes them

API = "https://discord.com/api/v10"


def get(path):
    for _ in range(6):
        req = urllib.request.Request(API + path, headers={
            "Authorization": "Bot " + TOKEN, "User-Agent": "DiscordBot (https://zyperos.com, 1.0)"})
        try:
            with urllib.request.urlopen(req, timeout=30) as r:
                return json.loads(r.read())
        except urllib.error.HTTPError as e:
            msg = e.read().decode(errors="replace")
            if e.code == 429:
                time.sleep(json.loads(msg).get("retry_after", 2) + 0.2)
                continue
            if "/members" in path and e.code == 403:
                raise SystemExit("Discord refused the member list: turn on the bot's Server Members Intent "
                                 "(Developer Portal > the application > Bot)")
            raise SystemExit(f"GET {path}: HTTP {e.code} {msg[:300]}")
    raise SystemExit(f"GET {path}: rate limited too long")


def main():
    guilds = get("/users/@me/guilds")
    if len(guilds) != 1:
        raise SystemExit(f"the bot is in {len(guilds)} servers, expected 1")
    gid = guilds[0]["id"]
    roles = {r["name"]: r["id"] for r in get(f"/guilds/{gid}/roles")}

    members, after = [], "0"
    while True:
        page = get(f"/guilds/{gid}/members?limit=1000&after={after}")
        members += page
        if len(page) < 1000:
            break
        after = page[-1]["user"]["id"]
    people = [m for m in members if not m["user"].get("bot")]
    bots = len(members) - len(people)
    print(f"{len(people)} members ({bots} bot{'' if bots == 1 else 's'} not counted), "
          f"{time.strftime('%Y-%m-%d %H:%M UTC', time.gmtime())}")

    for title, names in (("Which handheld do you play on?", list(dict.fromkeys(r for _, r, _ in HANDHELDS))),
                         ("How did you find ZyperOS?", [SOURCE_ROLE.format(s) for s, _ in SOURCES])):
        print(f"\n{title}")
        ids = {roles[n] for n in names if n in roles}
        for n in names:
            count = sum(roles[n] in m["roles"] for m in people) if n in roles else None
            print(f"  {n:<34} {count if count is not None else 'no such role yet'}")
        print(f"  {'(none of these)':<34} {sum(not ids & set(m['roles']) for m in people)}")


if __name__ == "__main__":
    main()
