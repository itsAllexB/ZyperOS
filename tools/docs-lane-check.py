#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-only
"""tools/docs_lane.py on a list and a tree of its own (no make, no network):

- a path is docs when a row's glob takes it and no "not" line does: the
  README and a site page are, a source file is not, and docs/building.md
  is not though docs/** takes it
- the checks for some files are the union of their rows' checks, sorted;
  a file that is not docs stops it, named
- a reader: a tool that names a docs path in its code is one; one that
  names it only in a comment (a line's own or one at its end) or a
  docstring is not; the scripts a row's
  own check runs are not; a tool an "allow" line names is not; a file
  that is docs itself (the site's own build script) is not
- readers anywhere in the repository's tracked files (a C file too), and
  in every form a path takes: from the root, after ./ or ../, after a
  root ($ROOT/, $(TOP)/, an f-string's {ROOT}/), as a quoted folder
  ("site", ROOT / "site") or its parts ("res", "readme"); a big text
  file and one that is not UTF-8 are read too; a binary file, a URL and
  a folder of the same name under another (out/site/) are not readers;
  nor are prose (Markdown, a README, NOTICE), a comment in any language
  (#, //, <!-- -->), a patch (its paths are its project's), .gitignore, a
  folder's name as a plain word ("site" in a C list, a dict's 'site' key)
  and a folder that is no docs though its parent is (site/releases)
- a tool that lists files by a pattern (git ls-files '*.py', ROOT's
  rglob('*.py')) reads every docs file the pattern takes, unless its
  check is on their row, and one that lists them all (git ls-files, -z)
  reads every one; one whose pattern takes no docs file does not,
  nor one whose listing is of another folder ((ROOT / 'src').rglob)
- a row whose checks are "-" is docs that no check reads
- a check the list names must be a make target the Makefile or mk/ has

make check-docs-lane.
"""
import importlib.util
from pathlib import Path
import subprocess
import sys
import tempfile

ROOT = Path(__file__).resolve().parent.parent
fails = []


def check(ok, what):
    print(('ok   ' if ok else 'FAIL ') + what)
    if not ok:
        fails.append(what)


spec = importlib.util.spec_from_file_location('docs_lane', ROOT / 'tools' / 'docs_lane.py')
dl = importlib.util.module_from_spec(spec)
spec.loader.exec_module(dl)


def tree(tmp):
    """A repository's worth of files: a list, a Makefile, checks, tools"""
    files = {
        'tools/docs-lane.txt': '# the docs lane\n'
                               'README.md\tcheck-bgm-tracks\n'
                               'site/**\tcheck-blog check-site\n'
                               'docs/**\tcheck-blog\n'
                               'not\tdocs/building.md\n'
                               'LICENSES/**\t-\n'
                               'mk/site.sh\tcheck-site\n',
        'Makefile': '# the README is read by check-bgm-tracks (a comment, not a reader)\n'
                    'check-blog:\n\t@python3 tools/blog.py --check\n\n'
                    'check-bgm-tracks:\n\t@python3 tools/bgm.py\n',
        'mk/checks/check-site.mk': 'CHECKS += check-site\ncheck-site:\n\t@python3 tools/site-check.py\n',
        'tools/blog.py': 'open("site/blog/index.html")\n',
        'tools/site-check.py': 'open("site/index.html")\n',
        'tools/bgm.py': 'open("README.md")\n',
        'tools/gen.py': 'open("site/x.json", "w")\n',
        'tools/notes.py': '"""It writes nothing under site/, only says so."""\n# site/ again, a comment\nx = 1\n',
        'tools/building.py': 'open("docs/building.md")\n',
        'mk/site.sh': 'cp site/index.html out/\n',
        'tools/pack.sh': 'cp "$ELF" "$P/x"  # System Update (site/updates.html)\n',
    }
    for name, text in files.items():
        p = tmp / name
        p.parent.mkdir(parents=True, exist_ok=True)
        p.write_text(text)
    return tmp / 'tools/docs-lane.txt'


CASES = {
    # file: (its bytes, a reader of site/** or res/readme/**)
    'src/web.c': (b'f = fopen("site/data.json", "r");\n', True),
    'tools/rel.sh': (b'cat ../site/x.html\n', True),
    'mk/copy.sh': (b'cp "$ROOT/site/index.html" out/\n', True),
    'mk/rules.mk': (b'x:\n\tcp $(TOP)/site/a.css out/\n', True),
    'tools/join.py': (b'import os\nos.path.join(ROOT, "res", "readme", "x.png")\n', True),
    'tools/root.py': (b'p = ROOT / "site" / name\n', True),
    'tools/fstr.py': (b'p = f"{ROOT}/site/x.html"\n', True),
    'tools/latin.sh': (b'# caf\xe9\ncp site/a.html out/\n', True),
    'tools/big.sh': (b'# filler\n' * 400000 + b'cp site/b.html out/\n', True),
    'tools/url.sh': (b'curl https://zyperos.com/site/x\ncp out/site/x dist/\necho "built the site"\n', False),
    'tools/blob.bin': (b'\x00\x01site/a.html\x00', False),
    'tools/folder.py': (b'import os\nD = os.path.join(ROOT, "res", "readme")\n', True),
    'src/media.c': (b'static const char *T[] = { "thumbnail", "site" };\n', False),
    'tools/key.py': (b"d = {'site': 1}\nprint(d['site'])\n", False),
    'notes/ABOUT.md': (b'The page is site/index.html.\n', False),
    'plastron/README': (b'It shows site/index.html.\n', False),
    'plastron/x.flavor': (b'# made from site/a.html\nFLAVOR=1\n', False),
    'icons/a.svg': (b'<!-- drawn from site/a.svg -->\n<svg/>\n', False),
    'board/x.dts': (b'/*\n * The pins (site/a.html, "Pins").\n */\n#include "x.dtsi"\n/ { };\n', False),
    'mk/patches/fix.patch': (b'+#include <site/x.h>\n', False),
    '.gitignore': (b'site/out/\n', False),
    'tools/release.py': (b'import os\np = os.path.join(ROOT, "site", "releases", f"{t}.md")\n', False),
    'site/gen.py': (b'x = 1\n', False),
    'tools/pyall.py': (b"import subprocess\nout = subprocess.run(['git', 'ls-files', '*.py'], capture_output=True)\n", True),
    'tools/lsall.py': (b"import subprocess\nout = subprocess.run(['git', 'ls-files'], capture_output=True)\n", True),
    'tools/lsallz.py': (b'import subprocess\nsubprocess.run(["git", "-C", str(ROOT), "ls-files", "-z"],\n    check=True)\n', True),
    'tools/lsone.py': (b"import subprocess\nsubprocess.run(['git', 'ls-files', '--error-unmatch', 'src/x.c'])\n", False),
    'tools/rgl.py': (b"for f in ROOT.rglob('*.py'):\n    open(f)\n", True),
    'tools/txtall.py': (b"for f in ROOT.rglob('*.tsv'):\n    open(f)\n", False),
    'tools/scoped.py': (b"for f in sorted((ROOT / 'src').rglob('*.py')):\n    open(f)\n", False),
    'tools/scoped2.py': (b"for f in sorted((ROOT / 'site').rglob('*.py')):\n    open(f)\n", True),
}


def anywhere(tmp):
    """Readers in every form, in a git repository of their own"""
    lst = tmp / 'tools/docs-lane.txt'
    files = dict(CASES)
    files['tools/docs-lane.txt'] = (b'site/**\tcheck-site\nres/readme/**\tcheck-site\nnot\tsite/releases/**\n', None)
    files['Makefile'] = (b'check-site:\n\t@python3 tools/site-check.py\n', None)
    files['tools/site-check.py'] = (b'open("site/index.html")\n', None)
    for name, (data, _) in files.items():
        p = tmp / name
        p.parent.mkdir(parents=True, exist_ok=True)
        p.write_bytes(data)
    subprocess.run(['git', 'init', '-q', str(tmp)], check=True)
    subprocess.run(['git', '-C', str(tmp), 'add', '-A'], check=True)
    (tmp / 'tools/untracked.sh').write_text('cp site/c.html out/\n')
    got = dl.readers(lst, tmp)
    found = {f for fs in got.values() for f in fs}
    for name, (_, reader) in CASES.items():
        check((name in found) == reader, '%s: %s (%s)' % (name, 'a reader' if reader else 'not a reader', got))
    check('tools/untracked.sh' not in found, 'a file git does not track is not read')
    (tmp / 'Makefile').write_bytes(b'check-site:\n\t@python3 tools/site-check.py\ncheck-py:\n\t@python3 tools/pyall.py\n')
    lst.write_bytes(b'site/**\tcheck-site check-py\nres/readme/**\tcheck-site\nnot\tsite/releases/**\n')
    got = dl.readers(lst, tmp)
    check('tools/pyall.py' not in {f for fs in got.values() for f in fs},
          f'a pattern reader whose check is on the row is not a reader ({got})')


def main():
    with tempfile.TemporaryDirectory(prefix='zyperos-docslane-') as t:
        tmp = Path(t)
        lst = tree(tmp)
        check(dl.is_docs('README.md', lst) and dl.is_docs('site/index.html', lst),
              'docs: the README and a site page')
        check(not dl.is_docs('src/main.c', lst), 'not docs: a source file')
        check(not dl.is_docs('docs/building.md', lst) and dl.is_docs('docs/guide.md', lst),
              'not docs: docs/building.md, which a "not" line takes; docs/guide.md is')
        check(dl.is_docs('LICENSES/MIT.txt', lst) and dl.checks_for(['LICENSES/MIT.txt'], lst) == [],
              'a row with "-": docs, and no check needed')
        check(dl.checks_for(['README.md', 'site/index.html'], lst) == ['check-bgm-tracks', 'check-blog', 'check-site'],
              f"the checks for some files: their rows' checks, sorted ({dl.checks_for(['README.md', 'site/index.html'], lst)})")
        try:
            dl.checks_for(['README.md', 'src/x.c'], lst)
            check(False, 'a file that is not docs stops checks_for')
        except ValueError as e:
            check('src/x.c' in str(e), f'a file that is not docs stops checks_for, named ({e})')
        got = dl.readers(lst, tmp)
        check(got == {'site/**': ['tools/gen.py']},
              f"readers: a tool naming a docs path in its code; not in a comment, a docstring, or a row's own check's script ({got})")
        lst.write_text(lst.read_text() + 'allow\ttools/gen.py\tit writes the site\'s own data\n')
        got = dl.readers(lst, tmp)
        check(got == {}, f'readers: none once an "allow" line names the tool ({got})')
        check(dl.missing_checks(lst, tmp) == [], 'every check the list names is a make target')
        lst.write_text(lst.read_text() + 'video/**\tcheck-video\n')
        check(dl.missing_checks(lst, tmp) == ['check-video'],
              f'a check that is no make target is named ({dl.missing_checks(lst, tmp)})')
    with tempfile.TemporaryDirectory(prefix='zyperos-docslane-') as t:
        anywhere(Path(t))
    if fails:
        print(f'check-docs-lane: {len(fails)} FAILED')
        sys.exit(1)
    print('check-docs-lane: tools/docs_lane.py, all passed')


main()
