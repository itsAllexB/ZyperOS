# Apps

Apps and games made for ZyperOS, published by the people who make them, and
installed on the handheld from one catalog: the way the Flipper Zero has its
`.fap` apps. It began as a pack format for Godot games.

**This is the contract, written before the code.** Nothing here is in a
release yet. Every part is planned, and a part stops being planned in the
change that builds it, which edits this file in the same commit. Where a
choice is still open, it says so.

What is decided (my picks in the app store labs, 2026-12-11 and 2026-12-22):

- An app is one `.zyper` file. Installed apps live in the card's `Apps`
  folder and show on an Apps shelf.
- The store is a list. Each app lists what it asks for, and asks once.
- One official catalog. No money in it.
- Apps are open source, and the catalog builds each one from its source.
- People submit with a pull request; each app gets an item on the
  [ZyperOS Board](https://zyperos.com/board).
- Every app runs in a box. A machine reviews and publishes; a maintainer
  decides only what it flags, on the Board.
- The Ports shelf and PortMaster stay as they are. Apps imports no port.

The screens are in [DESIGN.md](../design/DESIGN.md) 11.88 to 11.91.

## The pack

A `.zyper` file is one squashfs image, compressed with xz, mounted read only
and never unpacked: it installs at once, takes its room once, and the app
cannot change it. Every ZyperOS image already mounts squashfs through a loop
device for PortMaster's runtimes.

```
block-drop-32.zyper           one squashfs file
├── zyper.manifest            text, one key a line
├── icon.png                  the shelf's icon
├── shots/1.png ... 5.png     pictures of it, 4:3
├── bin/aarch64/block-drop    the program
├── lib/aarch64/              libraries its API level does not give
├── data/                     its read-only files
├── i18n/es.txt ...           its own words, one file a language
├── LICENSE, licenses/        one file for each part it carries
└── game.pck                  a Godot game, in place of bin/
```

| Rule | |
|---|---|
| CPU | aarch64 with the system's glibc. `bin/<arch>/` leaves room for another. |
| Size | 100 MB a pack, a shared runtime apart. More only by a maintainer's yes. |
| Icon | Pixel art on a flat plate: a square PNG that is a whole-number scale of a 16, 24, 32, 48 or 64 grid, at most 32 colors, its four corners one color (the plate), no words. ZyperOS rounds the corners. |
| Pictures | One to five, 4:3, at 640 x 480 or 1024 x 768, taken from the app itself. |
| Paths | An app reads and writes only the folders the SDK names (`zy_dir`). A pack that names another path is refused. |
| Signature | None in the pack. The catalog signs the list, and the list holds each pack's size and SHA-256, so the same bytes check out from any mirror. |

### zyper.manifest

Text, one key a line, as System Update's lists are (docs/updates.md): the
handheld needs no JSON or YAML parser. The handheld reads past a key it does
not know, so an older ZyperOS reads a newer pack; the catalog's robot and
`zypack-check FILE` refuse one, since a misspelled `asks` would be lost in
silence. One space after the key, no empty line, 255 bytes a line and 8192 a
file at most, LF or CRLF.

Every manifest has `id`, `name`, `by`, `kind`, `what`, `line`, `version`,
`build`, `api`, `runtime`, `license` and `source`, each once; `exec` with
`runtime native` and never with another. `asks`, `folder`, `memory`,
`control` and `needs` are there when the app needs them.

```
zyper-pack 1
id block-drop
name Block Drop
by kaori
kind games
what Puzzle game
line Falling blocks, forty lines, one more try.
version 3.2.0
build 32
api 1
runtime native
exec bin/aarch64/block-drop
license GPL-3.0-or-later
source https://git.example.org/kaori/block-drop
asks rumble When a line clears
asks lights They count your lines
memory 192
control a Rotate
control b Drop
```

The pack, its names and its addresses in this file are made up.

| Key | What it is |
|---|---|
| `zyper-pack` | The format, first line. A change an old reader must not read past changes this number. |
| `id` | Lower case letters, digits and dashes, 3 to 32, the first a letter. Unique in the catalog and never given to another app. Its folder's name on the card. |
| `name` | As the shelf shows it, 24 characters at most. |
| `by` | Who made it, as the store shows it. |
| `kind` | `games`, `apps` or `tools`: its tab in the store. |
| `what` | Two or three words for what it is ("Puzzle game"). |
| `line` | One sentence, 60 characters at most, for the store's list. |
| `version` | For people. |
| `build` | A whole number that only grows. The handheld compares builds, never versions. |
| `api` | The lowest API level it needs (below). |
| `runtime` | `native`, or a shared runtime's name (`godot-4`). |
| `exec` | The program, inside the pack. Not for a runtime's games. |
| `license` | An SPDX name of an open license; its text is `LICENSE`. |
| `source` | The public repository it is built from. |
| `asks` | One line for each thing it asks for beyond its own folder: `rumble`, `lights` or `internet`, then the maker's reason in 60 characters at most, which the handheld shows. A card folder is asked for by `folder`, not here. |
| `folder` | One folder at the top of the card that is the player's and that the app uses (`Books`). See Card folders. |
| `memory` | The most memory it means to use, in MB, 1 to 4096. With none the robot's start check holds it to 256. |
| `control` | A button and what it does, for the in-game menu's All Controls. The buttons: `a b x y l1 r1 l2 r2 l3 r3 start select up down left right dpad lstick rstick`. |
| `needs` | Hardware it cannot work without (`stick`). The store hides it on a handheld that lacks it. |

Its words for the store's page (the longer text, what is new in this
version) are `about.txt` and `news.txt` beside the manifest, plain text, and
each language's beside its `i18n` file.

## What an app can use

The SDK is one C header, `zyper.h`, and one system library, `libzyper`,
beside the SDL2 every ZyperOS image ships. It is under the MIT license, so a
maker picks any open license for the app. The first level is for C and C++;
Godot games come through a shared runtime and a plugin, once a Godot 4 game
has been measured on these handhelds.

An app asks what the handheld has, never which handheld it is: there is no
device name to test, which is the launcher's own rule for device code
(docs/porting.md) made true by the API.

| Area | Level 1 | Asks for |
|---|---|---|
| Buttons | The buttons as the profile maps them, and as printed. MENU, the volume keys, brightness and POWER never reach an app. | nothing |
| Sticks | With the player's calibration; `zy_has` says whether there are any. | nothing |
| Screen | The canvas, 768 units high and as wide as the panel's shape makes it (4:3, 16:9, 1:1), already turned for a panel mounted turned. | nothing |
| Glyphs and look | Each button's glyph as this handheld prints it, the tokens, Lexend, the theme and the language, the question with two answers, the key legend. | nothing |
| Sound | A stream into the system's mix, through the same equalizer as ports. The volume stays the system's. | nothing |
| Its folder | Its saves and settings; a write is whole or not at all. | nothing |
| Life | Pause (MENU, the lock), resume, quit: it gets a moment to save. | nothing |
| Battery, keep awake | The level and the charger; holding Auto Off for a timer or a video. | nothing |
| Rumble | The motor, at MENU > Sound > Rumble's level. Nothing where there is none. | `rumble` |
| Side lights | The parts this handheld has. A battery warning always wins. | `lights` |
| Internet | Sockets and libcurl with the system's CA file; the Turn On Wi-Fi question. | `internet` |
| A card folder | The one folder its manifest names, and a folder picker the system draws. | `folder` |

Later levels: USB devices, achievements, the Link Cable's link.

### API levels

One whole number. A level only adds: `libzyper.so.1` keeps every function it
ever had, and a check compares its exported names with a list in the
repository and fails on one removed or changed. A pack says the lowest level
it needs; a handheld runs every pack at or under its own, and the store hides
the rest. A level changes only when the SDK grows, not with each release.

## The box

Every app, one from the store or one pushed over the cable, starts through
`zyrun`, which builds the box and then becomes the app. The box needs no
second user, so an app can write its own folder on a card that only root
writes, and open the graphics driver as ports do.

| | What an app has | What holds it |
|---|---|---|
| Files | Its pack read only, its own folder, its card folder if it names one, the system's libraries read only, and the device nodes for the screen, sound and buttons. No Roms, no Saves, no settings, no accounts, no other app. | A mount namespace of its own, as a port's root is (tools/portroot.c); nothing else is in it. |
| The system's own files | `/sys` read only: Mesa finds the graphics driver through it, and an app with none gets no picture ("EGL not initialized"). A `/proc` of its own processes alone, with no kernel settings in it. | The read-only flag on that mount; `subset=pid` and `hidepid=4` on `/proc` (Linux 5.8 on; an older kernel gets the whole `/proc`, read only). |
| Devices | The nodes for the screen, the sound and the pad, opened as ever; none made, renamed or removed. | Each bound read only: a node on a read-only mount still opens for writing. |
| Rights | Root's user number with every capability dropped, for good. It cannot mount, load a module, set the clock or change another process. | The capability sets, the bounding set and no_new_privs. |
| System calls | No network unless it has `internet`. No signal to another process, by `kill` or by making it a file's owner; no other process's limits, CPUs or priority; no new namespace, by `unshare` or by `clone`; no ptrace, mount, bpf, reboot or module call; nothing typed into a terminal. | A seccomp filter, set before the app starts. |
| Open files | The three standard ones. | Every other one closed before the box is built. |
| Memory | It goes first when memory runs out, before the launcher. | Its out-of-memory score. |
| The system's keys | MENU, the volume keys and POWER are read outside the box, as over a port (tools/portkeys.c); MENU+START held still goes home. | They never enter the box. |

An app is one process with threads. A thread starts through `clone` (the
filter answers `clone3` with "not there", and the C library falls back),
and a thread's priority or CPUs set by its own id are refused, which SDL
takes as a no. A child an app forks cannot signal itself, since the filter
knows one process id. Not held yet: System V and POSIX message queues and
shared memory are the system's own, which ALSA's mix needs.

Later, with no change to any app: process, IPC and network namespaces,
memory limits, Landlock.

Tried on a Pixel 2 and an R36S with a first cut of the box (2026-12-22),
started from the Ports shelf as a port is: a program in it drew with
OpenGL ES 2 on Panfrost, played sound, read the pad and saved 1 MB to its
folder on the card; MENU stopped it under the in-game menu and Continue let
it go on; and 25 ways out (the games, the settings, the card's device, a
socket, a signal to init, ptrace, mount, a device node, the clock, the
backlight, the kernel's settings) were each refused. Not tried yet: a
TrimUI handheld's driver, and the 4.9 kernel.

The filter is on in the kernels of the Pixel 2, the R36S family, the G350,
the RG35XX SP and the Smart Pro S. The Brick's, the Brick Pro's and the Smart
Pro's 4.9 kernel needs it turned on. An image with no box has no Apps shelf:
a system's part, said by its "has" line, never a handheld's name.

## On the card

| Place | What is there |
|---|---|
| `Apps/<id>/app.zyper` | The pack. |
| `Apps/<id>/data/` | Its own folder: saves and settings. Remove App takes it. |
| `Apps/<id>/cache/` | What it can make again. Storage may empty it. |
| `Apps/<id>/log.txt` | Its output, carried by Download logs. |
| `Apps/.partial/` | A download not checked yet. Never started from. |
| `Apps/.runtimes/` | Shared runtimes, each downloaded once. |
| `Apps/.store/` | The last good list, and the icons and pictures it has shown. |
| `<Folder>/` | A card folder an app names (below). |

### Card folders

An app whose files are the player's own, a book reader's books, names one
folder in its manifest: `folder Books`. Install makes it at the top of the
card. File Transfer and USB show it beside Music and Audiobooks. Remove App
leaves it, since what is in it is the player's. The app opens on it and says
where to put files when it is empty; nothing is asked at the first start. For
files kept somewhere else, the app has the system's folder picker.

A folder's name is plain words in Title Case: letters, digits and single
spaces, 32 at most. The system's own folders are never an app's, in any case
of their letters, since the card holds "books" and "Books" to be one folder:
Roms, Saves, Bios, Music, Audiobooks, Videos, Menu Music, Save States, Apps,
ZyperOS, Cheats, Collections, Screenshots, Emulators, Licenses, Borders,
Overlays, Developer, Windows's System Volume Information, the names Windows
keeps for devices (CON, NUL, COM1 and their like), and every dot folder. Two
apps may name the same folder.

## The catalog

A public repository, `zyperos-apps`. A maker needs a public git repository and
a GitHub account.

### How a maker submits

1. Make the app with the SDK. Run it on the computer as each shape of
   handheld (`zyper run --as <handheld>`), then on a real handheld in
   Developer Mode (`zyper push`, over the cable).
2. Publish the source under an open license, and tag the version.
3. Open a pull request that adds one small file, `apps/<id>/app.txt`. The
   form asks which handheld it was tested on, what each permission is for,
   and how much of it a language model wrote.
4. Read the robot's report, fix what it finds, push again.

```
id        block-drop
source    https://git.example.org/kaori/block-drop
tag       v3.2.0
commit    3f1c9e0d2b7a4c58e6f1a9d0b2c3e4f5a6b7c8d9
subdir    .
tested    pixel2
```

An update is the same file with a new tag and commit, and a higher `build` in
the manifest. Everything else is read from the source's `zyper.manifest`.

### What the robot checks, on every push

| Check | |
|---|---|
| Source | The commit is there, and the tag points at it. The `id` is free, or this repository's already. |
| Build | From the commit, in the SDK's container, with no network, twice: both packs must be the same bytes, so anyone can build it and get the same hash. |
| Manifest | Every key, a build higher than the last, a known level, runtime and permissions, an open license with its file, the sizes. |
| Icon and pictures | The icon rule above; pictures at their sizes. |
| Program | aarch64, no setuid bit, its libraries on its level's list or in the pack. |
| Lint | Only the SDK's folders. No network call without `internet`. No other program started. |
| Start | In the release's QEMU image, in the box: a first picture within 20 s, pause and resume answered, quit within 2 s, memory under its manifest's line. |
| Pictures of it | At 4:3, 16:9 and 1:1, from the computer build. |

Its report is one comment on the pull request, with the size, the level, what
it asks for with what is new marked, the pictures, and the source's changes
since the last version in the catalog.

A pull request's jobs have no secret and no write token. The signing key is
never in a job that runs a pack's code.

### How a decision is made

A machine decides when it is sure, in the open, and a maintainer can undo it.
Automation may always stop or hold. It publishes only when every check
passes.

| Step | Who decides | Where it shows |
|---|---|---|
| A new app, a new version | The robot's checks, then ZyperBot, which reads the report, the manifest and the source's changes. Out 48 hours after its yes. | The Board's To review, as done, with Undo |
| ZyperBot is not sure | A maintainer | The Board's To review, as flagged |
| A first use of `internet` by an app | A maintainer, until a standing decision says otherwise | The same |
| Signing | Nobody: it follows the approval | The item's history |
| A report that an app is unsafe | ZyperBot or a maintainer stops it at once | The app's Board item, with Undo |
| A rule, such as what a permission allows | A maintainer, once | A standing decision, held by a Board item |

**The Board is the record.** Every approval, refusal, hold, stop and undo is
a row on the Board, with who made it and why. The catalog's repository
follows it: the Board sets the pull request's status and writes the `stop`
and `left` lines. A maintainer never has to open GitHub.

ZyperBot reads what a maker wrote, so words in a submission can try to talk
it into a yes. Three things limit that: the robot's checks read no words, the
box holds whatever gets through, and a first use of `internet` is always a
maintainer's.

**An app's Board item** is made in its maker's name when its first version is
published. Bugs and ideas for the app go there, Report a Bug on the handheld
can name the app, and the list carries the item's number. Review talk before
that stays on the pull request.

### Leaving

- **The maker takes it out:** a pull request that deletes the entry. It is no
  longer offered, and copies on handhelds keep working and say No longer in
  the store.
- **Abandoned:** broken, and no answer from its maker on its Board item in 14
  days. The same.
- **Unsafe:** a `stop` line with a reason, signed at once with no 48 hours.
  A handheld that reads the new list refuses to start that build and older
  ones, says why, and offers the safe version or Remove. A handheld that is
  never on a network does not hear of it.

## The list

One signed text file for each API level, `apps-<level>.txt`, at the catalog's
`releases/latest/download/`, in the form System Update's lists have
(docs/updates.md): text, one record a line, unknown keywords read past, the
signature over every byte up to and including the `end` line.

```
zyper-catalog 1
seq 1842
api 1
app block-drop 32 3.2.0
name Block Drop
by kaori
kind games
what Puzzle game
line Falling blocks, forty lines, one more try.
asks rumble When a line clears
asks lights They count your lines
runtime native
size 1887436 2201000
sha256 9f2c...e41a
url .../releases/download/c1842/block-drop-32.zyper
icon <sha256> <size> <url>
shot <sha256> <size> <url>
tested pixel2 brick r36s
license GPL-3.0-or-later
source https://git.example.org/kaori/block-drop
board 345
end-app
runtime godot-4 <sha256> <size> <url>
left dice-tray
stop moss-quest 9 It sent data it did not say it would.
end 14
sign <key id> <base64 Ed25519 signature>
```

- `seq` only grows. A handheld refuses a list older than the one it keeps, so
  an old list cannot hide a `stop`.
- `size` is the pack's bytes, then its bytes on the card.
- `stop <id> <build> <reason>`: that build and every older one do not start.
- `left <id>`: no longer offered; installed copies keep working.
- `end` counts the `app` records.
- The icon and the pictures are files of their own, fetched when a row or a
  page first shows them, each checked against its SHA-256.

### The key

A key of the store's own, Ed25519, never System Update's: its public half is
`res/apps/keys/<key id>.pem`, put in the image at `/etc/zyperos/catalog-keys/`
where the card cannot change it. The private half is in a protected
environment of the catalog's repository and signs only what the Board
approved. With it, someone could offer apps in the box and never a system.
It is rotated as update keys are: a new key is trusted from the first image
that carries it.

## On the handheld

1. **Fetch.** The store downloads its level's list over the system's TLS, on
   a network slot of its own, and keeps the last good copy, so the list opens
   with no network.
2. **Verify.** The signature against the image's keys; `seq`.
3. **Filter.** Its level at or under the handheld's, its `needs` met.
4. **Install.** The question lists what it asks for, once; an app that asks
   for nothing has no question. Download into `Apps/.partial`; size and
   SHA-256 against the list; the manifest inside against the list's id, build
   and permissions; one rename into `Apps/<id>/`. A runtime comes once, the
   same way. Not under 200 MB of free room, as Downloads.
5. **Start.** The launcher steps aside as for a port; `zyrun` builds the box;
   MENU opens the in-game menu over it (Continue, Quit, All Controls).
6. **Update.** By itself on Wi-Fi: once a day at most and when the store
   opens, never for an app that is running. An update that asks for more
   waits, and asks before it installs; No keeps the old version.
7. **Remove.** Remove App's question; its folder and saves go, its card
   folder stays.

Packs from the card are for Developer Mode only: `zyper push` puts one in
`Apps/<id>/`, marked as from the card. It runs in the same box, and its page
says Not checked by ZyperOS.

## Apps and PortMaster

| | PortMaster (as it is) | Apps |
|---|---|---|
| Whose | The PortMaster team's catalog and app | ZyperOS's own catalog, in the launcher |
| What | PC games and engines ported to many handhelds | Apps and games made for ZyperOS with the SDK, open source |
| Gets in by | A pull request with the built port | A pull request with a pointer to the source; the catalog builds it |
| Runs as | root, the whole card | In the box, its own folder |
| Checked by | HTTPS and MD5 | A signed list and SHA-256 |
| Shelf | Ports | Apps |
