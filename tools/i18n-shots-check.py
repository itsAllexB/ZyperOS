#!/usr/bin/env python3
"""check-i18n-shots-tool: tools/i18n-shots.py's own rules, without a launcher.
Which runs say of every string whether a shot draws it: the whole run, and
English alone on every handheld (check-i18n-drawn, which a merge train runs
early when it changes strings or shots); not a run of some shots, of
another language or of some handhelds."""
import importlib.util
from pathlib import Path
import sys

ROOT = Path(__file__).resolve().parent.parent
spec = importlib.util.spec_from_file_location("i18n_shots", ROOT / "tools" / "i18n-shots.py")
shots = importlib.util.module_from_spec(spec)
spec.loader.exec_module(shots)

fails = []


def check(ok, what):
    print(("ok   " if ok else "FAIL ") + what)
    if not ok:
        fails.append(what)


every = list(shots.DEVICES)
check(shots.says_every_string([], None, every), "the whole run says every string drawn or listed")
check(shots.says_every_string([], ["en"], every),
      "English alone on every handheld says it too (check-i18n-drawn)")
check(not shots.says_every_string([], ["de"], every), "another language alone does not")
check(not shots.says_every_string([], ["en", "de"], every), "English with another language does not")
check(not shots.says_every_string(["dev-off"], ["en"], every), "some shots do not")
check(not shots.says_every_string([], ["en"], every[:1]), "some handhelds do not")
if fails:
    print("check-i18n-shots-tool: %d FAILED" % len(fails))
    sys.exit(1)
print("check-i18n-shots-tool: all passed")
