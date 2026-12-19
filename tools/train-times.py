#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-only
"""How long the merge train's gate takes, its halves one after the other
and at once (tools/merge-train.py --halves-together), from the records the
train keeps (~/Library/Caches/ZyperOS/merge-train/*.json).

    python3 tools/train-times.py [--last N]

says, for each way, the median wall time of its last N (10) trains that
passed, and the checks that failed in its last N trains of any verdict
(the train's failure register, failures.tsv). A record from before the
train kept its wall time counts the sum of its parts, which then ran one
after the other.
"""
import argparse
import json
import os
from pathlib import Path
import statistics
import sys

if sys.platform == "darwin":
    KEPT = Path.home() / "Library" / "Caches" / "ZyperOS" / "merge-train"
else:
    KEPT = Path(os.environ.get("XDG_CACHE_HOME") or Path.home() / ".cache") / "zyperos" / "merge-train"


def records(kept):
    """Every gate's record in kept, oldest first"""
    out = []
    for f in Path(kept).glob("*.json"):
        try:
            rec = json.loads(f.read_text())
        except (OSError, ValueError):
            continue
        if isinstance(rec, dict) and rec.get("parts"):
            out.append(rec)
    return sorted(out, key=lambda r: r.get("when", ""))


def wall(rec):
    """A gate's time from start to end: its own, or its parts' sum"""
    return rec["wall"] if rec.get("wall") is not None else sum(p.get("s", 0) for p in rec["parts"])


def medians(kept, last):
    """For each way (halves at once or not): (the median wall time of its
    last `last` passing trains, how many there were)"""
    out = {}
    for together in (False, True):
        passed = [r for r in records(kept) if bool(r.get("halves_together")) == together
                  and r.get("verdict") == "pass"][-last:]
        if passed:
            out[together] = (float(statistics.median(wall(r) for r in passed)), len(passed))
    return out


def failed(kept, last):
    """For each way: the checks the failure register has for its last
    `last` trains, with how many times"""
    names = {}
    for together in (False, True):
        trains = [r.get("name") for r in records(kept) if bool(r.get("halves_together")) == together][-last:]
        names[together] = set(trains)
    out = {False: {}, True: {}}
    reg = Path(kept) / "failures.tsv"
    if reg.is_file():
        for line in reg.read_text(errors="replace").splitlines():
            f = line.split("\t")
            if len(f) >= 3:
                for together, trains in names.items():
                    if f[2] in trains:
                        out[together][f[0]] = out[together].get(f[0], 0) + 1
    return out


def main():
    ap = argparse.ArgumentParser(description=__doc__.split("\n")[0])
    ap.add_argument("--last", type=int, default=10, metavar="N", help="the last N trains of each way (10)")
    args = ap.parse_args()
    times, fails = medians(KEPT, args.last), failed(KEPT, args.last)
    for together, label in ((False, "one after the other"), (True, "at once (--halves-together)")):
        if together in times:
            median, n = times[together]
            print("the halves %s: median %.0f min over the last %d passing trains" % (label, median / 60, n))
        else:
            print("the halves %s: no passing train yet" % label)
        for check, k in sorted(fails[together].items(), key=lambda x: -x[1]):
            print("    failed %d time(s): %s" % (k, check))
    return 0


if __name__ == "__main__":
    sys.exit(main())
