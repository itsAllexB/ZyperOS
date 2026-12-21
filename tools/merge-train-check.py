#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-only
"""tools/merge-train.py's merges, in a scratch repository of its own (no
GitHub, no network):

- two branches that each add a check to the Makefile's .PHONY and CHECKS
  lists and a row to docs/building.md's table, side by side as every such
  PR does, merge one after the other with both checks in both lists and
  both rows kept, each list's other names as they were
- a name added in the middle of a list, and one at a list's start
- a row added by one PR next to a row the other rewrote: both, the row as
  rewritten (the merge base says which side changed it)
- refused, the train stopped and the file named: a conflict in a rule's
  body made of plain words (not a list, though it looks like one), the same
  row written two ways, prose beside the rows, and a conflict in any other
  file
- after the merges, the table written again by tools/building-doc.py (a
  stand-in here that puts the rows in the names' order), in a commit of
  its own
- --merge's step on GitHub, played here: the second branch merged onto a
  main that has the first, as GitHub merges, would not land the train's
  tree; main merged into the branch with the train's tree does, and a
  difference outside the lists is refused
- the flake register: the checks a gate's logs say failed, each with its
  log's first FAIL line (a time limit's own words for one stopped there),
  from the preflight's, make check's and the Linux half's logs and the
  device compile; each put in the register with the train and the date;
  a check that failed before within 14 days said "SEEN BEFORE: root-fix
  required" with the earlier dates, one from longer ago or another check
  not
- a check slot waited for: who holds both said while waiting, and the train
  stopped at the wait's end, saying who held them; a free slot taken at once
- a failed train, PR by PR: the failed check run again on main alone and on
  main with each PR alone (a stand-in for the check here: a word in a file);
  the PR whose tree fails it named and left out; one main fails too, or one
  no PR fails alone, leaves out nothing
- fail fast: a make check that failed on the Mac ends the gate there, the
  Linux half not started and said not run
- the merge lock: a second merger waits while the first holds it, saying
  who holds it, and goes on once it is let go; a run that dies holding it
  frees it at once
- --docs: a PR that changes a file that is not docs (or renames one into
  docs) is refused, the file named, nothing run and nothing merged; a docs
  PR runs exactly its rows' checks and is merged once; main moving during
  the checks runs them again on the new main; --dry-run merges nothing; a
  check whose tool is missing (check-board with no Node 22) stops it,
  saying what it needs; the checks come from the train's own list, not the
  scratch tree's (main may not have it, or have another); the PR's head is
  pinned: one pushed during the checks is not what the next run merges;
  npm ci runs with --ignore-scripts, and no check sees GH_TOKEN,
  GITHUB_TOKEN, GH_ENTERPRISE_TOKEN or SSH_AUTH_SOCK
- a train that main moved under while its gate ran: by docs alone, it
  lands, main ending with the PR and the docs, the docs' checks run once;
  by a firmware file, it stops (it moved; run again); by docs that
  conflict with the train, it stops naming the file
- the halves at once (--halves-together): make check failing first stops
  the Linux half, whose part says "cut short: make check failed"; the
  Linux half failing first kills make check's process group, its part
  "cut short: the Linux half failed"; both passing take about the longer
  half, not the sum; make check gets CHECK_JOBS less the Linux half's CPUs
  (1 at least); tools/train-times.py gives each group's median wall time
  over its last passing trains, old records counted by their parts' sum
- after the review: a train main moved under by docs runs the docs'
  checks on the tree main ends at, and finds a conflict of any of its PRs
  with them before the first PR merges; rows the train joined do not
  conflict with main's docs; a lane step that runs too long fails and
  frees the lock; a record says the halves ran at once only when they
  did, and its wall time leaves out the wait for a slot; a half that was
  stopped is said cut short, never FAILED; containers are named only
  when the halves run at once, never twice the same

make check-mergetrain.
"""
import importlib.util
import os
from pathlib import Path
import re
import signal
import subprocess
import sys
import tempfile

ROOT = Path(__file__).resolve().parent.parent
fails = []


def check(ok, what):
    print(('ok   ' if ok else 'FAIL ') + what)
    if not ok:
        fails.append(what)


spec = importlib.util.spec_from_file_location('merge_train', ROOT / 'tools' / 'merge-train.py')
mt = importlib.util.module_from_spec(spec)
spec.loader.exec_module(mt)

MAKEFILE = """.PHONY: all clean check check-one check-two \\
        check-three check-four

# The lists are far apart in the real Makefile: so they are here, or git
# makes one hunk of both, which (holding a rule) is not joined
all: check

clean:
\t@true

CHECKS = check-one check-two \\
         check-three check-four

check-one:
\t@true
check-two:
\t@echo two
"""

DOC = """# Building

| | |
|---|---|
| `check-one` | the first |
| `check-two` | the second |
| `check-three` | the third |
| `check-four` | the fourth |

Prose after the table.
"""


# tools/building-doc.py's part here: the rows in the names' order
BUILDING_DOC = """import re
p = 'docs/building.md'
lines = open(p).read().split('\\n')
idx = [i for i, l in enumerate(lines) if l.startswith('| `')]
rows = sorted(lines[i] for i in idx)
for i, r in zip(idx, rows):
    lines[i] = r
open(p, 'w').write('\\n'.join(lines))
"""


def sh(cwd, *args):
    r = subprocess.run(args, cwd=cwd, text=True, capture_output=True)
    if r.returncode:
        raise SystemExit('%s: %s' % (' '.join(args), r.stderr))
    return r.stdout.strip()


def repo(tmp):
    d = tmp / 'repo'
    d.mkdir()
    sh(d, 'git', 'init', '-q', '-b', 'main')
    sh(d, 'git', 'config', 'user.name', 'train')
    sh(d, 'git', 'config', 'user.email', 'train@localhost')
    (d / 'docs').mkdir()
    (d / 'src').mkdir()
    (d / 'Makefile').write_text(MAKEFILE)
    (d / 'docs/building.md').write_text(DOC)
    (d / 'src/a.c').write_text('int a = 1;\n')
    (d / 'tools').mkdir()
    (d / 'tools/building-doc.py').write_text(BUILDING_DOC)
    sh(d, 'git', 'add', '-A')
    sh(d, 'git', 'commit', '-qm', 'base')
    return d


def branch(d, name, edits, base='main'):
    sh(d, 'git', 'checkout', '-q', '-b', name, base)
    for path, (old, new) in edits:
        p = d / path
        text = p.read_text()
        assert old in text, (path, old)
        p.write_text(text.replace(old, new, 1))
    sh(d, 'git', 'commit', '-qam', name)
    sh(d, 'git', 'checkout', '-q', 'main')
    return sh(d, 'git', 'rev-parse', name)


def adds(name, row, after):
    # Its rule beside another's, as a PR puts one: only the lists are side
    # by side (a rule at the same place in both is a hand's)
    return [
        ('Makefile', ('check-three check-four\n\n# The', 'check-three check-four %s\n\n# The' % name)),
        ('Makefile', ('         check-three check-four\n\n', '         check-three check-four %s\n\n' % name)),
        ('Makefile', (after, after + '%s:\n\t@true\n' % name)),
        ('docs/building.md', ('| `check-four` | the fourth |\n', '| `check-four` | the fourth |\n| `%s` | %s |\n'
                              % (name, row))),
    ]


def pr(n, ref):
    return {'number': n, 'title': 'pr %d' % n, 'headRefName': 'b%d' % n, 'headRefOid': ref,
            'headRepositoryOwner': {'login': 'me'}}


def train(d, tmp, refs, name):
    tree = tmp / name
    sh(d, 'git', 'worktree', 'add', '-q', '-b', name, str(tree), 'main')
    prs = [pr(k + 1, r) for k, r in enumerate(refs)]
    try:
        after, notes = mt.integrate(tree, prs, refs)
        return tree, after, None
    except mt.Stop as e:
        return tree, None, str(e)


def lists(text):
    return mt.make_lists(text)


LOG = """check-run: preflight: the 3 checks under 60 s; 1 left to make check: check-slow
ok   check-good              1.0 s
FAIL check-bad               0.4 s
FAIL check-hung            120.0 s  (waited 3 s for a slot)  (timed out after 120 s (usual 2 s))
FAIL check-quiet             0.1 s

=== check-bad (/tmp/t/build-native/check-logs/check-bad.log) ===
building...
ok   one part
FAIL: port/design.h is not src/design.h past its SPDX line and note:
FAIL: another

=== check-hung (/tmp/t/build-native/check-logs/check-hung.log) ===
the hang began

=== check-quiet (/tmp/t/build-native/check-logs/check-quiet.log) ===
make: *** [check-quiet] Error 2

4 checks in 120.4 s with 16 at a time; slowest: check-hung 120.0 s
3 preflight failures, each with its log:
"""


def flakes(tmp):
    log = tmp / 'preflight.log'
    log.write_text(LOG)
    got = mt.failures(log)
    check(list(got) == ['check-bad', 'check-hung', 'check-quiet'], f'failures: the failed checks in order ({list(got)})')
    check(got.get('check-bad') == 'FAIL: port/design.h is not src/design.h past its SPDX line and note:',
          'failures: its log\'s first FAIL line')
    check(got.get('check-hung') == 'timed out after 120 s (usual 2 s)', 'failures: a time limit\'s own words')
    check(got.get('check-quiet') == 'make: *** [check-quiet] Error 2', 'failures: no FAIL line, its last line')
    old = mt.KEPT, mt.FAILURES
    mt.KEPT, mt.FAILURES = tmp / 'kept', tmp / 'kept' / 'failures.tsv'
    try:
        linux = tmp / 'linux.log'
        linux.write_text('FAIL check-bad   2.0 s\n\n=== check-bad (x) ===\nFAIL: on Linux too\n\n'
                         'src/device/x.c:3:1: error: expected\n')
        parts = [('make preflight (macOS): 4 checks', False, 120.0, log),
                 ('check-linux in Ubuntu 24.04: make check', False, 9.0, linux),
                 ('devices in Ubuntu 24.04: make check-device-compile', False, 1.0, linux)]
        said = mt.register('train-1-2', parts, when='2026-12-01T10:00Z')
        rows = [l.split('\t') for l in mt.FAILURES.read_text().splitlines()]
        check(rows[0][0].startswith('#') and len(rows) == 6, f'register: a header and a row a failure ({len(rows)})')
        check(rows[1] == ['check-bad', '2026-12-01T10:00Z', 'train-1-2', 'macOS preflight',
                          'FAIL: port/design.h is not src/design.h past its SPDX line and note:'],
              f'register: check, date, train, where, its first FAIL line ({rows[1]})')
        check(['check-bad', 'Linux'] == [rows[4][0], rows[4][3]] and rows[5][0] == 'check-device-compile'
              and 'error: expected' in rows[5][4], 'register: the Linux half\'s and the device compile\'s too')
        check(said == [], f'register: a first failure is said as nothing more ({said})')
        said = mt.register('train-3', [('make check (macOS)', False, 1.0, log)], when='2026-12-10T08:00Z')
        bad = [l for l in said if ' check-bad ' in l]
        check(bad and bad[0].startswith('SEEN BEFORE: root-fix required') and '2026-12-01T10:00Z (train-1-2)' in bad[0],
              f'register: the second within 14 days SEEN BEFORE, with the first\'s date and train ({said[:1]})')
        said = mt.register('train-4', [('make check (macOS)', False, 1.0, log)], when='2026-12-20T08:00Z')
        hung = [l for l in said if ' check-hung ' in l]
        check(hung and '2026-12-10T08:00Z (train-3)' in hung[0] and '2026-12-01' not in hung[0],
              f'register: only the failures of the 14 days before count ({hung})')
        said = mt.register('train-5', [('make check (macOS)', False, 1.0, log)], when='2027-01-30T08:00Z')
        check(said == [], f'register: none of them within 14 days, nothing said ({said})')
    finally:
        mt.KEPT, mt.FAILURES = old


def slot_wait(tmp):
    import contextlib
    import io
    old = mt.SLOTS, mt.SLOT_WAIT, mt.SAY_EVERY, mt.POLL
    mt.SLOTS = [tmp / 'slot-1', tmp / 'slot-2']
    for k, slot in enumerate(mt.SLOTS):
        slot.mkdir()
        (slot / 'owner').write_text('a check that hangs %d\n' % k)
    mt.SLOT_WAIT, mt.SAY_EVERY, mt.POLL = 0.3, 0.1, 0.05
    out = io.StringIO()
    try:
        with contextlib.redirect_stdout(out):
            mt.take_slot('train-x', 'make check')
        check(False, 'a slot wait: the train stops at its end')
    except mt.Stop as e:
        check('a check that hangs 0' in str(e) and 'a check that hangs 1' in str(e),
              f'a slot wait: the train stops at its end, saying who holds both ({e})')
    finally:
        mt.SLOT_WAIT, mt.SAY_EVERY, mt.POLL = old[1:]
    check('waiting for a check slot' in out.getvalue() and 'a check that hangs 1' in out.getvalue(),
          'a slot wait: who holds them said while it waits')
    subprocess.call(['rm', '-rf', str(mt.SLOTS[1])])
    with contextlib.redirect_stdout(io.StringIO()):
        got = mt.take_slot('train-x', 'make check')
    check(got == mt.SLOTS[1], f'a slot wait: a free one taken at once ({got})')
    mt.give_slot(got)
    mt.SLOTS = old[0]


def fail_fast(tmp):
    import contextlib
    import io
    import types
    calls = []
    saved = {k: getattr(mt, k) for k in ('take_slot', 'give_slot', 'gblink_core', 'run_group', 'linux_half',
                                         'shutil', 'subprocess')}

    def run_group(cmd, cwd, log, **kw):
        Path(log).write_text('')
        return 0 if 'preflight' in cmd else 1

    def linux_half(tree, tmp, log):
        calls.append('linux')
        yield from ()
    mt.take_slot, mt.give_slot = (lambda name, what: None), (lambda slot: None)
    mt.gblink_core = lambda tree, tmp: ('Gambatte for check-gblink', True, 0.0, None)
    mt.run_group, mt.linux_half = run_group, linux_half
    mt.shutil = types.SimpleNamespace(which=lambda name: '/usr/local/bin/docker')
    mt.subprocess = types.SimpleNamespace(run=lambda *a, **k: types.SimpleNamespace(returncode=0))
    try:
        with contextlib.redirect_stdout(io.StringIO()):
            parts = mt.gate(tmp, tmp, 'train-x', True)
    finally:
        for k, v in saved.items():
            setattr(mt, k, v)
    check(calls == [], f'fail fast: the Linux half not run after make check failed ({calls})')
    check(parts[-1][0].startswith('the Linux half: not run') and parts[-1][1] is False,
          f'fail fast: the report says the Linux half was not run ({parts[-1][0]!r})')


def drawn_early(tmp):
    """English on every handheld (make check-i18n-drawn) right after the
    preflight, when the train changes a string or a shot; its failure stops
    the gate there"""
    import contextlib
    import io
    saved = {k: getattr(mt, k) for k in ('take_slot', 'give_slot', 'gblink_core', 'run_group')}
    ran = []
    drawn_rc = [0]

    def run_group(cmd, cwd, log, **kw):
        Path(log).write_text('')
        ran.append(' '.join(cmd))
        return drawn_rc[0] if 'check-i18n-drawn' in cmd else 0
    mt.take_slot, mt.give_slot = (lambda name, what: None), (lambda slot: None)
    mt.gblink_core = lambda tree, tmp: ('Gambatte for check-gblink', True, 0.0, None)
    mt.run_group = run_group

    def gate(files):
        ran.clear()
        with contextlib.redirect_stdout(io.StringIO()):
            return mt.gate(tmp, tmp, 'train-x', False, files=files)
    drawn = 'python3 tools/check-run.py check-i18n-drawn'
    try:
        for f in ('res/strings/devmode.txt', 'src/shots.c', 'tools/i18n-shots.py', 'tools/i18n-unshot.txt'):
            gate(['src/about_screen.c', f])
            check(drawn in ran and ran.index(drawn) == 1 and ran[-1] == 'make check',
                  f'drawn early: a train that changes {f} runs check-i18n-drawn after the preflight ({ran})')
        gate(['src/about_screen.c', 'docs/guide.md', 'res/strings.md'])
        check(drawn not in ran and ran[-1] == 'make check',
              f'drawn early: a train with no string or shot changed does not ({ran})')
        drawn_rc[0] = 1
        parts = gate(['res/strings/devmode.txt'])
        check('make check' not in ran and parts[-1][0].startswith('make check-i18n-drawn (macOS)')
              and parts[-1][1] is False,
              f'drawn early: its failure stops the gate before make check ({ran}, {parts[-1][0]!r})')
    finally:
        for k, v in saved.items():
            setattr(mt, k, v)


def merge_lock(tmp):
    import contextlib
    import io
    import time
    old = mt.MERGE_LOCK, mt.SAY_EVERY, mt.POLL
    mt.MERGE_LOCK, mt.SAY_EVERY, mt.POLL = tmp / 'merge.lock', 0.1, 0.05
    hold = ('import fcntl, sys, time\n'
            'f = open(sys.argv[1], "a+")\n'
            'fcntl.flock(f, fcntl.LOCK_EX)\n'
            'f.seek(0); f.truncate(); f.write("the train of #7 since now\\n"); f.flush()\n'
            'sys.stdout.write("held\\n"); sys.stdout.flush()\n'
            'time.sleep(float(sys.argv[2]))\n')
    try:
        child = subprocess.Popen([sys.executable, '-c', hold, str(mt.MERGE_LOCK), '1.0'], stdout=subprocess.PIPE, text=True)
        child.stdout.readline()
        out = io.StringIO()
        t0 = time.time()
        with contextlib.redirect_stdout(out):
            with mt.merge_lock('a docs merge of #9'):
                took = time.time() - t0
                held = mt.MERGE_LOCK.read_text()
        child.wait()
        check(took >= 0.5, f'the merge lock: the second merger waited for the first ({took:.2f} s)')
        check('the train of #7' in out.getvalue(), 'the merge lock: who holds it said while it waits')
        check(held.startswith('a docs merge of #9'), f'the merge lock: its holder written in it ({held!r})')
        child = subprocess.Popen([sys.executable, '-c', hold.replace('time.sleep(float(sys.argv[2]))', 'import os; os._exit(0)'),
                                  str(mt.MERGE_LOCK), '0'], stdout=subprocess.PIPE, text=True)
        child.stdout.readline()
        child.wait()
        t0 = time.time()
        with contextlib.redirect_stdout(io.StringIO()):
            with mt.merge_lock('after a crash'):
                took = time.time() - t0
        check(took < 1.0, f'the merge lock: a run that died holding it freed it at once ({took:.2f} s)')
    finally:
        mt.MERGE_LOCK, mt.SAY_EVERY, mt.POLL = old


DOCS_LIST = ('README.md\tcheck-bgm-tracks\n'
             'site/**\tcheck-blog\n'
             'portal/**\tcheck-board node-check\n'
             'docs/**\t-\n')
SECRETS = ('GH_TOKEN', 'GITHUB_TOKEN', 'GH_ENTERPRISE_TOKEN', 'SSH_AUTH_SOCK')
STUB_MAKE = """import os, subprocess, sys
here = os.path.dirname(os.path.abspath(__file__))
with open(os.path.join(here, 'made'), 'a') as f:
    f.write(' '.join(sys.argv[1:]) + '\\n')
if any(k in os.environ for k in %r):
    open(os.path.join(here, 'leaked'), 'a').write('make\\n')
r = subprocess.run(['git', 'rev-parse', 'HEAD^2'], capture_output=True, text=True)
if r.returncode == 0:
    open(os.path.join(here, 'checked-heads'), 'a').write(r.stdout)
r = subprocess.run(['git', 'rev-parse', 'HEAD^{tree}'], capture_output=True, text=True)
if r.returncode == 0:
    open(os.path.join(here, 'made-trees'), 'a').write(r.stdout)
if os.path.exists(os.path.join(here, 'hang')):
    import time
    time.sleep(30)
pr = os.path.join(here, 'move-pr')
if os.path.exists(pr):
    other, n = open(pr).read().split()
    os.remove(pr)
    for args in (['fetch', '-q', 'origin', '+refs/pull/%%s/head:refs/prmove' %% n], ['checkout', '-q', '--detach', 'refs/prmove'],
                 ['commit', '-q', '--allow-empty', '-m', 'pushed during the checks'],
                 ['push', '-q', 'origin', 'HEAD:refs/pull/%%s/head' %% n], ['checkout', '-q', 'main']):
        subprocess.run(['git', '-C', other] + args, check=True)
move = os.path.join(here, 'move-main')
if os.path.exists(move):
    other = open(move).read().strip()
    os.remove(move)
    for args in (['commit', '-q', '--allow-empty', '-m', 'moved'], ['push', '-q', 'origin', 'HEAD:main']):
        subprocess.run(['git', '-C', other] + args, check=True)
""" % (SECRETS,)
STUB_NPM = """#!/bin/sh
here=$(dirname "$0")
echo "$*" >> "$here/npm-args"
env | grep -E '^(GH_TOKEN|GITHUB_TOKEN|GH_ENTERPRISE_TOKEN|SSH_AUTH_SOCK)=' > /dev/null && echo npm >> "$here/leaked"
exit 0
"""
STUB_NODE = """#!/bin/sh
echo 22
"""


def docs_world(tmp, extra=None):
    """An origin, the clone the train runs from and another clone, PRs as
    refs/pull/N/head, a stub make that writes the targets it is given"""
    origin, root, other, bin_ = tmp / 'origin.git', tmp / 'root', tmp / 'other', tmp / 'bin'
    bin_.mkdir()
    (bin_ / 'make.py').write_text(STUB_MAKE)
    for name, text in (('npm', STUB_NPM), ('node', STUB_NODE)):
        (bin_ / name).write_text(text)
        (bin_ / name).chmod(0o755)
    sh(tmp, 'git', 'init', '-q', '--bare', '-b', 'main', str(origin))
    sh(tmp, 'git', 'clone', '-q', str(origin), str(root))
    for d in (root,):
        sh(d, 'git', 'config', 'user.name', 'train')
        sh(d, 'git', 'config', 'user.email', 'train@localhost')
    files = {'README.md': 'ZyperOS\n', 'src/a.c': 'int a = 1;\n', 'site/index.html': '<p>site</p>\n',
             'portal/x.js': 'export const x = 1;\n', 'docs/guide.md': 'The guide.\n',
             'tools/docs-lane.txt': DOCS_LIST}
    files.update(extra or {})
    for name, text in files.items():
        (root / name).parent.mkdir(parents=True, exist_ok=True)
        (root / name).write_text(text)
    sh(root, 'git', 'add', '-A')
    sh(root, 'git', 'commit', '-qm', 'base')
    sh(root, 'git', 'push', '-q', 'origin', 'main')
    sh(tmp, 'git', 'clone', '-q', str(origin), str(other))
    sh(other, 'git', 'config', 'user.name', 'other')
    sh(other, 'git', 'config', 'user.email', 'other@localhost')
    return origin, root, other, bin_


def docs_pr(root, n, edits, moves=()):
    """PR n: edits (path -> text) and moves (old, new) on main, pushed as
    refs/pull/n/head; its head"""
    sh(root, 'git', 'checkout', '-q', '-b', 'pr%d' % n, 'origin/main')
    for old, new in moves:
        (root / new).parent.mkdir(parents=True, exist_ok=True)
        sh(root, 'git', 'mv', old, new)
    if isinstance(edits, dict):
        for name, text in edits.items():
            (root / name).parent.mkdir(parents=True, exist_ok=True)
            (root / name).write_text(text)
    else:
        for name, (old, new) in edits:
            text = (root / name).read_text()
            assert old in text, (name, old)
            (root / name).write_text(text.replace(old, new, 1))
    sh(root, 'git', 'add', '-A')
    sh(root, 'git', 'commit', '-qm', 'pr %d' % n)
    sh(root, 'git', 'push', '-q', 'origin', 'HEAD:refs/pull/%d/head' % n)
    head = sh(root, 'git', 'rev-parse', 'HEAD')
    sh(root, 'git', 'checkout', '-q', '--detach', 'origin/main')
    return head


def docs_lane(tmp):
    import contextlib
    import io
    origin, root, other, bin_ = docs_world(tmp)
    heads, merged = {}, []

    def gh_json(*args):
        if args[:2] == ('pr', 'view'):
            n = int(args[2])
            return {'number': n, 'title': 'pr %d' % n, 'state': 'OPEN', 'isDraft': False, 'baseRefName': 'main',
                    'headRefName': 'pr%d' % n, 'headRefOid': heads[n]}
        raise AssertionError(args)

    def gh_merge(n, head):
        # as GitHub does: main gets the PR's head merged in
        merged.append((n, head))
        sh(other, 'git', 'fetch', '-q', 'origin', '+refs/heads/main:refs/remotes/origin/main',
           '+refs/pull/%d/head:refs/pr' % n)
        sh(other, 'git', 'checkout', '-q', '-B', 'main', 'origin/main')
        sh(other, 'git', 'merge', '-q', '--no-ff', '--no-edit', 'refs/pr')
        sh(other, 'git', 'push', '-q', 'origin', 'main')
        return True, ''

    def made():
        f = bin_ / 'made'
        out = f.read_text().splitlines() if f.exists() else []
        f.unlink(missing_ok=True)
        return out

    def run(n, dry_run=False):
        out = io.StringIO()
        try:
            with contextlib.redirect_stdout(out):
                mt.docs_merge(n, dry_run)
            return None, out.getvalue()
        except mt.Stop as e:
            return str(e), out.getvalue()

    old = mt.ROOT, mt.gh_json, mt.gh_merge, mt.MAKE, mt.NODES, mt.NPM
    mt.ROOT, mt.gh_json, mt.gh_merge, mt.MAKE = root, gh_json, gh_merge, [sys.executable, str(bin_ / 'make.py')]
    try:
        heads[8] = docs_pr(root, 8, {'README.md': 'ZyperOS!\n', 'src/a.c': 'int a = 2;\n'})
        err, _ = run(8)
        check(err is not None and 'src/a.c' in err and 'README.md' not in err,
              f'--docs: a PR with a file that is not docs is refused, the file named ({err})')
        check(made() == [] and merged == [], '--docs: and nothing run, nothing merged')
        heads[9] = docs_pr(root, 9, {}, moves=[('src/a.c', 'site/a.c')])
        err, _ = run(9)
        check(err is not None and 'src/a.c' in err, f'--docs: a file renamed out of src/ into site/ is refused ({err})')
        heads[7] = docs_pr(root, 7, {'README.md': 'ZyperOS, the README\n'})
        err, said = run(7)
        check(err is None, f'--docs: a README PR goes through ({err})')
        check(made() == ['check-bgm-tracks'], '--docs: make ran exactly its row\'s check')
        check(merged == [(7, heads[7])], f'--docs: and the PR merged once, at its head ({merged})')
        check('check-bgm-tracks' in said, '--docs: it says which checks ran')
        merged.clear()
        heads[11] = docs_pr(root, 11, {'site/index.html': '<p>the site</p>\n'})
        (bin_ / 'move-main').write_text(str(other))
        err, said = run(11)
        check(err is None and made() == ['check-blog', 'check-blog'],
              f'--docs: main moved during the checks: they ran again on the new main ({err})')
        check(merged == [(11, heads[11])], f'--docs: and the PR merged once ({merged})')
        merged.clear()
        heads[12] = docs_pr(root, 12, {'site/about.html': '<p>about</p>\n'})
        err, said = run(12, dry_run=True)
        check(err is None and made() == ['check-blog'] and merged == [],
              f'--docs --dry-run: the checks ran, nothing merged ({err}, {merged})')
        import time
        t0 = time.time()
        rc = mt.run_group(['sleep', '30'], tmp, tmp / 'to.log', timeout=1)
        check(rc != 0 and time.time() - t0 < 10, f'a step past its time limit is stopped and fails ({rc})')
        tlim = tmp / 'time-limit'
        tlim.mkdir()
        (bin_ / 'hang').write_text('')
        old_limit = mt.LANE_TIMEOUT
        mt.LANE_TIMEOUT = 1
        t0 = time.time()
        try:
            ok, lines = mt.lane_checks(tlim, ['README.md'], tmp / 'hang.log')
        finally:
            mt.LANE_TIMEOUT = old_limit
            (bin_ / 'hang').unlink()
        check(not ok and 'time limit' in ' '.join(lines) and time.time() - t0 < 15,
              f'a lane check past its time limit fails, saying so ({lines})')
        made()
        bare = tmp / 'bare-tree'
        bare.mkdir()
        try:
            ok, lines = mt.lane_checks(bare, ['README.md'], tmp / 'bare.log')
            check(ok and made() == ['check-bgm-tracks'],
                  f"--docs: the checks come from the train's list, the tree having none ({lines})")
        except (OSError, mt.Stop) as e:
            check(False, f"--docs: the checks come from the train's list, the tree having none ({e!r})")
        heads[14] = docs_pr(root, 14, {'site/pinned.html': '<p>pinned</p>\n'})
        (bin_ / 'checked-heads').unlink(missing_ok=True)
        (bin_ / 'move-pr').write_text('%s 14' % other)
        (bin_ / 'move-main').write_text(str(other))
        err, said = run(14)
        checked = (bin_ / 'checked-heads').read_text().split()
        check(err is None and checked == [heads[14], heads[14]],
              f"--docs: a head pushed during the checks is not merged; the next run checks the pinned head ({err}, {checked})")
        check(merged == [(14, heads[14])], f'--docs: and the PR merged at the pinned head ({merged})')
        made()
        merged.clear()
        for k in SECRETS:
            os.environ[k] = 'secret'
        mt.NPM, mt.NODES = [str(bin_ / 'npm')], [str(bin_ / 'node')]
        heads[13] = docs_pr(root, 13, {'portal/y.js': 'export const y = 1;\n'})
        err, said = run(13, dry_run=True)
        npm = (bin_ / 'npm-args').read_text() if (bin_ / 'npm-args').exists() else ''
        check(err is None and 'ci' in npm.split() and '--ignore-scripts' in npm.split(),
              f'--docs: npm ci runs with --ignore-scripts ({err}, {npm!r})')
        check(made() == ['check-board'], '--docs: and make runs the Board\'s check')
        check(not (bin_ / 'leaked').exists(),
              'no check sees GH_TOKEN, GITHUB_TOKEN, GH_ENTERPRISE_TOKEN or SSH_AUTH_SOCK')
        for k in SECRETS:
            os.environ.pop(k, None)
        heads[10] = docs_pr(root, 10, {'portal/x.js': 'export const x = 2;\n'})
        mt.NODES = [str(tmp / 'no-node-here')]
        err, _ = run(10)
        check(err is not None and 'needs Node' in err and made() == [] and merged == [],
              f'--docs: check-board with no Node 22 stops it, saying what it needs ({err})')
    finally:
        mt.ROOT, mt.gh_json, mt.gh_merge, mt.MAKE, mt.NODES, mt.NPM = old
        for k in SECRETS:
            os.environ.pop(k, None)


def train_moved(tmp):
    import contextlib
    import io
    origin, root, other, bin_ = docs_world(tmp, {'Makefile': MAKEFILE, 'docs/building.md': DOC,
                                                 'tools/building-doc.py': BUILDING_DOC})
    # the table as its generator writes it, so a train writes it again only
    # when its PRs change it
    sh(root, 'git', 'checkout', '-q', '--detach', 'origin/main')
    subprocess.run([sys.executable, 'tools/building-doc.py', '--write'], cwd=root, check=True,
                   capture_output=True)
    if sh(root, 'git', 'status', '--porcelain'):
        sh(root, 'git', 'commit', '-qam', 'the table as written')
        sh(root, 'git', 'push', '-q', 'origin', 'HEAD:main')
    heads, merged = {}, []

    def gh_json(*args):
        if args[:2] == ('pr', 'view'):
            n = int(args[2])
            return {'number': n, 'title': 'pr %d' % n, 'state': 'OPEN', 'headRefName': 'pr%d' % n,
                    'headRefOid': heads[n], 'headRepository': {'name': 'repo'}}
        raise AssertionError(args)

    def gh_merge(n, head):
        # as GitHub does: the head asked for (a branch updated with main's
        # merge included) merged into main
        merged.append((n, head))
        sh(other, 'git', 'fetch', '-q', 'origin', '+refs/heads/*:refs/remotes/origin/*',
           '+refs/pull/%d/head:refs/pr' % n)
        sh(other, 'git', 'checkout', '-q', '-B', 'main', 'origin/main')
        sh(other, 'git', 'merge', '-q', '--no-ff', '--no-edit', head)
        sh(other, 'git', 'push', '-q', 'origin', 'main')
        return True, ''

    def main_gets(edits):
        sh(other, 'git', 'fetch', '-q', 'origin', '+refs/heads/main:refs/remotes/origin/main')
        sh(other, 'git', 'checkout', '-q', '-B', 'main', 'origin/main')
        for name, text in edits.items():
            (other / name).parent.mkdir(parents=True, exist_ok=True)
            (other / name).write_text(text)
        sh(other, 'git', 'add', '-A')
        sh(other, 'git', 'commit', '-qm', 'main moves')
        sh(other, 'git', 'push', '-q', 'origin', 'main')

    def ride(n, edits, moves, more=None):
        """PR n's train (and more's: {n: edits}) gated on main, main moved by
        moves meanwhile, then merged"""
        sh(root, 'git', 'fetch', '-q', 'origin', '+refs/heads/main:refs/remotes/origin/main')
        prs = []
        for k, e in [(n, edits)] + sorted((more or {}).items()):
            heads[k] = docs_pr(root, k, e)
            prs.append({'number': k, 'title': 'pr %d' % k, 'headRefName': 'pr%d' % k, 'headRefOid': heads[k],
                        'headRepositoryOwner': {'login': 'me'}})
        base = sh(root, 'git', 'rev-parse', 'origin/main')
        tree = tmp / ('train-%d' % n)
        sh(root, 'git', 'worktree', 'add', '-q', '--detach', str(tree), base)
        with contextlib.redirect_stdout(io.StringIO()):
            after, _ = mt.integrate(tree, prs, [p['headRefOid'] for p in prs])
        main_gets(moves)
        try:
            with contextlib.redirect_stdout(io.StringIO()):
                mt.merge_on_github(prs, after, sh(root, 'git', 'rev-parse', base + '^{tree}'), 'me/repo', base)
            return None
        except mt.Stop as e:
            return str(e)

    def made():
        f = bin_ / 'made'
        out = f.read_text().splitlines() if f.exists() else []
        f.unlink(missing_ok=True)
        return out

    def on_main(path):
        sh(other, 'git', 'fetch', '-q', 'origin', '+refs/heads/main:refs/remotes/origin/main')
        return sh(other, 'git', 'show', 'origin/main:' + path)

    old = mt.ROOT, mt.gh_json, mt.gh_merge, mt.MAKE
    mt.ROOT, mt.gh_json, mt.gh_merge, mt.MAKE = root, gh_json, gh_merge, [sys.executable, str(bin_ / 'make.py')]
    try:
        err = ride(21, {'src/a.c': 'int a = 21;\n'}, {'README.md': 'ZyperOS, moved\n'})
        check(err is None and merged == [(21, heads[21])],
              f'a train main moved under by docs alone lands ({err}, {merged})')
        check(on_main('src/a.c') == 'int a = 21;' and on_main('README.md') == 'ZyperOS, moved',
              'and main ends with the PR and the docs')
        check(made() == ['check-bgm-tracks'], "and the docs' checks ran once")
        merged.clear()
        err = ride(22, {'site/index.html': '<p>22</p>\n'}, {'src/a.c': 'int a = 0;\n'})
        check(err is not None and 'it moved; run again' in err and merged == [],
              f'a train main moved under by a firmware file stops ({err})')
        merged.clear()
        err = ride(24, {'src/a.c': 'int a = 24;\n'}, {'docs/guide.md': 'The guide, moved.\n'},
                   more={25: {'src/b.c': 'int b = 25;\n'}})
        check(err is None and merged == [(24, heads[24]), (25, heads[25])],
              f'a two-PR train main moved under by docs alone lands both ({err}, {merged})')
        check(on_main('src/a.c') == 'int a = 24;' and on_main('src/b.c') == 'int b = 25;' and
              on_main('docs/guide.md') == 'The guide, moved.', 'and main ends with both PRs and the docs')
        merged.clear()
        (bin_ / 'made-trees').unlink(missing_ok=True)
        err = ride(41, {'src/a.c': 'int a = 41;\n'}, {'README.md': 'ZyperOS, 41\n'}, more={42: {'src/b.c': 'int b = 42;\n'}})
        trees = (bin_ / 'made-trees').read_text().split() if (bin_ / 'made-trees').exists() else []
        final = sh(other, 'git', 'rev-parse', 'origin/main^{tree}') if err is None else None
        check(err is None and final in trees,
              f"a two-PR train main moved under by docs: the docs' checks ran on the tree main ends at ({err}, {trees}, {final})")
        made()
        merged.clear()
        err = ride(43, {'src/a.c': 'int a = 43;\n'}, {'README.md': 'ZyperOS, the docs 43\n'},
                   more={44: {'README.md': 'ZyperOS, the train 44\n'}})
        check(err is not None and 'README.md' in err and merged == [],
              f"a conflict of the train's second PR with main's docs stops it before any PR merges ({err}, {merged})")
        made()
        merged.clear()
        err = ride(45, adds('check-alpha', "alpha's row", 'check-one:\n\t@true\n'), {'README.md': 'ZyperOS, 45\n'},
                   more={46: adds('check-beta', "beta's row", 'check-two:\n\t@echo two\n')})
        check(err is None and [n for n, _ in merged] == [45, 46],
              f'two PRs whose rows the train joined land over main\'s docs ({err}, {merged})')
        check('check-alpha:' in on_main('Makefile') and 'check-beta:' in on_main('Makefile') and
              on_main('README.md') == 'ZyperOS, 45', 'and main has both rules and the docs')
        made()
        merged.clear()
        err = ride(23, {'README.md': 'ZyperOS, the train\n'}, {'README.md': 'ZyperOS, the docs\n'})
        check(err is not None and 'README.md' in err and merged == [],
              f'a train whose docs conflict with main\'s new docs stops, naming the file ({err})')
        made()
    finally:
        mt.ROOT, mt.gh_json, mt.gh_merge, mt.MAKE = old


def halves(tmp):
    import contextlib
    import io
    import threading
    import time
    ev = threading.Event()

    def mac_fails():
        time.sleep(0.1)
        return [('make check (macOS)', False, 0.1, None)]

    def linux_waits():
        t0 = time.time()
        ev.wait(3)
        return [('linux-build in Ubuntu 24.04', False, time.time() - t0, None)]

    t0 = time.time()
    with contextlib.redirect_stdout(io.StringIO()):
        mac, linux = mt.both_halves(mac_fails, linux_waits, lambda: None, ev.set)
    took = time.time() - t0
    check(not mac[0][1] and len(linux) == 1 and not linux[0][1] and 'cut short: make check failed' in linux[0][0]
          and took < 1.5, f'halves: make check failing first stops the Linux half, "cut short" ({linux}, {took:.2f} s)')
    holder = {}

    def mac_runs():
        rc = mt.run_group(['sleep', '30'], tmp, tmp / 'mac.log', on_start=lambda p: holder.update(p=p))
        return [('make check (macOS)', rc == 0, 0.0, None)]

    def linux_fails():
        time.sleep(0.2)
        return [('linux-build in Ubuntu 24.04', False, 0.2, None)]

    def stop_mac():
        os.killpg(holder['p'].pid, signal.SIGTERM)

    t0 = time.time()
    with contextlib.redirect_stdout(io.StringIO()):
        mac, linux = mt.both_halves(mac_runs, linux_fails, stop_mac, lambda: None)
    took = time.time() - t0
    check(len(mac) == 1 and not mac[0][1] and 'cut short: the Linux half failed' in mac[0][0] and took < 8,
          f"halves: the Linux half failing first kills make check's group, \"cut short\" ({mac}, {took:.2f} s)")

    def ok_after(what, s):
        def run():
            time.sleep(s)
            return [(what, True, s, None)]
        return run

    t0 = time.time()
    with contextlib.redirect_stdout(io.StringIO()):
        mac, linux = mt.both_halves(ok_after('make check (macOS)', 0.4), ok_after('linux-build', 0.5),
                                    lambda: None, lambda: None)
    took = time.time() - t0
    check(mac[0][1] and linux[0][1] and took < 0.8,
          f'halves: both passing take about the longer half, not the sum ({took:.2f} s)')
    check(mt.mac_jobs('16', 6) == '10' and mt.mac_jobs('4', 6) == '1' and
          mt.mac_jobs(None, 6) == str(max(1, (os.cpu_count() or 1) - 6)),
          'halves: make check gets CHECK_JOBS less the Linux half\'s CPUs, 1 at least')
    spec = importlib.util.spec_from_file_location('train_times', ROOT / 'tools' / 'train-times.py')
    tt = importlib.util.module_from_spec(spec)
    spec.loader.exec_module(tt)
    kept = tmp / 'train-times'
    kept.mkdir()
    import json
    recs = [('a', 'pass', None, [100, 200], None), ('b', 'pass', None, [100, 300], None),
            ('c', 'FAIL', None, [50], None), ('d', 'pass', True, [400, 300], 450),
            ('e', 'pass', True, [400, 300], 350)]
    for k, (name, verdict, together, ss, wall) in enumerate(recs):
        rec = {'name': name, 'verdict': verdict, 'when': '2026-12-%02d 10:00' % (k + 1),
               'parts': [{'what': 'x', 'ok': True, 's': x} for x in ss]}
        if together is not None:
            rec['halves_together'] = together
        if wall is not None:
            rec['wall'] = wall
        (kept / ('%s.json' % name)).write_text(json.dumps(rec))
    got = tt.medians(kept, 10)
    check(got == {False: (350.0, 2), True: (400.0, 2)},
          f'train-times: the median wall per group, passing trains only, old ones by their sum ({got})')


def honest_records(tmp):
    import contextlib
    import io
    import threading
    import time
    import types
    saved = {k: getattr(mt, k) for k in ('take_slot', 'give_slot', 'gblink_core', 'run_group', 'linux_half',
                                         'shutil', 'subprocess', 'KEPT')}

    def run_group(cmd, cwd, log, **kw):
        Path(log).write_text('')
        return 0

    def take_slot(name, what):
        time.sleep(0.5)

    mt.take_slot, mt.give_slot = take_slot, (lambda slot: None)
    mt.gblink_core = lambda tree, tmp: ('Gambatte for check-gblink', True, 0.0, None)
    mt.run_group, mt.linux_half = run_group, (lambda *a, **k: iter(()))
    mt.shutil = types.SimpleNamespace(which=lambda name: '/usr/local/bin/docker')
    mt.subprocess = types.SimpleNamespace(run=lambda *a, **k: types.SimpleNamespace(returncode=0))
    try:
        stats = {}
        with contextlib.redirect_stdout(io.StringIO()):
            mt.gate(tmp, tmp, 'train-y', False, True, stats=stats)
        check(stats.get('together') is False, f'a record says the halves ran at once only if they did: no Docker ({stats})')
        check(stats.get('wall') is not None and stats['wall'] < 0.5, f"a gate's wall time leaves out the slot's wait ({stats})")
        stats = {}
        with contextlib.redirect_stdout(io.StringIO()):
            mt.gate(tmp, tmp, 'train-y', True, True, stats=stats)
        check(stats.get('together') is True, f'and says so when they did ({stats})')
        check(mt.kept_stats({'halves_together': True, 'wall': 300}) == (True, 300) and
              mt.kept_stats({}) == (False, None), "a gate's kept record keeps its own way and wall time")
        mt.KEPT = tmp / 'kept-honest'
        report = mt.keep('b' * 40, [{'number': 1, 'headRefOid': 'c' * 40}], 'train-z', 'd' * 40, [],
                         [('make check (macOS): cut short: the Linux half failed', False, 12.0, None)], 'FAIL')
        line = [l for l in Path(report).read_text().splitlines() if 'cut short' in l]
        check(line and 'FAILED' not in line[0], f"a stopped half's report line says cut short, not FAILED ({line})")
        mt.run_group = lambda cmd, cwd, log, **kw: (Path(log).write_text(''), 1)[1]
        ev = threading.Event()
        ev.set()
        out = io.StringIO()
        with contextlib.redirect_stdout(out):
            mt.mac_half(tmp, tmp, None, None, stopped=ev)
        check('cut short' in out.getvalue() and 'FAILED' not in out.getvalue(),
              f'a stopped make check says cut short, not FAILED ({out.getvalue()!r})')
        mt.linux_half = lambda *a, **k: iter([('linux-build', 'make x', 137, 5.0)])
        st = mt.LinuxStop()
        st.event.set()
        out = io.StringIO()
        with contextlib.redirect_stdout(out):
            mt.linux_parts(tmp, tmp, None, st)
        check('cut short' in out.getvalue() and 'FAILED' not in out.getvalue(),
              f'a stopped Linux half says cut short, not FAILED ({out.getvalue()!r})')
    finally:
        for k, v in saved.items():
            setattr(mt, k, v)
    st = mt.LinuxStop()
    a, b = mt.container_name(0, st), mt.container_name(0, st)
    check(mt.container_name(0, None) is None and a != b and a.startswith('zyperos-train-'),
          f'containers are named only when the halves run at once, never twice the same ({a}, {b})')


def bisect(tmp):
    d = tmp / 'bisect'
    d.mkdir()
    d = repo(d)
    one = branch(d, 'one', [('src/a.c', ('int a = 1;', 'int a = 2;'))])
    two = branch(d, 'two', [('docs/building.md', ('Prose after the table.', 'Prose after the table. BAD'))])
    base = sh(d, 'git', 'rev-parse', 'main')
    prs = [pr(1, one), pr(2, two)]
    for n, ref in ((1, one), (2, two)):
        sh(d, 'git', 'update-ref', 'refs/train/t/%d' % n, ref)
    log = tmp / 'bisect.log'
    log.write_text('FAIL check-x               1.0 s\n\n=== check-x (x.log) ===\nFAIL: a word\n')
    parts = [('make check (macOS): 2 checks', False, 1.0, log)]
    old = mt.ROOT, mt.run_checks
    mt.ROOT = d
    try:
        # The check, stood in: it fails where the word is, and on main too
        # when main_fails
        main_fails = [False]
        mt.run_checks = lambda tree, tmp_, checks, where: (
            {c: main_fails[0] or 'BAD' in (tree / 'docs/building.md').read_text() for c in checks}, None)
        said, bad = mt.culprits(base, prs, 't', tmp, parts)
        check(bad == [2] and any('check-x (macOS) fails with #2 alone' in l for l in said),
              f'bisect: the PR whose tree fails the check named ({said})')
        check(not [w for w in sh(d, 'git', 'worktree', 'list').splitlines() if 'alone-' in w],
              'bisect: its trees gone after')
        main_fails[0] = True
        said, bad = mt.culprits(base, prs, 't', tmp, parts)
        check(bad == [] and any('fails on main alone too' in l for l in said),
              f'bisect: a check main fails too leaves out nothing ({said})')
        main_fails[0] = False
        mt.run_checks = lambda tree, tmp_, checks, where: ({c: False for c in checks}, None)
        said, bad = mt.culprits(base, prs, 't', tmp, parts)
        check(bad == [] and any('a flake, or two PRs together' in l for l in said),
              f'bisect: a check no PR fails alone leaves out nothing ({said})')
    finally:
        mt.ROOT, mt.run_checks = old


def main():
    tmp = Path(tempfile.mkdtemp(prefix='zyperos-mergetrain-'))
    # never the real merge lock: a train that holds it would hold these up
    mt.MERGE_LOCK = tmp / 'merge.lock'
    try:
        flakes(tmp)
        slot_wait(tmp)
        bisect(tmp)
        fail_fast(tmp)
        (tmp / 'drawn').mkdir()
        drawn_early(tmp / 'drawn')
        merge_lock(tmp)
        docs_lane(tmp)
        (tmp / 'moved').mkdir()
        train_moved(tmp / 'moved')
        halves(tmp)
        honest_records(tmp)
        d = repo(tmp)
        a = branch(d, 'alpha', adds('check-alpha', 'alpha\'s row', 'check-one:\n\t@true\n'))
        b = branch(d, 'beta', adds('check-beta', 'beta\'s row', 'check-two:\n\t@echo two\n'))
        tree, after, err = train(d, tmp, [a, b], 'train-ab')
        check(err is None, f'two PRs that each add a check merge: {err}')
        if err is None:
            mk = (tree / 'Makefile').read_text()
            got = lists(mk)
            want = {'check-one', 'check-two', 'check-three', 'check-four', 'check-alpha', 'check-beta'}
            check(got['checks'] == want, f'CHECKS has both, and the rest: {sorted(got["checks"])}')
            check(got['phony'] == want | {'all', 'clean', 'check'}, f'.PHONY has both, and the rest')
            check('check-alpha:\n' in mk and 'check-beta:\n' in mk, 'both rules are there')
            check('<<<<<<<' not in mk and '>>>>>>>' not in mk, 'no conflict marker left in the Makefile')
            doc = (tree / 'docs/building.md').read_text()
            check('| `check-alpha` | alpha\'s row |' in doc and '| `check-beta` | beta\'s row |' in doc,
                  'docs/building.md keeps both rows')
            check(doc.count('| `check-four` |') == 1 and 'Prose after the table.' in doc and '<<<<<<<' not in doc,
                  'and every other line once')
            names = re.findall(r'^\| `([\w-]+)`', doc, re.M)
            check(names == sorted(names), f'and the rows in the names\' order after the merges ({names})')
            log = sh(tree, 'git', 'log', '--format=%s', '-3').splitlines()
            check(log[0].startswith('Write the generated files again') and log[1].startswith('Merge pull request #2')
                  and log[2].startswith('Merge pull request #1'),
                  f'each PR a merge commit of its own, the table written again in one after them ({log})')

            # GitHub's half of --merge: main with alpha merged, then beta
            sh(d, 'git', 'checkout', '-q', 'main')
            sh(d, 'git', 'merge', '-q', '--no-ff', '-m', 'Merge pull request #1', a)
            main1 = sh(d, 'git', 'rev-parse', 'main')
            t1 = sh(d, 'git', 'rev-parse', after[0] + '^{tree}')
            check(sh(d, 'git', 'rev-parse', 'main^{tree}') == t1, 'the first PR merged on main is the train\'s tree')
            target = sh(d, 'git', 'rev-parse', after[1] + '^{tree}')
            differ = mt.plan_update(main1, b, target, cwd=d)
            check(differ == ['Makefile', 'docs/building.md'],
                  f'the second, merged as it is, would not land the train\'s tree: {differ}')
            u = mt.update_commit(main1, b, target, 'beta', differ, cwd=d)
            check(sh(d, 'git', 'rev-parse', u + '^1') == b and sh(d, 'git', 'rev-parse', u + '^2') == main1,
                  'main merged into the branch: its head first, then main')
            check(mt.plan_update(main1, u, target, cwd=d) is None,
                  'with main merged into it, it lands the train\'s tree')
            stray = branch(d, 'stray', [('src/a.c', ('int a = 1;', 'int a = 2;'))])
            try:
                mt.plan_update(main1, stray, target, cwd=d)
                check(False, 'a difference outside the lists is refused')
            except mt.Stop as e:
                check('src/a.c' in str(e), f'a difference outside the lists is refused ({e})')

        # The rest from the first commit again
        sh(d, 'git', 'checkout', '-q', 'main')
        sh(d, 'git', 'reset', '-q', '--hard', sh(d, 'git', 'rev-list', '--max-parents=0', 'main'))

        # A name in the middle and one at the start of a list
        mid = branch(d, 'mid', [('Makefile', ('CHECKS = check-one check-two', 'CHECKS = check-one check-mid check-two'))],
                     base=sh(d, 'git', 'rev-list', '--max-parents=0', 'main'))
        first = branch(d, 'first', [('Makefile', ('CHECKS = check-one', 'CHECKS = check-first check-one'))],
                       base=sh(d, 'git', 'rev-list', '--max-parents=0', 'main'))
        tree, _, err = train(d, tmp, [mid, first], 'train-mf')
        got = lists((tree / 'Makefile').read_text())['checks'] if err is None else set()
        check(err is None and got == {'check-mid', 'check-first', 'check-one', 'check-two', 'check-three', 'check-four'},
              f'a name in the middle and one at the start: both kept ({err or sorted(got)})')

        # A row added beside one the other PR rewrote (#426 and #430,
        # 2026-11-21: check-pico8-quit's row before check-pico8-mp4's, whose
        # words #430 changed)
        root = sh(d, 'git', 'rev-list', '--max-parents=0', 'main')
        added = branch(d, 'added', [('docs/building.md', ('| `check-two` |', '| `check-new` | a new one |\n| `check-two` |'))],
                       base=root)
        edited = branch(d, 'edited', [('docs/building.md', ('the second |', 'the second, said better |'))], base=root)
        tree, _, err = train(d, tmp, [added, edited], 'train-ae')
        doc = (tree / 'docs/building.md').read_text() if err is None else ''
        check(err is None and '| `check-new` | a new one |' in doc and '| `check-two` | the second, said better |' in doc
              and 'the second |' not in doc,
              f'a row added beside one the other rewrote: both, the row as rewritten ({err})')

        # Refused
        cases = [
            ('a rule\'s body of plain words', 'Makefile',
             [('Makefile', ('\t@true\ncheck-two', '\ttrue one\ncheck-two'))],
             [('Makefile', ('\t@true\ncheck-two', '\ttrue two\ncheck-two'))]),
            ('the same row written two ways', 'docs/building.md',
             [('docs/building.md', ('the second |', 'the second, one way |'))],
             [('docs/building.md', ('the second |', 'the second, another |'))]),
            ('prose beside the rows', 'docs/building.md',
             [('docs/building.md', ('Prose after the table.', 'Prose, one way.'))],
             [('docs/building.md', ('Prose after the table.', 'Prose, another.'))]),
            ('any other file', 'src/a.c',
             [('src/a.c', ('int a = 1;', 'int a = 3;'))],
             [('src/a.c', ('int a = 1;', 'int a = 4;'))]),
        ]
        for k, (what, path, one, two) in enumerate(cases):
            x = branch(d, 'x%d' % k, one, base=root)
            y = branch(d, 'y%d' % k, two, base=root)
            tree, _, err = train(d, tmp, [x, y], 'train-x%d' % k)
            check(err is not None and path in err and '#2' in err,
                  f'refused: {what}, the train stopped at the second PR, {path} named ({err})')
            status = sh(tree, 'git', 'status', '--porcelain')
            check(status == '', f'and the train left as it was before that PR ({status!r})')
    finally:
        subprocess.call(['rm', '-rf', str(tmp)])
    print(f'check-mergetrain: {"all passed" if not fails else f"{len(fails)} FAILED"}')
    return 1 if fails else 0


if __name__ == '__main__':
    sys.exit(main())
