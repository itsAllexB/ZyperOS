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
- a row whose checks are "-" is docs that no check reads
- a check the list names must be a make target the Makefile or mk/ has

make check-docs-lane.
"""
import importlib.util
from pathlib import Path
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
    if fails:
        print(f'check-docs-lane: {len(fails)} FAILED')
        sys.exit(1)
    print('check-docs-lane: tools/docs_lane.py, all passed')


main()
