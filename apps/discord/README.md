# The ZyperOS Discord

Everything that builds and runs [the ZyperOS Discord](https://discord.gg/Ust8sE22Tm), so it can be changed in code and run again, never clicked together by hand.

| | |
|---|---|
| `setup.py` | The server itself: icon and description, Community mode, roles, categories and channels in their order (the support and test-reports forums with their tags, the bug-reports and ideas forums closed to new posts (bugs and ideas go on the ZyperOS Board), a discussion channel and a test channel for each handheld family), the welcome and rules posts, onboarding (each player's handheld, what brings them, and how they found ZyperOS, each answer with its role), the welcome screen, AutoMod, the bot's name and pictures, and one permanent invite. Safe to run again: what exists is reused, and changed only where it differs. It deletes nothing but Discord's empty default categories. `--check` only reads, and says each change it would make (the welcome post and onboarding as a diff). |
| `members.py` | How many members hold each handheld role and each hidden "from: ..." role (the answers to "How did you find ZyperOS?"). Read only. |
| `register.py` | Zyper's slash commands on the server, and Discord pointed at the Worker. |
| `worker/` | Zyper, a Cloudflare Worker. Discord sends each slash command to it, signed; it answers, and every Monday opens the week's "What are you playing?" thread and posts the onboarding answers in #mod-log. |

## Zyper's commands

`/install`, `/bios`, `/wifi`, `/transfer`, `/portmaster`, `/update`, `/controls` and `/links` answer the common questions, each with a link to the README or guide section that says it in full (`worker/src/answers.js`: keep them in step with them). `/version` gives the newest release from GitHub. `/bug` and `/idea` open a short form (a title, the details, the handheld) that goes straight to the ZyperOS Board's review (https://zyperos.com/board), in the person's name, through the `BOARD` service binding to the Board Worker's `DiscordPosts` entrypoint; deploy the Board first, then the bot, and run `register.py` once for `/idea`.

## Running it

The scripts read the bot's token from `~/.config/zyperos/discord-bot.token` (mode 0600) and never print it; it never goes in this repository. Listing the members (`members.py` and the weekly note) needs the bot's Server Members Intent, on the bot's page in Discord's Developer Portal.

A channel, role or forum tag made by hand in Discord goes into `setup.py` too, the way it is, so the next run keeps it; `--check` names anything on the server that isn't there. `#server-hub` is made in Discord's app only: its channel type isn't in Discord's API docs.

```sh
python3 apps/discord/setup.py --check     # what would change
python3 apps/discord/setup.py             # make the server match
python3 apps/discord/members.py           # who picked which answer in onboarding
cd apps/discord/worker
npx wrangler deploy                  # Zyper itself
npx wrangler secret put DISCORD_TOKEN < ~/.config/zyperos/discord-bot.token
cd ..
python3 register.py https://zyper-bot.tarikcaramanico.workers.dev
```

Each new release goes into #releases with its notes: `tools/release.sh --publish` ends by waiting for GitHub to publish the release, then `tools/discord-release.py` posts the notes as Zyper (the first paragraph, What's new, Updating and Good to know; Install and Thanks stay on GitHub behind the link) and publishes the post to the servers that follow the channel. `tools/discord-release.py v<version>` posts them by hand, once; `--show` prints the post. GitHub's own webhook is gone: it posted only the title and a link. Pull requests and issues are left out on purpose, to keep the server quiet.
