#!/usr/bin/env python3
"""The names that matched sources call functions by (native/symbol_aliases*.txt) lead to the right functions as far as the
repository itself can tell: a name with an address in it leads there, and every function named is in the address map.
(Four did not: BOOT_LOG 250.) The names whose function only the game's code tells are as tools/resolve_names.py says."""
import json
import os
import re
import sys

ROOT = os.path.dirname(os.path.dirname(os.path.dirname(os.path.abspath(__file__))))
sys.path.insert(0, os.path.join(ROOT, "tools"))
from resolve_names import FIXED, named_address  # noqa: E402


def wrong(rows, emap):
    """[(name, function, why)]"""
    out = []
    eu = lambda a: emap[a]["eu"] if a in emap else None
    for name, to in rows:
        if not to.startswith("func_"):
            continue
        a = named_address(name)
        if to[5:] not in emap:
            out.append((name, to, "not in the address map"))
        elif a in emap and eu(a) != eu(to[5:]):
            out.append((name, to, "the name says " + a))
    return out


def main():
    for name, want in (("_ZN5O284D13func_001E6AB4Ei", "001E6AB4"), ("_ZN9Mgr70FB607f36174CEiP6Pos51C", "0036174C"),
                       ("_ZN9Mgr70FB6013func_0036161CEi", "0036161C"), ("_Z6kern23j", None), ("_ZN3Cls8findSlotEi", None),
                       ("_ZN6Obj15813func_0066CC58Ei", "0066CC58"), ("setBuffer", None)):
        assert named_address(name) == want, (name, named_address(name))
    emap = {"001E6AB4": {"eu": "001E6AB4"}, "004C0508": {"eu": "004C04E0"}}
    assert wrong([("_ZN5O284D13func_001E6AB4Ei", "func_004C0508")], emap) and not wrong([("_ZN5O284D13func_001E6AB4Ei", "func_001E6AB4")], emap)
    emap, n, fixed = json.load(open(os.path.join(ROOT, "decomp", "eu_usa_map.json"))), 0, set(FIXED)
    for f in ("symbol_aliases.txt", "symbol_aliases_manual.txt"):
        with open(os.path.join(ROOT, "native", f)) as fh:
            rows = [l.split()[:2] for l in fh if l.strip() and not l.startswith("#")]
        bad = wrong(rows, emap) + [(name, to, "tools/resolve_names.py FIXED says " + FIXED[name]) for name, to in rows if FIXED.get(name, to) != to]
        for x in bad:
            print("%s: %s -> %s: %s" % (f, *x))
        if bad:
            return 1
        n += len(rows)
        fixed -= {name for name, _ in rows}
    if fixed:
        print("no line for " + ", ".join(sorted(fixed)))
        return 1
    print("symbol_aliases_test: %d names, none leads to another function than it says" % n)
    return 0


if __name__ == "__main__":
    sys.exit(main())
