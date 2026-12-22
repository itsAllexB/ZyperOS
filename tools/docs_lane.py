#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-only
"""The docs lane: the files no firmware check reads, and the checks that do
read them (tools/docs-lane.txt).

A pull request that changes only such files needs only those checks, so
`tools/merge-train.py --docs N` merges it at any time, and a train that
main moved under by such files alone still lands. The list says, a line
each (a tab between the fields; a line that starts with # is a note):

    <glob>\t<check> <check> ...   these files, and the checks that read them
                                  ("-": docs that no check reads)
    not\t<glob>                   not docs, though a glob above takes them
    allow\t<file>\t<reason>       a tool that names docs files and only
                                  writes them (a generator of docs)

A glob's * stays inside a folder, ** goes through folders. A check is a
make target, or node-check and py-compile: node --check and python3 -m
py_compile on the changed files of that kind.

    python3 tools/docs_lane.py --check

fails for every check the list names that is no make target, and for every
reader left: a text file git tracks, not docs itself and not prose (nor a
patch), that names a docs file in its code (not in a comment or a
docstring), unless it is a script
one of that row's checks runs or an "allow" line names it, and every such
file that lists files by a pattern (git ls-files '*.py', rglob('*.py'))
taking a docs file of that row, or lists them all (git ls-files). A path is seen
from the root, after ./ or ../, after a root ($ROOT/, $(TOP)/, {ROOT}/),
as a quoted folder ("site", ROOT / "site") and as its quoted parts ("res",
"readme"). A path some firmware check reads is not docs: take it off the
list (or name its reader's check on its row, when that reader is a check of
its own).
"""
import ast
import io
from pathlib import Path
import re
import subprocess
import sys
import tokenize

ROOT = Path(__file__).resolve().parent.parent
LIST = ROOT / "tools" / "docs-lane.txt"
PSEUDO = {"node-check", "py-compile"}
OWN = {"tools/docs-lane.txt", "tools/docs_lane.py", "tools/docs-lane-check.py"}
PATHCH = r"[\w.*{}/-]"
# a root before a path ($ROOT/, ${ROOT}/, $(TOP)/, an f-string's {ROOT}/,
# ./ and ../, a quote's / after an expression in C): the path is from the root
ROOTS = re.compile(r"\$\w+/|\$\{[^}\n]*\}/|\$\([^)\n]*\)/|\{[^{}\n]*\}/|(?<![\w.])(?:\.\.?/)+|(?<=[\"'])/")
SEG = r"[\"']([\w.*{}/-]+)[\"']"
SEP = r"\)?\s*[,/]\s*\(?"
# comments: // and /* */ in these, <!-- --> in markup, # in the rest
SLASHES = (".c", ".h", ".cc", ".cpp", ".hpp", ".m", ".rs", ".kt", ".kts", ".java", ".js", ".mjs", ".cjs",
           ".ts", ".go", ".swift", ".css", ".scss", ".glsl", ".frag", ".vert", ".dts", ".dtsi")
MARKUP = (".html", ".htm", ".svg", ".xml", ".vue")
# a tool that lists files by a pattern (git ls-files '*.py', ROOT's
# rglob('*.py'), glob('**/*.py')) reads every docs file the pattern takes
LISTINGS = (r"ls-files\b[^\n]*?[\"'](\*\.\w+)[\"']", r"\.rglob\(\s*[\"'](\*\.\w+)[\"']",
            r"(?<!r)glob\(\s*[\"']\*\*/(\*\.\w+)[\"']")
# git ls-files with no pattern: every file git tracks
WHOLE = re.compile(r"[\"']ls-files[\"'](?:\s*,\s*[\"']-z[\"'])?\s*\]")
# a listing of one folder: (ROOT / 'src').rglob(...)
SCOPE = re.compile(r"\(\s*\w+\s*/\s*[\"']([\w./-]+)[\"']\s*\)\s*$")
# read by people, not by a build: prose, and patches (their paths are their
# own project's)
PROSE = (".md", ".rst", ".markdown", ".adoc", ".patch", ".diff")
PROSE_NAMES = ("README", "NOTICE", "LICENSE", "COPYING", "AUTHORS", "CHANGELOG", "CONTRIBUTING")


def parse(lst=LIST):
    """The list's rows (glob, checks), its "not" globs and its "allow" files"""
    rows, nots, allows = [], [], {}
    for n, line in enumerate(Path(lst).read_text().splitlines(), 1):
        if not line.strip() or line.lstrip().startswith("#"):
            continue
        f = line.split("\t")
        if f[0] == "not" and len(f) == 2:
            nots.append(f[1])
        elif f[0] == "allow" and len(f) == 3:
            allows[f[1]] = f[2]
        elif len(f) == 2 and f[1].split():
            rows.append((f[0], [] if f[1].strip() == "-" else f[1].split()))
        else:
            raise ValueError("%s:%d: not a line of the list: %r" % (lst, n, line))
    return rows, nots, allows


def load(lst=LIST):
    """The list's (glob, checks) rows, in order"""
    return parse(lst)[0]


def match(glob, path):
    """path is one glob takes: * inside a folder, ** through folders"""
    out = ""
    i = 0
    while i < len(glob):
        if glob.startswith("**", i):
            out += ".*"
            i += 2
        elif glob[i] == "*":
            out += "[^/]*"
            i += 1
        else:
            out += re.escape(glob[i])
            i += 1
    return re.fullmatch(out, path) is not None


def is_docs(path, lst=LIST):
    """path (from the repository's root) is a docs file"""
    rows, nots, _ = parse(lst)
    return any(match(g, path) for g, _ in rows) and not any(match(g, path) for g in nots)


def checks_for(paths, lst=LIST):
    """The checks every one of paths needs, sorted; a path that is not docs
    stops it (ValueError, the path named)"""
    rows, nots, _ = parse(lst)
    out = set()
    for p in paths:
        if any(match(g, p) for g in nots) or not any(match(g, p) for g, _ in rows):
            raise ValueError("not a docs file: %s" % p)
        for g, checks in rows:
            if match(g, p):
                out.update(checks)
    return sorted(out)


def rules(root):
    """Every make target's body, from the Makefile and mk/: name -> lines"""
    out = {}
    for f in [root / "Makefile"] + sorted((root / "mk").rglob("*.mk")):
        if not f.is_file():
            continue
        name = None
        for line in f.read_text(errors="replace").splitlines():
            m = re.match(r"^([\w.-]+)\s*:(?!=)", line)
            if m:
                name = m.group(1)
                out.setdefault(name, [])
            elif name and line.startswith("\t"):
                out[name].append(line)
            elif not line.startswith("\t"):
                name = None
    return out


def missing_checks(lst=LIST, root=ROOT):
    """The checks the list names that are no make target, in the list's order"""
    have = rules(Path(root))
    seen = []
    for _, checks in load(lst):
        for c in checks:
            if c not in PSEUDO and c not in have and c not in seen:
                seen.append(c)
    return seen


def text_of(path):
    """A file's text (not UTF-8: its bytes replaced, still read); None for a
    binary file (a NUL in its first 8 KiB)"""
    data = path.read_bytes()
    if b"\0" in data[:8192]:
        return None
    return data.decode("utf-8", errors="replace")


def python_code(text):
    """Python's text without its comments and docstrings, the rest where it
    was (so ROOT / "res" / "readme" stays one line); None if it does not parse"""
    try:
        tree = ast.parse(text)
        docs = set()
        for node in ast.walk(tree):
            if isinstance(node, (ast.Module, ast.FunctionDef, ast.AsyncFunctionDef, ast.ClassDef)) and \
                    node.body and isinstance(node.body[0], ast.Expr) and \
                    isinstance(node.body[0].value, ast.Constant) and isinstance(node.body[0].value.value, str):
                docs.add((node.body[0].lineno, node.body[0].col_offset))
        cut = [(t.start, t.end) for t in tokenize.generate_tokens(io.StringIO(text).readline)
               if t.type == tokenize.COMMENT or (t.type == tokenize.STRING and t.start in docs)]
    except (SyntaxError, ValueError, tokenize.TokenError):
        return None
    starts = [0]
    for line in text.splitlines(keepends=True):
        starts.append(starts[-1] + len(line))
    for (r0, c0), (r1, c1) in reversed(cut):
        text = text[:starts[r0 - 1] + c0] + text[starts[r1 - 1] + c1:]
    return text


def code(path, text=None):
    """A file's code, without its comments and (Python) docstrings"""
    if text is None:
        text = path.read_text(errors="replace")
    if path.suffix == ".py":
        out = python_code(text)
        if out is not None:
            return out
    if path.suffix in MARKUP:
        return re.sub(r"<!--.*?-->", "", text, flags=re.S)
    slashes = path.suffix in SLASHES
    lead = ("//", "/*", "*") if slashes else ("#",)
    lines = [l for l in text.splitlines() if not l.lstrip().startswith(lead)]
    # a comment at a line's end ("cmd  # see docs/x.md", "f();  // docs/x.md")
    lines = [re.sub(r"\s+//\s.*$" if slashes else r"\s+#\s.*$", "", l) for l in lines]
    return "\n".join(lines)


def prose(path):
    """path is read by people, not by a build: prose, a patch, .gitignore"""
    return path.suffix in PROSE or (not path.suffix and path.name.upper() in PROSE_NAMES) or \
        path.name.startswith(".git")


def tracked(root):
    """The files git tracks under root (every file but .git's, when root is
    no repository of its own)"""
    if (root / ".git").exists():
        r = subprocess.run(["git", "-C", str(root), "ls-files", "-z"], capture_output=True, check=True)
        return [root / p for p in r.stdout.decode(errors="surrogateescape").split("\0") if p]
    return sorted(p for p in root.rglob("*") if p.is_file() and ".git" not in p.relative_to(root).parts)


def names(text, glob, docs):
    """text names a docs file glob takes: a path, a quoted folder or its
    quoted parts; docs(path) says a path is docs"""
    text = ROOTS.sub(lambda m: "" if m.group(0) == "/" else " ", text)
    prefix = glob.split("*")[0]
    def taken(token):
        # a token with no . in its last part is a folder: a file in it
        token = token.rstrip("/")
        if "." not in token.rsplit("/", 1)[-1]:
            token += "/x"
        return match(glob, token) and docs(token)

    for m in re.finditer(r"(?<![\w./-])" + re.escape(prefix) + PATHCH + "*", text):
        if taken(m.group(0).rstrip(".")):
            return True
    if not prefix.endswith("/"):
        return False
    parts = prefix.rstrip("/").split("/")
    # one word alone ("site") is a folder only where a path is joined:
    # ROOT / "site", os.path.join(ROOT, "site"), Path("site")
    join = r"(?:/\s*\(?|join\([^()\n]*,\s*|Path\(\s*)" if len(parts) == 1 else ""
    heads = {join + r"[\"']" + re.escape("/".join(parts)) + r"/?[\"']",
             join + SEP.join(r"[\"']" + re.escape(p) + r"[\"']" for p in parts)}
    for head in heads:
        for m in re.finditer(head + r"((?:" + SEP + SEG + r")*)", text):
            if taken(prefix + "/".join(re.findall(SEG, m.group(1)))):
                return True
    return False


def listings(text):
    """What text lists by a pattern: (the folder, or None for the whole
    repository, the suffix, "" for every file)"""
    out = {(None, "")} if WHOLE.search(text) else set()
    for r in LISTINGS:
        for m in re.finditer(r, text):
            scope = None if r.startswith("ls-files") else SCOPE.search(text[max(0, m.start() - 160):m.start()])
            out.add((scope.group(1).strip("/") if scope else None, m.group(1)[1:]))
    return out


def readers(lst=LIST, root=ROOT):
    """For each row's glob, the text files git tracks that name a docs file
    of it in their code, but for the row's own checks' scripts and rules,
    the files "allow" lines name and docs files themselves: glob -> files"""
    root = Path(root)
    rows, nots, allows = parse(lst)

    def docs(path):
        return any(match(g, path) for g, _ in rows) and not any(match(g, path) for g in nots)

    bodies = rules(root)
    lane = {c for _, checks in rows for c in checks}
    body = {l for c in lane for l in bodies.get(c, [])}
    texts, docs_files = {}, []
    for f in tracked(root):
        rel = f.relative_to(root).as_posix()
        if docs(rel):
            docs_files.append(rel)
        # a docs file reading docs (the site's own build) is no firmware reader
        if rel in OWN or rel in allows or docs(rel) or prose(f) or not f.is_file():
            continue
        text = text_of(f)
        if text is None:
            continue
        text = code(f, text)
        if f.name == "Makefile" or f.suffix == ".mk":
            # the lane checks' own rules name their files: not readers
            text = "\n".join(l for l in text.splitlines() if l not in body)
        texts[rel] = text
    lists = {rel: listings(text) for rel, text in texts.items()}
    out = {}
    for glob, checks in rows:
        first = glob.split("*")[0].split("/")[0]
        mine = set()
        for c in checks:
            for line in bodies.get(c, []):
                mine.update(re.findall(r"(?:tools|mk)/[\w./-]+", line))
        taken = [f for f in docs_files if match(glob, f)]
        for rel, text in texts.items():
            if rel in mine:
                continue
            listed = any(f.endswith(ext) and (scope is None or f.startswith(scope + "/"))
                         for scope, ext in lists[rel] for f in taken)
            if listed or (first in text and names(text, glob, docs)):
                out.setdefault(glob, []).append(rel)
    return {g: sorted(set(fs)) for g, fs in out.items()}


def main(argv):
    if argv[1:] != ["--check"]:
        print(__doc__.strip())
        return 2
    bad = ["%s: no such make target" % c for c in missing_checks()]
    bad += ["%s: read by %s" % (g, f) for g, fs in readers().items() for f in fs]
    for line in bad:
        print("FAIL docs lane: " + line)
    if bad:
        return 1
    rows = load()
    print("ok: tools/docs-lane.txt, %d globs, no firmware reader, every check a make target" % len(rows))
    return 0


if __name__ == "__main__":
    sys.exit(main(sys.argv))
