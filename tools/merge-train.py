#!/usr/bin/env python3
"""A merge train: several pull requests merged onto main at once, checked once.

    python3 tools/merge-train.py 281 283 284
                    merges each PR's head onto origin/main, in that order, in
                    a scratch worktree of its own; joins the check lists they
                    all add to (the Makefile's CHECKS and .PHONY, the table in
                    docs/building.md) and writes again what is generated
                    (tools/i18n.py, design/tools/designdef.py, Diatom's copies);
                    runs the gate: make preflight, which stops it at a quick
                    failure, then one make check, then CI's Linux job and its
                    device compile in Ubuntu 24.04 in Docker, under a check
                    slot; keeps the branch train-281-283-284 here
    python3 tools/merge-train.py --integrate-only 281 283 284
                    the merges alone, the worktree kept and its path printed:
                    what a test card is built from, before anything is checked
    python3 tools/merge-train.py --merge 281 283 284
                    the gate, then each PR merged on GitHub in that order
                    (gh pr merge N --merge), each still at the head the gate
                    took; a PR that needed its lists joined gets main merged
                    into its branch first, as the train joined them, so main
                    ends at the tree the gate checked
    python3 tools/merge-train.py --push 281 283 284
                    the gate, then the branch pushed and its own pull request
                    opened, which merged with a merge commit lands the PRs
                    together
    python3 tools/merge-train.py --docs 290
                    a PR of docs files alone (tools/docs-lane.txt: the
                    README, the site, the Board...) merged at any time, a
                    train running or not: its head merged onto main in a
                    scratch worktree, the checks its files' rows name run
                    there (no gate), then merged on GitHub under the merge
                    lock; main moving during the checks runs them again.
                    A file that is not docs, or one renamed into docs,
                    stops it. --dry-run: the checks, no merge
    --no-check      the merges and the generated files, no gate
    --no-docker     the gate without its Linux half (make check alone)
    --halves-together
                    the Linux half beside make check, not after it: Docker on
                    TRAIN_LINUX_CPUS (6) of the CPUs, make check's CHECK_JOBS
                    that many fewer; the first half to fail stops the other,
                    whose part says it was cut short. Off by default:
                    tools/train-times.py compares the two ways' times
    --recheck       run the gate even when these heads on this main passed it
    --keep          the worktree stays (its path is printed)
    --name NAME     the train's branch (train-<numbers>, -2 and on if taken)

Merged one at a time, every merge to main sent each other open pull request
back to merge main, write the strings again and run the whole make check
(twenty minutes and more on a loaded Mac, 35 on CI), and the files they all
add a line to conflicted after each merge: on 2026-11-20 #421 twice, #422 and
#428 once, each a new CI run. The train merges them in one go. A conflict in
a file a generator writes whole (src/i18n_ids.h, res/web/i18n/,
src/design.h ...) is settled by writing the file again from the merged
sources; one in a check list (the Makefile's CHECKS and .PHONY, made only of
names, or docs/building.md's rows of checks) by keeping both sides' names and
rows, the table written again after the merges where tools/building-doc.py
writes it; a conflict anywhere else, or in a list's prose or rules, stops
the train at that PR, which then needs main merged in by hand.

The gate is the CI the PRs would have had, here and once for all: a fresh
worktree, so a fresh build-native/ (no object of another tree's), make
preflight on this Mac first (every check whose usual time is under a minute,
on every core: a few minutes), then make check on this Mac (a failure
there ends the gate: the Linux half is not started), and the Linux
job's own commands (read from
.github/workflows/check.yml: check-linux's make check with its CHECKS_SKIP,
and the devices job's make check-device-compile) in ubuntu:24.04 set up by
tools/ubuntu-setup.sh, the image built once and kept (zyperos-ubuntu-ci,
tagged by that script's hash), on a copy of the tree, as a user that is not
root as on CI's runner, under Docker's default seccomp profile
(tools/vendor/moby-seccomp) with the one rule Playwright's Docker guide adds
for Chrome's sandbox (check-portal, check-play): user namespaces, which the
runner's VM allows and the default profile refuses a container, and with
--init, which reaps the processes Chrome leaves. arm64 on an Apple Mac,
where CI is x86_64. It takes
one of the check slots first (/tmp/zyperos-check-1 or -2, an owner file,
looking every 30 s while both are taken, saying who holds them every 5
minutes, and stopping the train after 15, --slot-wait MIN), and lets it go
when it ends; a heavy check's wait inside make check, which check-run says
in its log with who holds the slot, is said here too, every 5 minutes. CHECK_JOBS goes to both as it is (Docker: 4 unless it is set).
Under that slot and before make check it builds Gambatte for this Mac if
this user's cache has none for the pinned commit and patches
(tools/gblink-core.sh; built once, then found by every worktree), so
check-gblink and check-link-core run in the gate and do not skip; the
report names each check that said it skipped (check-run's "skip" lines).

A failed preflight stops the train there, every failure of it said at
once with its check's log: five of seven failed trains of one night were
checks that fail in under three seconds, each found only at the end of a
75-minute train. The checks it ran run again in make check; it replaces
none. A train that changes a string or a shot (res/strings/, src/shots.c,
tools/i18n-shots.py, tools/i18n-unshot.txt) runs make check-i18n-drawn
next, English on every handheld in a few minutes: a string drawn in no
shot stops it there, not at the end of make check. Each check has a time limit (tools/check-run.py), so a check that
hangs fails at its limit and the rest still say their verdicts; the Docker
half keeps its checks' times between trains in a record of its own
(linux-times/ in the folder below), as a check there takes longer than here.

Every check that fails a train goes in the flake register (failures.tsv in
the folder below: the check, the date, the train, where, the first FAIL line
of its log). One that failed a train before within SEEN_DAYS (14) days is
said in the report and at the end, "SEEN BEFORE: root-fix required", with
the earlier dates: a second failure is a cause to find and fix, never a
train to run again until it passes. Nothing here runs a check twice.

What it found is kept (~/Library/Caches/ZyperOS/merge-train, a report and
its record): the base, each PR's head, the train's tree, each part's verdict
and time. --merge with the same main and heads as a gate that passed merges
without running it again, so the gate can run before a test card is built
and the merge after the card is tested. --merge refuses if main moved
since (unless main got only docs files, tools/docs-lane.txt: then the train
takes them, their own checks run, and it lands with them), or a PR's head
did, and stops at the first PR whose merge does not land the tree the gate
checked.

Small trains: --merge takes SMALL (4) PRs a train at most (--small N), the
rest in trains of their own after it, one after the other. A failed gate
is looked into PR by PR (--no-bisect leaves it): each failed check runs
again where it failed (here, or in Ubuntu) on main alone and on main with
each PR alone; a PR whose tree fails it, where main's does not, is its
cause, said in the report and left out, and with --merge a train of the
rest runs from the start, the whole gate again. A check main fails too, or
one no PR fails alone (a flake, or two PRs together), leaves out nothing:
its cause is a root fix, never a run again until it passes. Each tree runs
each check once.

Nothing is pushed without --push or --merge, and main is never pushed to:
--merge merges each PR on GitHub, and pushes only a merge of main into a
PR's own branch. Merged with a merge commit (gh pr merge N --merge; not a
squash or a rebase), each PR's commits are in main and GitHub marks each PR
merged. Needs git 2.40 or later and gh, and Docker for the Linux half.
"""
import argparse
import contextlib
import fcntl
import hashlib
import json
import os
import queue
from pathlib import Path
import re
import secrets
import shutil
import signal
import subprocess
import sys
import tempfile
import threading
import time

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(Path(__file__).resolve().parent))
import docs_lane  # noqa: E402  (tools/docs_lane.py, beside this)

# The docs lane's tools: make, a Node 22 or newer (the first of these that
# is one), Chrome
MAKE = ["make"]
NPM = ["npm"]
NODES = ["node", "/opt/homebrew/bin/node", "/usr/local/bin/node"]
# Not for the docs lane's checks, which run the PR's own code (the Board's
# tests, its scripts): GitHub's and SSH's credentials
SECRETS = ("GH_TOKEN", "GITHUB_TOKEN", "GH_ENTERPRISE_TOKEN", "SSH_AUTH_SOCK")
# A docs lane step's time limit: it runs under the merge lock, which every
# train's merges wait for
LANE_TIMEOUT = 30 * 60
CHROMES = ["/Applications/Google Chrome.app/Contents/MacOS/Google Chrome", "google-chrome", "chromium"]

# The files a generator writes whole, by the generator: a conflict in one of
# these is settled by running it over the merged sources. Not the files it
# writes a part of (DESIGN.md's tables, the pages' CSS blocks): a conflict
# there may be in the prose around, and is a hand's.
GENERATED = {
    ("python3", "tools/i18n.py"): ("src/i18n_ids.h", "src/i18n_tables.c", "res/web/i18n/"),
    ("python3", "design/tools/designdef.py"): ("src/design.h", "src/ds/layout.h", "design/mock/tokens.js",
                                        "diatom/port/design.h"),
    # Diatom's copies of the launcher's files, from their merged sources
    ("python3", "diatom/tools/check-copies.py", "--write"): (
        "diatom/port/osdbar.c", "diatom/port/osdbar.h", "diatom/port/themefile.c", "diatom/port/themefile.h",
        "diatom/port/panelgamma.c", "diatom/port/panelgamma.h", "diatom/port/panelgamma_sunxi.h",
        "diatom/src/p2share.h", "diatom/src/eqdsp.h", "diatom/port/boost.h", "diatom/port/xrunburst.h",
        "diatom/port/canvasfit.h", "diatom/src/homehold.h"),
}

# The lists every PR that adds a check adds a line to, side by side: joined
# (join_makefile, join_rows), never chosen between
LISTS = ("Makefile", "docs/building.md")

# Written after the merges, not to settle a conflict: a part of a file, whose
# other parts are a hand's. docs/building.md's table of checks, once each
# check has its own file in mk/checks (tools/building-doc.py), joined rows
# put back in the names' order
AFTER = [(("python3", "tools/building-doc.py", "--write"), ("docs/building.md",))]

SLOTS = [Path("/tmp/zyperos-check-1"), Path("/tmp/zyperos-check-2")]
# While a slot is waited for: who holds them said every SAY_EVERY s; the
# train stops after SLOT_WAIT s (--slot-wait MIN)
# A train's PRs at most with --merge (--small N): the rest go in trains of
# their own after it
SMALL = 4
SAY_EVERY = 300
SLOT_WAIT = 15 * 60
POLL = 30
IMAGE = "zyperos-ubuntu-ci"
if sys.platform == "darwin":
    KEPT = Path.home() / "Library" / "Caches" / "ZyperOS" / "merge-train"
else:
    KEPT = Path(os.environ.get("XDG_CACHE_HOME") or Path.home() / ".cache") / "zyperos" / "merge-train"
# Every check that failed a train, a line each (the flake register), and
# how far back a second failure of the same check counts
FAILURES = KEPT / "failures.tsv"
# One merge to main at a time: a train's merges and a docs PR's (--docs)
# take this lock, a file lock that dies with its process
MERGE_LOCK = Path(os.environ["MERGE_LOCK_FILE"]) if os.environ.get("MERGE_LOCK_FILE") else KEPT.parent / "merge.lock"
SEEN_DAYS = 14
# The Docker half's own record of its checks' times (tools/check-run.py's
# limits): a check in Ubuntu on this Mac's Docker takes longer than here
LINUX_TIMES = KEPT / "linux-times"


class Stop(Exception):
    """The train stops here, said why"""


def git(*args, cwd=ROOT, check=True, capture=True, env=None):
    r = subprocess.run(["git", *args], cwd=cwd, text=True, env=env,
                       stdout=subprocess.PIPE if capture else None,
                       stderr=subprocess.PIPE if capture else None)
    if check and r.returncode:
        raise Stop("git %s: %s" % (" ".join(args), (r.stderr or "").strip()))
    return r


def gh_json(*args):
    r = subprocess.run(["gh", *args], cwd=ROOT, text=True, stdout=subprocess.PIPE,
                       stderr=subprocess.PIPE)
    if r.returncode:
        raise Stop("gh %s: %s" % (" ".join(args), r.stderr.strip()))
    return json.loads(r.stdout)


def generated(path):
    """The generator whose output path is, or None"""
    for gen, outs in GENERATED.items():
        if any(path == o or (o.endswith("/") and path.startswith(o)) for o in outs):
            return gen
    return None


def regenerate(tree, gens):
    for gen in gens:
        if (tree / gen[1]).is_file():
            r = subprocess.run(list(gen), cwd=tree, text=True, stdout=subprocess.PIPE,
                               stderr=subprocess.STDOUT)
            if r.returncode:
                print(r.stdout[-2000:], file=sys.stderr)
                raise Stop("%s failed" % " ".join(gen))


def ignored(tree, path):
    """Whether the train's .gitignore keeps path out (src/i18n_tables.c,
    since the build writes it)"""
    return git("check-ignore", "-q", "--no-index", "--", path, cwd=tree, check=False).returncode == 0


# ---- the check lists ----------------------------------------------------------

# A conflict as git writes it with merge.conflictStyle=diff3: ours, the
# merge base's lines, theirs
HUNK = re.compile(r"^<<<<<<< [^\n]*\n(.*?)^\|\|\|\|\|\|\|[^\n]*\n(.*?)^=======\n(.*?)^>>>>>>> [^\n]*\n",
                  re.S | re.M)
# A line of a make list: names, a continuation, at most the list's own start
LIST_LINE = re.compile(r"^\s*(?:\.PHONY:|CHECKS\s*=)?\s*(?:[\w.$()-]+(?:\s+[\w.$()-]+)*)?\s*\\?\s*$")
LIST_START = re.compile(r"^(?:\.PHONY:|CHECKS\s*=)")
MARK = re.compile(r"^(?:<<<<<<<|\|\|\|\|\|\|\||=======|>>>>>>>)")
ROW = re.compile(r"^\| `([\w-]+)` \|.*\|\s*$")


def words(text):
    return [w for w in re.findall(r"\S+", re.sub(r"^\s*(?:\.PHONY:|CHECKS\s*=)", "", text, flags=re.M))
            if w != "\\"]


def join_makefile(text):
    """The Makefile with every conflict between two check lists joined: our
    side as it is, each name theirs added (not in the merge base) put after
    the name it follows there (first, when it is first). None when a
    conflict is anything but names, so a rule or a variable is never
    joined, or when theirs took out a name ours still has."""
    def in_list(m):
        """The hunk starts one of the two lists, or is inside one: the lines
        before it run on (a backslash) back to the list's start"""
        if any(LIST_START.match(side) for side in (m.group(1), m.group(2), m.group(3))):
            return True
        before = m.string[:m.start()].splitlines()
        k = len(before)
        while k > 0 and (before[k - 1].rstrip().endswith("\\") or MARK.match(before[k - 1])):
            k -= 1
        return k < len(before) and bool(LIST_START.match(before[k]))

    def one(m):
        ours, base, theirs = m.group(1), m.group(2), m.group(3)
        lines = (ours + base + theirs).splitlines()
        if not lines or not all(LIST_LINE.match(line) for line in lines) or not in_list(m):
            raise Stop("not a list")
        have, bw, tw = words(ours), set(words(base)), words(theirs)
        if (bw - set(tw)) & set(have):
            raise Stop("theirs took a name out")
        if not ours.strip():
            return theirs
        out = ours
        for i, w in enumerate(tw):
            if w in have or w in bw:
                continue
            before = next((tw[j] for j in range(i - 1, -1, -1) if tw[j] in have), None)
            if before is None:
                # first of the hunk: before our first name
                at = re.match(r"\s*(?:\.PHONY:\s*|CHECKS\s*=\s*)?", out).end()
                out = out[:at] + w + " " + out[at:]
            else:
                out = re.sub(r"(?<!\S)%s(?!\S)" % re.escape(before), lambda _: before + " " + w, out, count=1)
            have.insert(have.index(before) + 1 if before else 0, w)
        return out
    try:
        return HUNK.sub(one, text)
    except Stop:
        return None


def join_rows(text):
    """docs/building.md with every conflict between rows of the checks' table
    joined, row by row against the merge base: a row only one side changed
    (or added, or took out) as that side has it, our rows in their order and
    then theirs that are new. None when a conflict holds prose, or both
    sides wrote the same check's row differently (a real conflict, a
    hand's)."""
    def one(m):
        sides = [m.group(k).splitlines(True) for k in (1, 2, 3)]
        if not all(ROW.match(line) for side in sides for line in side):
            raise Stop("not rows")
        ours, base, theirs = ({ROW.match(line).group(1): line for line in side} for side in sides)
        order = [ROW.match(line).group(1) for line in sides[0]]
        order += [ROW.match(line).group(1) for line in sides[2] if ROW.match(line).group(1) not in ours]
        out = []
        for name in order:
            o, b, t = ours.get(name), base.get(name), theirs.get(name)
            if o == t or t == b:
                got = o
            elif o == b:
                got = t
            else:
                raise Stop("the same row twice")
            if got is not None:
                out.append(got)
        return "".join(out)
    try:
        return HUNK.sub(one, text)
    except Stop:
        return None


def make_lists(text):
    """The names in the Makefile's .PHONY and CHECKS lists"""
    flat = text.replace("\\\n", " ")
    got = {}
    for key, pat in (("phony", r"^\.PHONY:(.*)$"), ("checks", r"^CHECKS = (.*)$")):
        m = re.search(pat, flat, re.M)
        got[key] = set(m.group(1).split()) if m else set()
    return got


def join_lists(tree, path):
    """Join path's conflicts if it is a check list and each is only names or
    rows; True when it was, the file written and staged. Each side's names
    and rows must all be in what it makes."""
    if path not in LISTS:
        return False
    text = (tree / path).read_text()
    joined = join_makefile(text) if path == "Makefile" else join_rows(text)
    if joined is None or "<<<<<<<" in joined or ">>>>>>>" in joined:
        return False
    sides = [git("show", ":%d:%s" % (stage, path), cwd=tree, check=False).stdout for stage in (2, 3)]
    if path == "Makefile":
        got = make_lists(joined)
        for side in sides:
            for key, names in make_lists(side).items():
                if not names <= got[key]:
                    return False
    else:
        got = set(ROW.match(line).group(1) for line in joined.splitlines() if ROW.match(line))
        for side in sides:
            if not {ROW.match(line).group(1) for line in side.splitlines() if ROW.match(line)} <= got:
                return False
    (tree / path).write_text(joined)
    git("add", "--", path, cwd=tree)
    return True


def merge_one(tree, ref, message):
    """Merge ref into tree's HEAD with a merge commit; conflicts in the check
    lists joined and in generated files written again. What was settled, a
    list of (path, how); Stop naming the files when another conflict is
    left."""
    r = git("-c", "merge.conflictStyle=diff3", "merge", "--no-ff", "-m", message, ref, cwd=tree, check=False)
    if r.returncode == 0:
        return []
    conflicted = git("diff", "--name-only", "--diff-filter=U", cwd=tree).stdout.split()
    if not conflicted:
        git("merge", "--abort", cwd=tree, check=False)
        raise Stop("did not merge: %s" % (r.stderr.strip() or r.stdout.strip()))
    settled, gens, hand = [], [], []
    for p in conflicted:
        gen = generated(p)
        if gen:
            if gen not in gens:
                gens.append(gen)
            if ignored(tree, p):
                git("rm", "-q", "--cached", "--ignore-unmatch", "--", p, cwd=tree)
            else:
                git("checkout", "--ours", "--", p, cwd=tree, check=False)
            settled.append((p, "written again"))
        elif join_lists(tree, p):
            settled.append((p, "both sides' checks kept"))
        else:
            hand.append(p)
    if hand:
        git("merge", "--abort", cwd=tree, check=False)
        raise Stop("conflicts in %s: merge main (and the PRs before it here) into it by hand, "
                   "or leave it out" % ", ".join(hand))
    # Only generated files and lists: each generated one written again from
    # the merged sources. The string tables are no longer committed: where
    # the train's main ignores them, a PR from before that carries them
    # loses them here.
    regenerate(tree, gens)
    for p, how in settled:
        if how == "written again" and (tree / p).exists() and not ignored(tree, p):
            git("add", "--", p, cwd=tree)
    git("commit", "-q", "--no-edit", cwd=tree)
    return settled


def integrate(tree, prs, refs):
    """Each PR merged onto tree's HEAD in order, then whatever merged cleanly
    but is stale written again (two PRs that each added a string merge
    without a conflict and leave the IDs a step behind). The train's commit
    after each PR (its tree is what main must hold after that PR merges),
    and what was settled."""
    after, notes = [], []
    for pr, ref in zip(prs, refs):
        n = pr["number"]
        owner = (pr.get("headRepositoryOwner") or {}).get("login", "")
        message = "Merge pull request #%d from %s/%s" % (n, owner, pr["headRefName"])
        try:
            settled = merge_one(tree, ref, message)
        except Stop as e:
            raise Stop("#%d %s" % (n, e))
        said = ("merged" if not settled else "merged, " + "; ".join("%s %s" % (p, how) for p, how in settled))
        print("merge train: #%d %s: %s" % (n, pr["title"], said), flush=True)
        notes.append("#%d %s (head %s): %s" % (n, pr["title"], pr["headRefOid"][:12], said))
        after.append(git("rev-parse", "HEAD", cwd=tree).stdout.strip())
    regenerate(tree, list(GENERATED) + [gen for gen, _ in AFTER])
    outs = [o for outs in list(GENERATED.values()) + [outs for _, outs in AFTER] for o in outs
            if (tree / o).exists() and not ignored(tree, o.rstrip("/"))]
    git("add", "-A", "--", *outs, cwd=tree)
    if git("diff", "--cached", "--quiet", cwd=tree, check=False).returncode:
        git("commit", "-q", "-m", "Write the generated files again after the train's merges", cwd=tree)
        print("merge train: the generated files written again (a commit of their own)")
        notes.append("the generated files written again after the merges (a commit of their own)")
        after[-1] = git("rev-parse", "HEAD", cwd=tree).stdout.strip()
    return after, notes


# ---- the gate -----------------------------------------------------------------

def holders():
    """Who holds each check slot, and for how long"""
    got = []
    for slot in SLOTS:
        try:
            owner = (slot / "owner").read_text().splitlines()[0]
            got.append("%s: %s, %.0f min" % (slot, owner, (time.time() - slot.stat().st_mtime) / 60))
        except (OSError, IndexError):
            got.append("%s: ?" % slot)
    return "; ".join(got)


def take_slot(name, what):
    """One of the check slots (helpers' rule: mkdir, an owner file, never
    take one over), looked at every 30 s while both are taken; who holds
    them said every SAY_EVERY s, and after SLOT_WAIT s the train stops,
    saying so: a train once waited 4 h 42 min behind a hung check, and
    said nothing (2026-12-13)"""
    start = said = time.time()
    while True:
        for slot in SLOTS:
            try:
                slot.mkdir()
            except FileExistsError:
                continue
            (slot / "owner").write_text("merge train %s (pid %d)\n%s\n%s\n" % (
                name, os.getpid(), what, time.strftime("%a %b %d %H:%M:%S %Z %Y")))
            print("merge train: took %s" % slot, flush=True)
            return slot
        now = time.time()
        if now - start >= SLOT_WAIT:
            raise Stop("waited %.0f min for a check slot, both held: %s" % ((now - start) / 60, holders()))
        if now - said >= SAY_EVERY:
            print("merge train: %.0f min waiting for a check slot: %s" % ((now - start) / 60, holders()), flush=True)
            said = now
        time.sleep(POLL)


def give_slot(slot):
    if slot:
        shutil.rmtree(slot, ignore_errors=True)


def ci_commands(tree):
    """The Linux jobs' make commands, as .github/workflows/check.yml has
    them: check-linux's make check (its CHECKS_SKIP) and the devices job's
    make check-device-compile, each its job's name and the line"""
    got, job, lines = [], None, (tree / ".github/workflows/check.yml").read_text().splitlines()
    i = 0
    while i < len(lines):
        line = lines[i]
        m = re.match(r"^  ([\w-]+):\s*$", line)
        if m:
            job = m.group(1)
        m = re.match(r"^(\s*(?:- )?)run:\s*(.*)$", line)
        if m and job in ("check-linux", "devices"):
            indent, value = len(m.group(1)), m.group(2).strip()
            if value[:1] in (">", "|"):
                body = []
                while i + 1 < len(lines) and (not lines[i + 1].strip() or
                                              len(lines[i + 1]) - len(lines[i + 1].lstrip()) > indent):
                    i += 1
                    body.append(lines[i].strip())
                value = (" " if value[0] == ">" else "\n").join(b for b in body if b)
            if value.startswith("make "):
                got.append((job, value))
        i += 1
    if not any(n == "check-linux" for n, _ in got) or not any(n == "devices" for n, _ in got):
        raise Stop("could not read check-linux's and devices' make commands from check.yml")
    return got


DOCKERFILE = """FROM ubuntu:24.04
COPY ubuntu-setup.sh /tmp/ubuntu-setup.sh
RUN bash /tmp/ubuntu-setup.sh && rm -rf /var/lib/apt/lists/* /tmp/ubuntu-setup.sh \\
 && useradd -m -s /bin/bash ci
"""


def ubuntu_image(tree):
    """ubuntu:24.04 with tools/ubuntu-setup.sh run, built once a version of
    the script and kept"""
    setup = (tree / "tools/ubuntu-setup.sh").read_bytes()
    tag = "%s:%s" % (IMAGE, hashlib.sha256(setup + DOCKERFILE.encode()).hexdigest()[:12])
    if subprocess.run(["docker", "image", "inspect", tag], capture_output=True).returncode == 0:
        return tag
    print("merge train: building %s (ubuntu:24.04 and tools/ubuntu-setup.sh, once)" % tag, flush=True)
    with tempfile.TemporaryDirectory(prefix="zyperos-ubuntu-ci-") as ctx:
        (Path(ctx) / "ubuntu-setup.sh").write_bytes(setup)
        (Path(ctx) / "Dockerfile").write_text(DOCKERFILE)
        if subprocess.run(["docker", "build", "-q", "-t", tag, ctx]).returncode:
            raise Stop("could not build %s" % tag)
    return tag


# Playwright's rule for Chromium's sandbox in Docker
# (https://playwright.dev/docs/docker, utils/docker/seccomp_profile.json):
# clone, setns and unshare whatever their flags, so a user that is not root
# can make the user namespaces Chrome's sandbox needs. Docker's default
# profile allows them only to a container with CAP_SYS_ADMIN, a much wider
# grant; without them Chrome stops, "No usable sandbox!" (its setuid sandbox
# too: "failed to move to new namespaces"). clone3 stays as the default
# profile has it, ENOSYS, so glibc makes its threads with clone
USERNS_RULE = {"comment": "Allow create user namespaces",
               "names": ["clone", "setns", "unshare"],
               "action": "SCMP_ACT_ALLOW", "args": [], "includes": {}, "excludes": {}}


def seccomp_profile(tree, tmp):
    """Docker's default seccomp profile, as Docker Engine has it built in
    (moby/profiles, tools/vendor/moby-seccomp/default.json), with
    USERNS_RULE: the file docker run's --security-opt takes"""
    profile = json.loads((tree / "tools/vendor/moby-seccomp/default.json").read_text())
    profile["syscalls"].append(USERNS_RULE)
    path = tmp / "seccomp.json"
    path.write_text(json.dumps(profile, indent=1) + "\n")
    return path


class LinuxStop:
    """Stops the Linux half from elsewhere: no job after the one running,
    and that one's container killed"""

    def __init__(self):
        self.event = threading.Event()
        self.name = None

    def stop(self):
        self.event.set()
        # a container named a moment before Docker made it: once more after
        for attempt in range(3):
            if not self.name or subprocess.run(["docker", "kill", self.name], capture_output=True).returncode == 0:
                return
            time.sleep(2)


def container_name(k, stop):
    """Job k's container's name, for a LinuxStop to kill it: none when
    nothing stops it (the halves one after the other), as before"""
    if stop is None:
        return None
    return "zyperos-train-%d-%d-%s" % (os.getpid(), k, secrets.token_hex(3))


def linux_half(tree, tmp, log, cpus=None, stop=None):
    """The Linux jobs' commands in Ubuntu 24.04, on a copy of the tree
    (Docker Desktop's mounts are no place to build: the tree goes in
    read-only as a tar and is a git repository of its own in there, for
    the checks that ask git about it). Each command's (job, line, rc, s).
    cpus: Docker's share of the CPUs, and its CHECK_JOBS (the halves at
    once); stop: a LinuxStop"""
    tag = ubuntu_image(tree)
    seccomp = seccomp_profile(tree, tmp)
    (tmp / "in").mkdir(exist_ok=True)
    tar = tmp / "in" / "train.tar"
    with open(tar, "wb") as f:
        subprocess.run(["git", "archive", "--format=tar", "HEAD"], cwd=tree, stdout=f, check=True)
    jobs = str(cpus) if cpus else os.environ.get("CHECK_JOBS") or "4"
    results = []
    for k, (job, line) in enumerate(ci_commands(tree)):
        if stop and stop.event.is_set():
            break
        script = ("set -e; mkdir -p /home/ci/work && cd /home/ci/work && tar -xf /in/train.tar && "
                  "git init -q && git add -A && git -c user.name=train -c user.email=train@localhost "
                  "commit -qm train && " + line)
        t0 = time.time()
        print("merge train: %s in %s: %s" % (job, tag, line if len(line) < 90 else line[:87] + "..."),
              flush=True)
        # No --shm-size or --ipc=host, which Playwright's Docker guide gives
        # for a Chromium that ran out of /dev/shm: this one keeps its shared
        # memory in memfds, and check-portal and check-play at once wrote
        # nothing to /dev/shm (2026-12-06, Chrome for Testing 159, sampled
        # every 5 ms), so Docker's 64 MB is more than it takes
        # The checks' time limits there from that half's own record, kept
        # here between trains (tools/check-run.py's CHECK_TIMES_FILE)
        LINUX_TIMES.mkdir(parents=True, exist_ok=True)
        name = container_name(k, stop)
        if stop:
            stop.name = name
        r = subprocess.run(["docker", "run", "--rm", "--init"] + (["--name", name] if name else []) +
                           (["--cpus=%s" % cpus] if cpus else []) + ["-u", "ci", "-e", "CHECK_JOBS=" + jobs,
                            "-e", "CHECK_TIMES_FILE=/times/check-times.tsv",
                            "--security-opt", "seccomp=%s" % seccomp,
                            "-v", "%s:/in:ro" % tar.parent, "-v", "%s:/times" % LINUX_TIMES,
                            tag, "bash", "-c", script],
                           stdout=log, stderr=subprocess.STDOUT)
        if stop:
            stop.name = None
        results.append((job, line, r.returncode, time.time() - t0))
    tar.unlink()
    return results


def tail(path, n=60):
    try:
        return "".join(Path(path).read_text(errors="replace").splitlines(True)[-n:])
    except OSError:
        return ""


def gblink_core(tree, tmp):
    """Gambatte for this computer, for check-gblink and check-link-core
    (tools/gblink-core.sh: nothing to do once this user's cache has it, a
    minute's build and a download when not); the part's (what, ok, s, log)"""
    log = tmp / "gblink-core.log"
    t0 = time.time()
    with open(log, "w") as f:
        r = subprocess.run(["sh", "tools/gblink-core.sh"], cwd=tree, stdout=f, stderr=subprocess.STDOUT)
    said = tail(log, 1).strip()
    print("merge train: Gambatte for check-gblink: %s" % (said or "rc %d" % r.returncode), flush=True)
    return ("Gambatte for check-gblink (tools/gblink-core.sh)", r.returncode == 0, time.time() - t0, log)


def stop_group(p):
    """TERM to p's process group, KILL after 30 s"""
    try:
        os.killpg(p.pid, signal.SIGTERM)
        p.wait(timeout=30)
    except (OSError, subprocess.TimeoutExpired):
        try:
            os.killpg(p.pid, signal.SIGKILL)
        except OSError:
            pass


# A step's exit status when it ran past its time limit (run_group's timeout)
TIMED_OUT = 124


def run_group(cmd, cwd, log, env=None, on_start=None, timeout=None):
    """cmd's exit status, its output in log, run in a process group of its
    own: a train stopped (TERM, ^C) stops it with TERM to the group, so
    make check's runner stops every check it started (tools/check-run.py).
    on_start(the process) once it runs (to stop it from elsewhere); past
    timeout s, it is stopped and gives TIMED_OUT, the log saying so"""
    with open(log, "w") as f:
        p = subprocess.Popen(cmd, cwd=cwd, stdout=f, stderr=subprocess.STDOUT, start_new_session=True, env=env)
        if on_start:
            on_start(p)
        try:
            # check-run's line for a heavy check waiting on a slot (with who
            # holds it) said here too, every SAY_EVERY s at most: in the log
            # alone, a wait is silence
            seen, said, began = 0, 0.0, time.time()
            while True:
                try:
                    return p.wait(timeout=5 if timeout is None else max(0.1, min(5, timeout - (time.time() - began))))
                except subprocess.TimeoutExpired:
                    pass
                if timeout is not None and time.time() - began >= timeout:
                    stop_group(p)
                    f.write("\n%s: past its time limit (%d s): stopped\n" % (cmd[0], timeout))
                    f.flush()
                    return TIMED_OUT
                try:
                    with open(log, errors="replace") as r:
                        r.seek(seen)
                        new = r.read()
                        seen = r.tell()
                except OSError:
                    new = ""
                waits = [l for l in new.splitlines() if "waiting for a heavy slot" in l]
                if waits and time.time() - said >= SAY_EVERY:
                    print("merge train: " + waits[-1], flush=True)
                    said = time.time()
        except BaseException:
            stop_group(p)
            raise


def failures(log):
    """The checks tools/check-run.py says failed in a log, each with its
    log's first FAIL line (for one stopped at its time limit, what its line
    said), in the order they failed"""
    text = Path(log).read_text(errors="replace") if log and Path(log).is_file() else ""
    got = {}
    for m in re.finditer(r"^FAIL (\S+)\s+[\d.]+ s(?:  \(waited [^)]*\))?(?:  \((.*)\))?\s*$", text, re.M):
        got.setdefault(m.group(1), m.group(2) or "")
    sections = {m.group(1): m.end() for m in re.finditer(r"^=== (\S+) \(.*\) ===$", text, re.M)}
    for name, said in got.items():
        if said.startswith("timed out"):
            continue
        body = text[sections[name]:] if name in sections else ""
        body = re.split(r"^=== \S+ \(.*\) ===$|^\d+ checks in [\d.]+ s", body, maxsplit=1, flags=re.M)[0]
        line = next((l.strip() for l in body.splitlines() if "FAIL" in l), None)
        got[name] = line or said or next((l.strip() for l in reversed(body.splitlines()) if l.strip()),
                                         "(its log says nothing)")
    return got


def register(name, parts, when=None):
    """Every check that failed this train, put in the flake register
    (FAILURES: check, date, train, where, its first FAIL line), and a line
    for each that had failed before within SEEN_DAYS: a second failure is a
    root fix to make now, never a run again until it passes"""
    when = when or time.strftime("%Y-%m-%dT%H:%MZ", time.gmtime())
    rows = []
    for what, ok, _, log in parts:
        if ok or not log:
            continue
        where = ("macOS preflight" if what.startswith("make preflight") else
                 "macOS" if what.startswith("make check") else
                 "Linux" if what.startswith("check-linux") else
                 "Linux devices" if what.startswith("devices") else None)
        if where == "Linux devices":
            text = Path(log).read_text(errors="replace") if Path(log).is_file() else ""
            line = next((l.strip() for l in text.splitlines() if re.search(r"\berror:|^make: \*\*\*", l)), what)
            rows.append(("check-device-compile", where, line))
        elif where:
            rows += [(c, where, line) for c, line in failures(log).items()]
    try:
        before = [l.split("\t") for l in FAILURES.read_text().splitlines() if l and not l.startswith("#")]
    except OSError:
        before = []
    said = []
    for check, where, line in dict.fromkeys(rows):
        seen = []
        for row in before:
            if len(row) >= 3 and row[0] == check:
                try:
                    days = (time.mktime(time.strptime(when, "%Y-%m-%dT%H:%MZ")) -
                            time.mktime(time.strptime(row[1], "%Y-%m-%dT%H:%MZ"))) / 86400
                except ValueError:
                    continue
                if 0 <= days <= SEEN_DAYS:
                    seen.append("%s (%s)" % (row[1], row[2]))
        if seen:
            said.append("SEEN BEFORE: root-fix required: %s failed (%s: %s) and failed before on %s"
                        % (check, where, line, ", ".join(dict.fromkeys(seen))))
    if rows:
        KEPT.mkdir(parents=True, exist_ok=True)
        new = not FAILURES.exists()
        with open(FAILURES, "a") as f:
            if new:
                f.write("# check\tdate (UTC)\ttrain\twhere\tits first FAIL line\n")
            for check, where, line in dict.fromkeys(rows):
                f.write("\t".join([check, when, name, where, re.sub(r"\s+", " ", line)[:300]]) + "\n")
    return said


def skips(log):
    """check-run's "skip" lines: the checks that passed but said they skipped"""
    return [" ".join(l.split()[1:]) for l in tail(log, 400).splitlines() if l.startswith("skip ")]


def docker_running():
    """Docker is here and answers"""
    return bool(shutil.which("docker")) and subprocess.run(["docker", "info"], capture_output=True).returncode == 0


def mac_jobs(jobs, cpus):
    """make check's CHECK_JOBS beside a Linux half on cpus CPUs: CHECK_JOBS
    (all the CPUs when unset) less those, 1 at least"""
    return str(max(1, (int(jobs) if jobs else os.cpu_count() or 1) - cpus))


def mac_half(tree, tmp, env=None, on_start=None, stopped=None):
    """make check here: its part, in a list. stopped: set when the other
    half stopped it"""
    log = tmp / "make-check.log"
    print("merge train: make check (CHECK_JOBS=%s), log %s" % (
        (env or os.environ).get("CHECK_JOBS") or "all", log), flush=True)
    t0 = time.time()
    rc = run_group(["make", "check"], tree, log, env=env, on_start=on_start)
    last = [l for l in tail(log, 400).splitlines() if " checks in " in l]
    skipped = skips(log)
    part = ("make check (macOS)" + (": " + last[-1] if last else "")
            + ("; %d said they skipped: %s" % (len(skipped), "; ".join(skipped)) if skipped else ""),
            rc == 0, time.time() - t0, log)
    print("merge train: make check %s in %.0f s" % (
        "cut short" if stopped is not None and stopped.is_set() and rc
        else "passed" if rc == 0 else "FAILED", time.time() - t0), flush=True)
    for l in skipped:
        print("merge train:   skipped  %s" % l, flush=True)
    return [part]


def linux_parts(tree, tmp, cpus=None, stop=None):
    """The Linux half: each job's part"""
    parts = []
    log = tmp / "linux.log"
    with open(log, "w") as f:
        for job, line, rc, took in linux_half(tree, tmp, f, cpus, stop):
            parts.append(("%s in Ubuntu 24.04: %s" % (job, line.split(" CHECKS_SKIP")[0]), rc == 0, took, log))
            print("merge train: %s %s in %.0f s" % (job, "cut short" if stop and stop.event.is_set() and rc
                                                   else "passed" if rc == 0 else "FAILED", took), flush=True)
    return parts


def both_halves(mac, linux, stop_mac, stop_linux):
    """mac() and linux() at once, each in a thread of its own, each giving
    its parts. When one fails while the other runs, the other is stopped
    (stop_mac, stop_linux) and its parts are one, "cut short: <the one that
    failed> failed". (mac's parts, linux's parts)"""
    names = {"mac": "make check", "linux": "the Linux half"}
    whats = {"mac": "make check (macOS)", "linux": "the Linux half in Ubuntu 24.04"}
    out, done, began = {}, queue.Queue(), time.time()

    def run(key, half):
        try:
            out[key] = half()
        except Exception as e:  # a half that broke has failed, and says how
            out[key] = [("%s: %s" % (whats[key], e), False, time.time() - began, None)]
        done.put(key)

    for key, half in (("mac", mac), ("linux", linux)):
        threading.Thread(target=run, args=(key, half), daemon=True).start()
    stops = {"mac": stop_mac, "linux": stop_linux}
    cut = None
    try:
        finished = []
        while len(finished) < 2:
            try:
                key = done.get(timeout=1)
            except queue.Empty:
                continue
            finished.append(key)
            if len(finished) == 1 and not all(ok for _, ok, _, _ in out[key]):
                cut = "linux" if key == "mac" else "mac"
                print("merge train: %s failed: stopping %s" % (names[key], names[cut]), flush=True)
                stops[cut]()
    except BaseException:
        for stop in stops.values():
            stop()
        raise
    # a half that was stopped is cut short, whatever its parts say: the
    # Linux half stopped between two jobs has only passed ones, the rest not run
    if cut:
        other = "mac" if cut == "linux" else "linux"
        took = max([s for _, _, s, _ in out[cut]] or [0.0])
        logs = [log for _, _, _, log in out[cut] if log]
        out[cut] = [("%s: cut short: %s failed" % (whats[cut], names[other]), False, took, logs[0] if logs else None)]
    return out["mac"], out["linux"]


# What check-i18n-drawn reads that a train may change: the strings, the
# shots and the list of strings no shot draws (gate runs it early for them)
DRAWN_READS = ("res/strings/", "src/shots.c", "tools/i18n-shots.py", "tools/i18n-unshot.txt")


def gate(tree, tmp, name, docker, together=False, stats=None, files=()):
    """make check here, then the Linux half (together: both at once); each
    part's (what, ok, s, log). stats, a dict: "together", the halves ran at
    once; "wall", the gate's time once it had its slot. files: the files the
    train changes on main"""
    parts = []
    stats = {} if stats is None else stats
    stats["together"] = False
    slot = take_slot(name, "make check" + (", the Linux job and check-device-compile in Docker" if docker else ""))
    began = time.time()
    try:
        parts.append(gblink_core(tree, tmp))
        # The preflight first: every quick check, on every core, in a few
        # minutes; its failures stop the train before the slow checks, all
        # of them said at once
        log = tmp / "preflight.log"
        print("merge train: make preflight, log %s" % log, flush=True)
        t0 = time.time()
        # The quick checks alone (the whole suite comes next), on this Mac
        # and in Ubuntu (make preflight's Linux half)
        rc = run_group(["make", "preflight", "PREFLIGHT_BASE="] + ([] if docker else ["PREFLIGHT_LINUX=0"]),
                       tree, log)
        last = [l for l in tail(log, 400).splitlines() if " checks in " in l]
        parts.append(("make preflight (macOS)" + (": " + last[-1] if last else ""), rc == 0, time.time() - t0, log))
        print("merge train: make preflight %s in %.0f s" % ("passed" if rc == 0 else "FAILED", time.time() - t0),
              flush=True)
        if rc:
            for check, line in failures(log).items():
                print("merge train:   FAIL %s: %s (log %s)" % (check, line, tree / "build-native/check-logs" /
                                                                ("%s.log" % check)), flush=True)
            print("merge train: the preflight failed: make check and the Linux half not run", flush=True)
            return parts
        # A string or a shot changed: English on every handheld next, a few
        # minutes, so a string drawn in no shot stops the train here, not at
        # the end of make check's check-i18n-shots
        if [f for f in files if f.startswith(DRAWN_READS)]:
            log = tmp / "drawn.log"
            print("merge train: the train changes a string or a shot: make check-i18n-drawn, log %s" % log,
                  flush=True)
            t0 = time.time()
            rc = run_group(["python3", "tools/check-run.py", "check-i18n-drawn"], tree, log)
            parts.append(("make check-i18n-drawn (macOS): English on every handheld, the train changes a string "
                          "or a shot", rc == 0, time.time() - t0, log))
            print("merge train: check-i18n-drawn %s in %.0f s" % ("passed" if rc == 0 else "FAILED", time.time() - t0),
                  flush=True)
            if rc:
                for check, line in failures(log).items():
                    print("merge train:   FAIL %s: %s" % (check, line), flush=True)
                print("merge train: check-i18n-drawn failed: make check and the Linux half not run", flush=True)
                return parts
        if together and docker and docker_running():
            # The halves at once: the Linux half on its share of the CPUs in a
            # thread beside make check, which gets the rest; the first to fail
            # stops the other
            cpus = int(os.environ.get("TRAIN_LINUX_CPUS") or 6)
            jobs = mac_jobs(os.environ.get("CHECK_JOBS"), cpus)
            print("merge train: the halves at once: the Linux half on %d CPUs, make check with CHECK_JOBS=%s" % (
                cpus, jobs), flush=True)
            holder, stop, mac_stopped = {}, LinuxStop(), threading.Event()

            def stop_mac():
                mac_stopped.set()
                p = holder.get("p")
                if p:
                    try:
                        os.killpg(p.pid, signal.SIGTERM)
                    except OSError:
                        pass

            mac, linux = both_halves(
                lambda: mac_half(tree, tmp, dict(os.environ, CHECK_JOBS=jobs), lambda p: holder.update(p=p),
                                 mac_stopped),
                lambda: linux_parts(tree, tmp, cpus, stop), stop_mac, stop.stop)
            stats["together"] = True
            return parts + mac + linux
        mac = mac_half(tree, tmp)
        parts += mac
        # A make check that failed has failed the train: the Linux half
        # would only add half an hour to a verdict already given
        if not mac[0][1] and docker:
            parts.append(("the Linux half: not run, make check failed on the Mac", False, 0.0, None))
            print("merge train: the Linux half not run: make check failed", flush=True)
            return parts
        if docker:
            if not docker_running():
                parts.append(("the Linux job in Docker: Docker is not running (--no-docker leaves it out)",
                              False, 0.0, None))
            else:
                parts += linux_parts(tree, tmp)
    finally:
        stats["wall"] = time.time() - began
        give_slot(slot)
    return parts


def kept_stats(before):
    """A kept gate's way (halves at once) and wall time, from its record"""
    return bool(before.get("halves_together", False)), before.get("wall")


# ---- a failed train: which PR -----------------------------------------------------

def alone_tree(tmp, base, pr, name):
    """A worktree of main with this PR alone merged (or main alone, pr None)"""
    tree = tmp / ("alone-%s" % (pr["number"] if pr else "main"))
    git("worktree", "add", "-q", "--detach", str(tree), base, cwd=ROOT)
    if pr:
        merge_one(tree, "refs/train/%s/%d" % (name, pr["number"]), "alone")
        regenerate(tree, list(GENERATED))
    return tree


def run_checks(tree, tmp, checks, where):
    """The checks alone in tree, here (macOS) or in Ubuntu (Linux): whether
    each failed, {check: bool}, and the log"""
    tag = tree.name
    log = tmp / ("%s-%s.log" % (tag, "linux" if where == "Linux" else "mac"))
    line = "make --no-print-directory check-prep && python3 tools/check-run.py " + " ".join(checks)
    if where == "Linux":
        image = ubuntu_image(tree)
        seccomp = seccomp_profile(tree, tmp)
        box = tmp / ("in-" + tag)
        box.mkdir(exist_ok=True)
        with open(box / "tree.tar", "wb") as f:
            subprocess.run(["git", "archive", "--format=tar", "HEAD"], cwd=tree, stdout=f, check=True)
        script = ("set -e; mkdir -p /home/ci/work && cd /home/ci/work && tar -xf /in/tree.tar && "
                  "git init -q && git add -A && git -c user.name=train -c user.email=train@localhost "
                  "commit -qm train && " + line)
        LINUX_TIMES.mkdir(parents=True, exist_ok=True)
        with open(log, "w") as f:
            subprocess.run(["docker", "run", "--rm", "--init", "-u", "ci",
                            "-e", "CHECK_JOBS=" + (os.environ.get("CHECK_JOBS") or "4"),
                            "-e", "CHECK_TIMES_FILE=/times/check-times.tsv",
                            "--security-opt", "seccomp=%s" % seccomp,
                            "-v", "%s:/in:ro" % box, "-v", "%s:/times" % LINUX_TIMES,
                            image, "bash", "-c", script], stdout=f, stderr=subprocess.STDOUT)
    else:
        run_group(["sh", "-c", line], tree, log)
    failed = failures(log)
    text = Path(log).read_text(errors="replace")
    # A check that never ran (its build failed) counts as failed
    return {c: c in failed or ("ok   " + c) not in text for c in checks}, log


def culprits(base, prs, name, tmp, parts):
    """The PRs that fail a train's failed checks alone. Each failed check
    is run again, where it failed (here or in Ubuntu), on main alone and on
    main with each PR alone; a PR whose tree fails it, where main's does
    not, is that check's cause. Lines for the report, and the culprits'
    numbers. Nothing is run twice to see it pass: each tree runs each
    check once, and a check main fails too, or no PR fails alone (a flake,
    or two PRs together), drops nothing"""
    asked = {}
    for what, ok, _, log in parts:
        if ok or not log:
            continue
        where = "Linux" if what.startswith("check-linux") else "macOS" if what.startswith("make ") else None
        if where:
            for c in failures(log):
                asked.setdefault(where, []).append(c)
    if not asked:
        return ["no check of its own failed (a build, Docker): nothing to look for"], []
    said, bad = [], set()
    trees = {}
    try:
        for p in [None] + list(prs):
            trees[p["number"] if p else 0] = alone_tree(tmp, base, p, name)
        for where, checks in asked.items():
            checks = list(dict.fromkeys(checks))
            on_main, _ = run_checks(trees[0], tmp, checks, where)
            for c in [c for c in checks if on_main[c]]:
                said.append("%s fails on main alone too (%s): no PR is its cause" % (c, where))
            checks = [c for c in checks if not on_main[c]]
            if not checks:
                continue
            found = {c: [] for c in checks}
            for p in prs:
                got, log = run_checks(trees[p["number"]], tmp, checks, where)
                for c in checks:
                    if got[c]:
                        found[c].append(p["number"])
            for c, ns in found.items():
                if ns:
                    said.append("%s (%s) fails with %s alone" % (c, where, ", ".join("#%d" % n for n in ns)))
                    bad.update(ns)
                else:
                    said.append("%s (%s) passes on main with each PR alone: a flake, or two PRs together; "
                                "nothing dropped for it" % (c, where))
    finally:
        for tree in trees.values():
            git("worktree", "remove", "--force", str(tree), cwd=ROOT, check=False)
    return said, sorted(bad)


# ---- what was found, kept --------------------------------------------------------

def record_path(base, prs):
    return KEPT / ("%s-%s" % (base[:12], "-".join(str(p["number"]) for p in prs)))


def passed_before(base, prs):
    """The kept record of a gate that passed on this main with these heads"""
    p = record_path(base, prs).with_suffix(".json")
    try:
        rec = json.loads(p.read_text())
    except (OSError, ValueError):
        return None
    heads = {str(pr["number"]): pr["headRefOid"] for pr in prs}
    if rec.get("base") == base and rec.get("heads") == heads and rec.get("verdict") == "pass":
        return rec
    return None


def keep(base, prs, name, tree_sha, notes, parts, verdict, merged=(), together=False, wall=None):
    """The report (and, for a gate, its record: an integration alone never
    stands for a gate). together: the halves ran at once; wall: the gate's
    time from start to end (tools/train-times.py)"""
    KEPT.mkdir(parents=True, exist_ok=True)
    rec = {"base": base, "heads": {str(p["number"]): p["headRefOid"] for p in prs}, "name": name,
           "tree": tree_sha, "verdict": verdict, "when": time.strftime("%Y-%m-%d %H:%M"),
           "parts": [{"what": w, "ok": ok, "s": round(s)} for w, ok, s, _ in parts], "halves_together": together}
    if wall is not None:
        rec["wall"] = round(wall)
    path = record_path(base, prs)
    if parts:
        path.with_suffix(".json").write_text(json.dumps(rec, indent=1))
    else:
        path = path.with_name(path.name + "-integration")
    lines = ["merge train %s, %s" % (name, rec["when"]), "main %s" % base[:12]]
    lines += notes
    lines.append("the train's tree %s" % tree_sha[:12])
    for w, ok, s, log in parts:
        if ": cut short: " in w:
            # stopped because the other half failed: not a failure of its own
            lines.append("%s, after %.0f s%s" % (w, s, " (log %s)" % log if log else ""))
            continue
        lines.append("%s: %s in %.0f s%s" % (w, "passed" if ok else "FAILED", s, "" if ok or not log else
                                             " (log %s)" % log))
    lines.append("verdict: %s" % verdict)
    lines += list(merged)
    path.with_suffix(".txt").write_text("\n".join(lines) + "\n")
    return path.with_suffix(".txt")


# ---- merging on GitHub -----------------------------------------------------------

def plan_update(main, head, target, cwd=ROOT):
    """Whether head merged onto main lands target's tree as it is: None if
    it does, else the files that would come out otherwise (a conflict in a
    list, a generated file stale). Stop when any of those is neither a list
    nor generated: then main merged into the branch would carry the train's
    own change to it, which is a hand's."""
    r = git("merge-tree", "--write-tree", "--name-only", "--no-messages", main, head, cwd=cwd, check=False)
    out = r.stdout.split()
    natural = out[0] if out else ""
    if r.returncode == 0 and natural == target:
        return None
    differ = set(out[1:]) if r.returncode else set()
    if natural:
        differ |= set(git("diff", "--name-only", natural, target, cwd=cwd).stdout.split())
    stray = sorted(p for p in differ if p not in LISTS and not generated(p))
    if stray:
        raise Stop("merged on main it would differ from the train in %s" % ", ".join(stray))
    return sorted(differ)


def update_commit(main, head, target, branch, differ, cwd=ROOT):
    """main merged into a PR's branch, its tree the train's: the PR's head
    and main its parents, so the branch moves on and main merges it as it
    is"""
    return git("commit-tree", target, "-p", head, "-p", main, "-m",
               "Merge branch 'main' into %s\n\nThe check lists joined as tools/merge-train.py joined "
               "them (%s)." % (branch, ", ".join(differ)), cwd=cwd).stdout.strip()


@contextlib.contextmanager
def merge_lock(who):
    """The merge lock, waited for (never refused), its holder written in it;
    while it waits, who holds it said every SAY_EVERY s"""
    MERGE_LOCK.parent.mkdir(parents=True, exist_ok=True)
    f = open(MERGE_LOCK, "a+")
    try:
        said = 0.0
        while True:
            try:
                fcntl.flock(f, fcntl.LOCK_EX | fcntl.LOCK_NB)
                break
            except BlockingIOError:
                if time.time() - said >= SAY_EVERY:
                    f.seek(0)
                    print("merge train: waiting for the merge lock (held by %s)"
                          % (f.read().strip() or "a run that says nothing"), flush=True)
                    said = time.time()
                time.sleep(min(POLL, 1.0))
        f.seek(0)
        f.truncate()
        f.write("%s since %s\n" % (who, time.strftime("%Y-%m-%d %H:%M:%S")))
        f.flush()
        yield
    finally:
        try:
            f.seek(0)
            f.truncate()
        except OSError:
            pass
        f.close()


def gh_merge(n, head):
    """gh pr merge N --merge, at that head only: (merged, what gh said). The
    one place a PR is merged on GitHub"""
    r = subprocess.run(["gh", "pr", "merge", str(n), "--merge", "--match-head-commit", head],
                       cwd=ROOT, text=True, capture_output=True)
    return r.returncode == 0, (r.stderr + r.stdout).strip()


def with_main(train, main, base, root):
    """The train's commit train with what main has beyond base (the gate's
    base): (tree, files that conflict)"""
    r = git("merge-tree", "--write-tree", "--name-only", "--no-messages", "--merge-base", base, train, main,
            cwd=root, check=False)
    lines = [l for l in r.stdout.splitlines() if l]
    if r.returncode not in (0, 1) or not lines:
        raise Stop("git merge-tree %s %s: %s" % (train[:12], main[:12], r.stderr.strip()))
    return lines[0], lines[1:]


def with_docs(prs, after, main, prev, root, n):
    """Each of prs' trees with main's docs: the first one's train commit
    merged with main from prev (the train's commit main was before it
    moved), each next one's with the one before it, from the PR before it,
    so what the train joined does not meet main's docs twice. PR number ->
    tree; a conflict stops it (before #n), naming the PR and the files"""
    out, theirs, since = {}, main, prev
    for pr, train in zip(prs, after):
        tree, conflicts = with_main(train, theirs, since, root)
        if conflicts:
            raise Stop("main (%s) is not the tree the gate checked before #%d: it moved, and its new docs "
                       "conflict with #%d in %s; run again" % (main[:12], n, pr["number"], ", ".join(conflicts)))
        out[pr["number"]] = tree
        theirs = git("commit-tree", tree, "-p", theirs, "-p", train, "-m", "the train with main's docs",
                     cwd=root).stdout.strip()
        since = train
    return out


def docs_on_train(target, main, train, files, root, n):
    """The docs lane's checks for files (main's new docs) on the tree target
    (the train with them), in a scratch worktree: (ok, lines)"""
    commit = git("commit-tree", target, "-p", main, "-p", train, "-m", "the train with main's docs",
                 cwd=root).stdout.strip()
    tmp = Path(tempfile.mkdtemp(prefix="zyperos-train-docs-"))
    tree = tmp / "lane"
    try:
        git("worktree", "add", "-q", "--detach", str(tree), commit, cwd=root)
        KEPT.mkdir(parents=True, exist_ok=True)
        return lane_checks(tree, files, KEPT / ("train-docs-%d.log" % n))
    finally:
        git("worktree", "remove", "--force", str(tree), cwd=root, check=False)
        shutil.rmtree(tmp, ignore_errors=True)


def merge_on_github(prs, after, base_tree, repo, base=None):
    """_merge_on_github under the merge lock"""
    with merge_lock("the train of #%s" % ", #".join(str(pr["number"]) for pr in prs)):
        return _merge_on_github(prs, after, base_tree, repo, base)


def _merge_on_github(prs, after, base_tree, repo, base=None):
    """Each PR merged on GitHub in order, each landing its train tree on
    main. A PR whose own merge would land another tree (its lists needed
    joining, or the generated files writing again) gets a merge of main into
    its branch first whose tree is the train's, pushed to the branch. Lines
    for the report."""
    root = ROOT
    said = []
    want = base_tree
    # main got docs (a --docs merge) while the gate ran: each PR still to
    # merge has its tree worked out with them (PR number -> tree)
    planned = {}
    # the commit main's tree was the train's at, before the PR now merging
    prev = base
    for pr, train in zip(prs, after):
        n = pr["number"]
        now = gh_json("pr", "view", str(n), "--json", "state,headRefOid,headRefName,headRepository")
        if now["state"] != "OPEN" or now["headRefOid"] != pr["headRefOid"]:
            raise Stop("#%d is %s at %s, not open at the head the gate took (%s): run again" % (
                n, now["state"].lower(), now["headRefOid"][:12], pr["headRefOid"][:12]))
        git("fetch", "-q", "origin", "+refs/heads/main:refs/remotes/origin/main", cwd=root)
        main = git("rev-parse", "origin/main", cwd=root).stdout.strip()
        main_tree = git("rev-parse", "origin/main^{tree}", cwd=root).stdout.strip()
        if main_tree != want:
            # main got something while the gate ran: docs alone (a --docs
            # merge) the train takes; anything else, the gate did not check
            moved = [f for f in git("diff", "--name-only", "--no-renames", want, main_tree,
                                    cwd=root).stdout.splitlines() if f]
            lst = root / "tools" / "docs-lane.txt"
            if base is None or not moved or not lst.is_file() or \
                    any(not docs_lane.is_docs(f, lst) for f in moved):
                raise Stop("main (%s) is not the tree the gate checked before #%d: it moved; run again" % (
                    main[:12], n))
            print("merge train: main got docs while the gate ran (%s): the train takes them" % ", ".join(moved),
                  flush=True)
            # every PR still to merge, worked out before this one merges: a
            # conflict stops the train with nothing more merged, and the
            # docs' checks run on the tree main will end at
            i = [p["number"] for p in prs].index(n)
            planned = with_docs(prs[i:], after[i:], main, prev, root, n)
            last = prs[-1]["number"]
            ok, lines = docs_on_train(planned[last], main, after[-1], moved, root, n)
            for line in lines:
                print("merge train: " + line, flush=True)
            if not ok:
                raise Stop("main got docs while the gate ran (%s), and their checks FAILED on the train: "
                           "not merging #%d" % (", ".join(moved), n))
            git("fetch", "-q", "origin", "+refs/heads/main:refs/remotes/origin/main", cwd=root)
            if git("rev-parse", "origin/main", cwd=root).stdout.strip() != main:
                raise Stop("main moved again while its docs' checks ran, before #%d: run again" % n)
            said.append("main got docs while the gate ran (%s); their checks passed on the tree main ends at (%s)"
                        % (", ".join(moved), "; ".join(lines)))
        target = planned.get(n) or git("rev-parse", train + "^{tree}", cwd=root).stdout.strip()
        head = pr["headRefOid"]
        try:
            differ = plan_update(main, head, target, cwd=root)
        except Stop as e:
            raise Stop("#%d %s: not merging it" % (n, e))
        if differ is not None:
            if (now.get("headRepository") or {}).get("name") != repo.split("/")[1] or \
                    pr.get("headRepositoryOwner", {}).get("login") != repo.split("/")[0]:
                raise Stop("#%d needs main merged into its branch (%s), which is in another repository: "
                           "merge it by hand" % (n, ", ".join(differ)))
            head = update_commit(main, head, target, pr["headRefName"], differ, cwd=root)
            git("-c", "credential.helper=", "-c", "credential.helper=!gh auth git-credential",
                "push", "-q", "origin", "%s:refs/heads/%s" % (head, pr["headRefName"]), cwd=root)
            print("merge train: #%d: main merged into %s (%s), pushed at %s" % (
                n, pr["headRefName"], ", ".join(differ), head[:12]), flush=True)
            said.append("#%d: main merged into its branch first (%s), at %s" % (n, ", ".join(differ), head[:12]))
        for attempt in range(10):
            merged, said_now = gh_merge(n, head)
            if merged:
                break
            # GitHub takes a pushed head, and works out its mergeability, a
            # moment after the push: until then a merge at that head is refused
            if differ is None and "not mergeable" not in said_now.lower() and \
                    "head branch was modified" not in said_now.lower():
                raise Stop("gh pr merge %d: %s" % (n, said_now))
            time.sleep(6)
        else:
            raise Stop("gh pr merge %d: %s" % (n, said_now))
        for attempt in range(20):
            git("fetch", "-q", "origin", "+refs/heads/main:refs/remotes/origin/main", cwd=root)
            if git("rev-parse", "origin/main", cwd=root).stdout.strip() != main:
                break
            time.sleep(3)
        got = git("rev-parse", "origin/main^{tree}", cwd=root).stdout.strip()
        if got != target:
            raise Stop("#%d merged, but main's tree (%s) is not the train's (%s): look before merging more"
                       % (n, got[:12], target[:12]))
        print("merge train: #%d merged on GitHub; main %s, the tree the gate checked" % (
            n, git("rev-parse", "origin/main", cwd=root).stdout.strip()[:12]), flush=True)
        said.append("#%d merged on GitHub (main's tree the train's)" % n)
        want = target
        prev = train
    return said


# ---- the docs lane ---------------------------------------------------------------

def node22():
    """The first of NODES that is Node 22 or newer, or None"""
    for n in NODES:
        p = shutil.which(n)
        if not p:
            continue
        r = subprocess.run([p, "-p", "process.versions.node.split('.')[0]"], text=True, capture_output=True)
        if r.returncode == 0 and r.stdout.strip().isdigit() and int(r.stdout.strip()) >= 22:
            return p
    return None


def chrome():
    """The first of CHROMES there is, or None"""
    for c in CHROMES:
        p = shutil.which(c)
        if p:
            return p
    return None


def lane_checks(tree, files, log):
    """The checks the docs lane's list (this checkout's) names for files, run in tree: make
    with its rows' checks (portal's packages installed first for the
    Board's), node --check and py_compile on the changed files of each
    kind. A check whose tool is missing stops it first, saying how to get
    the tool. (ok, lines for the report)"""
    # the list of the checkout the train runs from, as docs_merge's refusal
    # reads it: the scratch tree's main may have none, or another
    checks = docs_lane.checks_for(files, ROOT / "tools" / "docs-lane.txt")
    env = {k: v for k, v in os.environ.items() if k not in SECRETS}
    node = None
    for c in checks:
        if c in ("check-board", "node-check"):
            node = node or node22()
            if not node:
                raise Stop("%s needs Node 22 or newer: brew install node, or put one first on PATH" % c)
        if c == "check-site-devices" and not chrome():
            raise Stop("check-site-devices needs Chrome: install Google Chrome")
    if node:
        env["PATH"] = os.path.dirname(node) + os.pathsep + env.get("PATH", "")
    if not checks:
        return True, ["no check reads these files"]
    ok, lines = True, []

    def step(what, cmd, cwd, out):
        t0 = time.time()
        rc = run_group(cmd, cwd, out, env=env, timeout=LANE_TIMEOUT)
        text = Path(out).read_text(errors="replace")
        # the Board's check skips (and passes) without Node 22 or its packages
        good = rc == 0 and "check-board: skipped" not in text
        said = "passed" if good else "FAILED%s, see %s" % (
            ", past its time limit (%d s)" % LANE_TIMEOUT if rc == TIMED_OUT else "", out)
        lines.append("%s: %s (%.0f s)" % (what, said, time.time() - t0))
        return good

    if "check-board" in checks:
        # the packages' own install scripts are not run: the lock pins them,
        # and a PR could change both
        ok = step("npm ci in portal/", [*NPM, "ci", "--ignore-scripts", "--no-audit", "--no-fund"], tree / "portal",
                  Path(str(log) + ".npm"))
    targets = [c for c in checks if c not in docs_lane.PSEUDO]
    if ok and targets:
        ok = step("make " + " ".join(targets), [*MAKE, *targets], tree, log)
    py = [f for f in files if f.endswith(".py") and (tree / f).is_file()]
    if ok and "py-compile" in checks and py:
        ok = step("py_compile on %d files" % len(py), [sys.executable, "-m", "py_compile", *py], tree,
                  Path(str(log) + ".py"))
    js = [f for f in files if f.endswith((".js", ".mjs", ".cjs")) and (tree / f).is_file()]
    for f in js if ok and "node-check" in checks else []:
        ok = step("node --check " + f, [node, "--check", f], tree, Path(str(log) + ".js"))
        if not ok:
            break
    return ok, lines


def docs_merge(n, dry_run):
    """PR n, of docs files alone, merged now: refused, every file named,
    when one is not docs; else, under the merge lock, its head merged onto
    main in a scratch worktree, lane_checks there, and main fetched again:
    moved, all of it again (three times at most); not, the PR merged on
    GitHub at that head (not with dry_run)"""
    root = ROOT
    lst = root / "tools" / "docs-lane.txt"
    pr = gh_json("pr", "view", str(n), "--json", "number,title,state,isDraft,baseRefName,headRefName,headRefOid")
    if pr["state"] != "OPEN":
        raise Stop("#%d is %s" % (n, pr["state"].lower()))
    if pr["baseRefName"] != "main":
        raise Stop("#%d is for %s, not main" % (n, pr["baseRefName"]))
    if pr["isDraft"] and not dry_run:
        raise Stop("#%d is a draft: mark it ready first" % n)
    ref = "refs/docs/%d" % n
    fetch = ("fetch", "-q", "origin", "+refs/heads/main:refs/remotes/origin/main", "+refs/pull/%d/head:%s" % (n, ref))
    tmp = Path(tempfile.mkdtemp(prefix="zyperos-docs-"))
    tree = tmp / "lane"
    try:
        git(*fetch, cwd=root)
        head = git("rev-parse", ref, cwd=root).stdout.strip()
        if head != pr["headRefOid"]:
            raise Stop("#%d moved while it was fetched; run again" % n)
        # a rename lists both its paths: a file moved out of src/ into docs/
        # takes a file away from the firmware
        files = [f for f in git("diff", "--name-only", "--no-renames", "origin/main..." + head,
                                cwd=root).stdout.splitlines() if f]
        if not files:
            raise Stop("#%d changes nothing against main" % n)
        firm = [f for f in files if not docs_lane.is_docs(f, lst)]
        if firm:
            raise Stop("#%d is not docs alone: %s (tools/docs-lane.txt); it goes on a train" % (n, ", ".join(firm)))
        KEPT.mkdir(parents=True, exist_ok=True)
        log = KEPT / ("docs-%d.log" % n)
        with contextlib.nullcontext() if dry_run else merge_lock("a docs merge of #%d" % n):
            for attempt in range(3):
                if attempt:
                    # main only: the PR's head stays the one fetched, checked and
                    # merged (gh pr merge --match-head-commit takes that one too)
                    git("fetch", "-q", "origin", "+refs/heads/main:refs/remotes/origin/main", cwd=root)
                main = git("rev-parse", "origin/main", cwd=root).stdout.strip()
                git("worktree", "add", "-q", "--detach", str(tree), main, cwd=root)
                r = git("merge", "-q", "--no-ff", "--no-edit", head, cwd=tree, check=False)
                if r.returncode:
                    raise Stop("#%d does not merge onto main (%s) cleanly: %s" % (n, main[:12], r.stdout + r.stderr))
                want = git("rev-parse", "HEAD^{tree}", cwd=tree).stdout.strip()
                print("merge train: #%d (docs) on main %s: %s" % (n, main[:12], ", ".join(files)), flush=True)
                ok, lines = lane_checks(tree, files, log)
                for line in lines:
                    print("merge train: #%d: %s" % (n, line), flush=True)
                if not ok:
                    raise Stop("#%d: the docs lane's checks FAILED; not merged" % n)
                git("worktree", "remove", "--force", str(tree), cwd=root)
                git("fetch", "-q", "origin", "+refs/heads/main:refs/remotes/origin/main", cwd=root)
                if git("rev-parse", "origin/main", cwd=root).stdout.strip() == main:
                    break
                print("merge train: #%d: main moved during the checks; again on the new main" % n, flush=True)
            else:
                raise Stop("#%d: main kept moving (three runs of the checks); run again" % n)
            if dry_run:
                print("merge train: #%d: the checks passed; not merged (--dry-run)" % n, flush=True)
                return
            now = gh_json("pr", "view", str(n), "--json", "number,title,state,isDraft,baseRefName,"
                          "headRefName,headRefOid")
            if now["state"] != "OPEN" or now["headRefOid"] != head:
                raise Stop("#%d is %s at %s, not open at the head checked (%s): run again" % (
                    n, now["state"].lower(), now["headRefOid"][:12], head[:12]))
            for attempt in range(10):
                merged, said = gh_merge(n, head)
                if merged:
                    break
                if "not mergeable" not in said.lower():
                    raise Stop("gh pr merge %d: %s" % (n, said))
                time.sleep(6)
            else:
                raise Stop("gh pr merge %d: %s" % (n, said))
            for attempt in range(20):
                git("fetch", "-q", "origin", "+refs/heads/main:refs/remotes/origin/main", cwd=root)
                if git("rev-parse", "origin/main", cwd=root).stdout.strip() != main:
                    break
                time.sleep(3)
            got = git("rev-parse", "origin/main^{tree}", cwd=root).stdout.strip()
            if got != want:
                raise Stop("#%d merged, but main's tree (%s) is not the one the checks passed (%s): look at main"
                           % (n, got[:12], want[:12]))
            print("merge train: #%d merged on GitHub (docs lane); main %s, the tree the checks passed" % (
                n, git("rev-parse", "origin/main", cwd=root).stdout.strip()[:12]), flush=True)
    finally:
        git("worktree", "remove", "--force", str(tree), cwd=root, check=False)
        git("update-ref", "-d", ref, cwd=root, check=False)
        shutil.rmtree(tmp, ignore_errors=True)


# ---- the train ------------------------------------------------------------------

def free_name(name):
    if git("rev-parse", "--verify", "-q", "refs/heads/" + name, check=False).returncode:
        return name
    for k in range(2, 100):
        if git("rev-parse", "--verify", "-q", "refs/heads/%s-%d" % (name, k), check=False).returncode:
            return "%s-%d" % (name, k)
    raise Stop("branches %s-2 to -99 are all taken: --name another" % name)


def main():
    global SLOT_WAIT
    ap = argparse.ArgumentParser(description=__doc__.split("\n")[0])
    ap.add_argument("prs", nargs="+", type=int, help="pull request numbers, in merge order")
    mode = ap.add_mutually_exclusive_group()
    mode.add_argument("--integrate-only", action="store_true",
                      help="the merges alone, the worktree kept and its path printed (a test card's tree)")
    mode.add_argument("--merge", action="store_true", help="after the gate, merge each PR on GitHub")
    mode.add_argument("--push", action="store_true", help="after the gate, push the train and open its pull request")
    mode.add_argument("--docs", action="store_true",
                      help="one PR of docs files alone (tools/docs-lane.txt): its checks, then merged, at any time")
    ap.add_argument("--dry-run", action="store_true", help="with --docs, the checks and no merge")
    ap.add_argument("--no-check", action="store_true", help="no gate")
    ap.add_argument("--no-docker", action="store_true", help="the gate without its Linux half")
    ap.add_argument("--halves-together", action="store_true",
                    help="the Linux half beside make check, on TRAIN_LINUX_CPUS (6) of the CPUs, not after it")
    ap.add_argument("--recheck", action="store_true", help="the gate even if these heads passed it on this main")
    ap.add_argument("--keep", action="store_true", help="keep the worktree")
    ap.add_argument("--name", help="the branch (train-<numbers>)")
    ap.add_argument("--base", default="main", help="the branch the train is for (main)")
    ap.add_argument("--small", type=int, default=SMALL, metavar="N",
                    help="with --merge, N PRs a train at most, the rest in trains after it (4)")
    ap.add_argument("--no-bisect", action="store_true",
                    help="a failed gate is not looked into PR by PR")
    ap.add_argument("--slot-wait", type=float, default=15.0, metavar="MIN",
                    help="stop after MIN minutes waiting for a check slot (15)")
    args = ap.parse_args()
    if args.dry_run and not args.docs:
        ap.error("--dry-run is for --docs")
    if args.docs and len(args.prs) != 1:
        ap.error("--docs takes one pull request")
    SLOT_WAIT = args.slot_wait * 60
    asked_keep = args.keep
    if args.integrate_only:
        args.no_check = args.keep = True
    if args.merge and args.no_check:
        ap.error("--merge merges only what the gate passed: no --no-check")
    if args.merge and args.base != "main":
        ap.error("--merge is for main")
    # Small trains: the first N now, the rest each in a train of its own
    # turn after (train_of_the_rest), so one PR's failure costs the PRs of
    # its own train, and they are found by the bisect in minutes
    OPTS[:] = (["--merge"] if args.merge else []) + (["--no-docker"] if args.no_docker else []) + \
        (["--halves-together"] if args.halves_together else []) + \
        (["--no-bisect"] if args.no_bisect else []) + ["--small", str(args.small), "--slot-wait",
                                                       "%g" % args.slot_wait, "--base", args.base]
    later = []
    if args.merge and args.small > 0 and len(args.prs) > args.small:
        later = args.prs[args.small:]
        args.prs = args.prs[:args.small]
        print("merge train: %d PRs: this train %s, then %s" % (
            len(args.prs) + len(later), " ".join("#%d" % n for n in args.prs),
            " ".join("#%d" % n for n in later)), flush=True)

    def stop(signum, frame):
        raise KeyboardInterrupt
    signal.signal(signal.SIGTERM, stop)
    signal.signal(signal.SIGHUP, stop)

    if args.docs:
        try:
            docs_merge(args.prs[0], args.dry_run)
            return 0
        except Stop as e:
            print("merge train: %s" % e, file=sys.stderr)
            return 1
        except KeyboardInterrupt:
            print("merge train: stopped", file=sys.stderr)
            return 130

    prs, tmp, tree, name, pushed, done, again = [], None, None, None, False, False, []
    try:
        name = free_name(args.name or "train-" + "-".join(str(n) for n in args.prs))
        repo = gh_json("repo", "view", "--json", "nameWithOwner")["nameWithOwner"]
        for n in args.prs:
            pr = gh_json("pr", "view", str(n), "--json",
                         "number,title,state,isDraft,baseRefName,headRefName,headRefOid,headRepositoryOwner")
            if pr["state"] != "OPEN":
                raise Stop("#%d is %s" % (n, pr["state"].lower()))
            if pr["baseRefName"] != args.base:
                raise Stop("#%d is for %s, not %s" % (n, pr["baseRefName"], args.base))
            if pr["isDraft"]:
                if args.merge:
                    raise Stop("#%d is a draft: mark it ready first" % n)
                print("merge train: #%d is a draft; it goes in anyway" % n)
            prs.append(pr)

        t0 = time.time()
        refs = ["+refs/heads/%s:refs/remotes/origin/%s" % (args.base, args.base)]
        refs += ["+refs/pull/%d/head:refs/train/%s/%d" % (pr["number"], name, pr["number"]) for pr in prs]
        print("merge train: fetching %s and %d heads" % (args.base, len(prs)), flush=True)
        git("fetch", "-q", "origin", *refs)
        for pr in prs:
            got = git("rev-parse", "refs/train/%s/%d" % (name, pr["number"])).stdout.strip()
            if got != pr["headRefOid"]:
                raise Stop("#%d moved while it was fetched; run again" % pr["number"])
        base = git("rev-parse", "origin/" + args.base).stdout.strip()

        tmp = Path(tempfile.mkdtemp(prefix="zyperos-train-"))
        tree = tmp / "train"
        git("worktree", "add", "-q", "-b", name, str(tree), base)
        after, notes = integrate(tree, prs, ["refs/train/%s/%d" % (name, pr["number"]) for pr in prs])
        head = git("rev-parse", "HEAD", cwd=tree).stdout.strip()
        tree_sha = git("rev-parse", "HEAD^{tree}", cwd=tree).stdout.strip()
        print("merge train: %d PRs merged in %.0f s; %s at %s" % (len(prs), time.time() - t0, name, head[:12]),
              flush=True)

        parts, verdict, together, wall = [], "not checked (--no-check)", False, None
        if not args.no_check:
            before = None if args.recheck else passed_before(base, prs)
            if before and before.get("tree") == tree_sha:
                print("merge train: these heads on this main passed the gate at %s; not run again "
                      "(--recheck runs it)" % before["when"], flush=True)
                parts = [(p["what"] + " (kept from %s)" % before["when"], p["ok"], p["s"], None)
                         for p in before["parts"]]
                together, wall = kept_stats(before)
                verdict = "pass"
            else:
                stats = {}
                files = git("diff", "--name-only", "--no-renames", base, head, cwd=tree).stdout.split()
                parts = gate(tree, tmp, name, not args.no_docker, args.halves_together, stats, files)
                together, wall = stats["together"], stats.get("wall")
                verdict = "pass" if all(ok for _, ok, _, _ in parts) else "FAIL"
        seen = register(name, parts) if verdict == "FAIL" else []
        report = keep(base, prs, name, tree_sha, notes + seen, parts, verdict, together=together, wall=wall)
        if verdict == "FAIL":
            args.keep = True
            for w, ok, _, log in parts:
                if not ok and log:
                    print("\n=== %s (%s) ===\n%s" % (w, log, tail(log)), file=sys.stderr)
            for line in seen:
                print("merge train: " + line, file=sys.stderr)
            # Which PR: each failed check on main with each PR alone. With
            # --merge, a train of the rest then runs from the start: the
            # whole gate again, nothing of this one's kept for it
            if len(prs) > 1 and not args.no_bisect:
                print("merge train: the failed checks on main with each PR alone", flush=True)
                said, bad = culprits(base, prs, name, tmp, parts)
                for line in said:
                    print("merge train:   " + line, flush=True)
                keep(base, prs, name, tree_sha, notes + seen + said, parts, verdict, together=together, wall=wall)
                rest = [p["number"] for p in prs if p["number"] not in bad]
                if args.merge and bad and rest:
                    print("merge train: left out %s; a train of the rest: %s" % (
                        " ".join("#%d" % n for n in bad), " ".join("#%d" % n for n in rest)), flush=True)
                    again.extend(rest)
            print("merge train: the gate FAILED; the train is in %s; report %s" % (tree, report), file=sys.stderr)
            return 1
        if parts:
            print("merge train: the gate passed: " + "; ".join("%s %.0f s" % (w, s) for w, _, s, _ in parts))

        if args.merge:
            merged = merge_on_github(prs, after, git("rev-parse", base + "^{tree}").stdout.strip(), repo, base)
            report = keep(base, prs, name, tree_sha, notes, parts, verdict, merged, together=together,
                          wall=wall)
            print("merge train: all %d merged; report %s" % (len(prs), report))
        elif args.push:
            git("-c", "credential.helper=", "-c", "credential.helper=!gh auth git-credential",
                "push", "-q", "origin", "HEAD:refs/heads/" + name, cwd=tree, capture=False)
            pushed = True
            body = ["Merges these pull requests onto `%s` together, in this order:" % args.base, ""]
            body += ["- #%d %s (head `%s`)" % (p["number"], p["title"], p["headRefOid"][:12]) for p in prs]
            body += ["", "Built with `tools/merge-train.py`: %s." % (
                "; ".join("%s %s" % (w, "passed" if ok else "failed") for w, ok, _, _ in parts) or verdict), "",
                "Merge it with a merge commit (`gh pr merge --merge`), not a squash or a rebase: "
                "then each pull request's own commits are in `%s`, and GitHub marks each one "
                "merged. A PR that got a new commit after this train was built is not in it." % args.base]
            title = "Merge train: " + ", ".join("#%d" % p["number"] for p in prs)
            r = subprocess.run(["gh", "pr", "create", "--base", args.base, "--head", name, "--title", title,
                                "--body", "\n".join(body)], cwd=ROOT, text=True, stdout=subprocess.PIPE)
            print("merge train: pushed %s at %s; its pull request: %s" % (name, head[:12], r.stdout.strip()))
        elif args.integrate_only:
            print("merge train: the integration is %s (branch %s at %s); report %s" % (tree, name, head[:12], report))
            print(tree)
        else:
            print("merge train: %s at %s, here only; report %s. --merge merges the PRs, --push opens "
                  "the train's own pull request" % (name, head[:12], report))
        done = True
        return 0
    except Stop as e:
        print("merge train: %s" % e, file=sys.stderr)
        return 1
    except KeyboardInterrupt:
        print("merge train: stopped", file=sys.stderr)
        return 130
    finally:
        for pr in prs:
            git("update-ref", "-d", "refs/train/%s/%d" % (name, pr["number"]), check=False)
        # An integration that stopped at a PR is nothing to build from
        if args.integrate_only and not done and not asked_keep:
            args.keep = False
        RERUN[:] = again + later
        if tree is not None:
            if args.keep:
                if not args.integrate_only:
                    print("merge train: the worktree is %s (git worktree remove %s when done)" % (tree, tree))
            else:
                git("worktree", "remove", "--force", str(tree), check=False)
                shutil.rmtree(tmp, ignore_errors=True)
                # Pushed, the branch is the remote's; failed, it is nothing
                if pushed or not done or args.merge:
                    git("branch", "-q", "-D", name, check=False)


def train_of_the_rest():
    """main(), and after a failed train with culprits found, a train of the
    rest (main() leaves their numbers in RERUN), as a new process: the gate
    from the start"""
    rc = main()
    if RERUN:
        return subprocess.call([sys.executable, "-u", __file__] + OPTS + [str(n) for n in RERUN])
    return rc


# The PRs a train of the rest takes (main() leaves them), and the options it
# runs with, this one's (but its name and --keep)
RERUN, OPTS = [], []

if __name__ == "__main__":
    sys.exit(train_of_the_rest())
