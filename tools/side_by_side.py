#!/usr/bin/env python3
"""Runs our compiled game functions beside the game's own code and says where they differ.

  python3 tools/side_by_side.py 0036ED40                 one function, as it is linked (addresses with commas, or a file of them)
  python3 tools/side_by_side.py 0036ED40 --old           the converted text, where a native file replaces it
  python3 tools/side_by_side.py 0036ED40 --source x.c    a corrected text that is not built yet (or the folder with func_0036ED40.c)
  python3 tools/side_by_side.py 0036ED40 --object x.o    another i386 object of it
  python3 tools/side_by_side.py 0036ED40 --trace 1       and what happened in the first run that differs, access by access
  python3 tools/side_by_side.py converted                all converted functions that ship (also: matched, native, native/compilefix)
  python3 tools/side_by_side.py 001EA96C --live DIR      on the memory of the running game that tools/sbs/capture.py has taken there; with
                                                         --down 2 also every function that it calls from there, each on up to two moments

Needs a built checkout (build/decomp, build/nobj, build/rom/eu_code.bin: ./build.sh), clang, and the Python packages unicorn and
capstone. What the differences mean, how the inputs are made and what this cannot see: docs/specs/SPEC-side-by-side-check.md.
Differences that were read and are no mistakes stand in tools/sbs/known.txt; they are counted, not shown (--known shows them).
Exit status: 0 nothing new, 1 something differs, 2 it cannot run, or a function that was named, or a process that ended early, was not tested."""
import argparse
import ast
import collections
import json
import os
import re
import struct
import subprocess
import sys
import time

HERE = os.path.dirname(os.path.abspath(__file__))
KNOWN = HERE + "/sbs/known.txt"
sys.path.insert(0, HERE)


def condition(text):
    """what stands behind `when` in known.txt, compiled, and the names in it: numbers, g and o (the game's and ours in the text of the difference), a (the address that it is
    about), what the function began with (r0, s0, k0: its registers and words on the stack; w(address), h(), b(): a word, two bytes, a byte; f(word): it as a float),
    operators, comparisons, and, or, not, abs()"""
    tree, names = ast.parse(text, mode="eval"), set()
    some = list(ast.walk(tree))
    calls = {id(n.func) for n in some if isinstance(n, ast.Call)}
    lists = {id(q) for n in some if isinstance(n, ast.Compare) for op, q in zip(n.ops, n.comparators) if isinstance(op, (ast.In, ast.NotIn)) and isinstance(q, ast.Tuple)}

    def truth(n):
        """is it a question: a comparison, a test of bits (x & 1), or several of them"""
        return (isinstance(n, ast.Compare) or isinstance(n, ast.BinOp) and isinstance(n.op, ast.BitAnd) or isinstance(n, ast.BoolOp) and all(map(truth, n.values))
                or isinstance(n, ast.UnaryOp) and isinstance(n.op, ast.Not) and truth(n.operand))
    if not truth(tree.body):
        raise SyntaxError("the condition is no comparison or test of bits, nor several with and, or, not")
    for n in some:
        if not (isinstance(n, (ast.Expression, ast.BoolOp, ast.UnaryOp, ast.BinOp, ast.Compare, ast.Load, ast.operator, ast.unaryop, ast.boolop, ast.cmpop))
                and not isinstance(n, (ast.Div, ast.FloorDiv, ast.Mod, ast.Pow, ast.MatMult, ast.Is, ast.IsNot)) or isinstance(n, ast.Constant) and type(n.value) in (int, float)
                or isinstance(n, ast.Name) and re.fullmatch("abs|w|h|b|f" if id(n) in calls else r"a|g|o|r[0-3]|[sk](\d|1[0-5])", n.id) or id(n) in lists
                or isinstance(n, ast.Call) and isinstance(n.func, ast.Name) and len(n.args) == 1 and not n.keywords):
            raise SyntaxError("%s in the condition: only a, g, o, r0, s0, k0, numbers, w(), h(), b(), f(), abs(), operators, and x in (1, 2)" % type(n).__name__)
        names |= {n.id} if isinstance(n, ast.Name) else set()
        if isinstance(n, ast.Compare) and any(isinstance(op, (ast.In, ast.NotIn)) and id(q) not in lists for op, q in zip(n.ops, n.comparators)):
            raise SyntaxError("`in` without a list: x in (1, 2), x in (1,)")
        if isinstance(n, ast.BinOp) and isinstance(n.op, ast.LShift) and not (isinstance(n.right, ast.Constant) and 0 <= n.right.value < 32):
            raise SyntaxError("<< by more than a number below 32")
    code, one = compile(tree, "known.txt", "eval"), lambda a: 1
    bool(eval(code, {**dict.fromkeys(names, 1), "abs": abs, "w": one, "h": one, "b": one, "f": one}))
    return code, names - {"abs", "f"}


def known(path, live=False):
    """{address: [(does it say so of this text, why it is none, is the run over then)]}; under "" what holds for every function. live: with those that hold for the
    memory of the running game only"""
    def rule(pattern, when):
        """a pattern, and what has to be true as well, see condition()"""
        find, (true, names) = re.compile(pattern).search, condition(when) if when else (None, set())

        def says(text, start=None):
            """does it say so of this difference; start: what the run began with (check.Start)"""
            if not find(text) or not true:
                return bool(find(text))
            m = re.search(r"(?:game|=) ([0-9A-F]{8}),? ours ([0-9A-F]{8})", text)
            at = re.search(r"(?:ours uses|reads|at the end|astray|another way) ([0-9A-F]{8})", text)
            if names & {"g", "o"} and not m or "a" in names and not at or names - {"a", "g", "o"} and not start:
                return False
            as_float = lambda x: struct.unpack("<f", struct.pack("<I", x & 0xFFFFFFFF))[0]
            return bool(eval(true, {"abs": abs, "f": as_float, **(start.names if start else {}), **({"g": int(m[1], 16), "o": int(m[2], 16)} if m else {}),
                                    **({"a": int(at[1], 16)} if at else {})}))
        return says
    out = {}
    with open(path, encoding="utf-8") as f:
        for n, l in enumerate(f, 1):
            l = l.strip()
            if l and not l.startswith("#"):
                p = [x.strip() for x in l.split(" | ")]
                end = len(p) > 3 and p[2] == "end" and p.pop(2)
                when = p.pop(2)[5:] if len(p) > 3 and p[2].startswith("when ") else ""
                if len(p) != 3 or not re.fullmatch(r"(live )?(\*|[0-9A-F]{8}(, *[0-9A-F]{8})*)", p[0]) or not p[1] or re.match(r"(when |end$|$)", p[2]):
                    sys.exit("%s:%d: [live] ADDRESS[, ADDRESS...] or * | pattern | [end |] [when condition |] reason" % (path, n))
                try:
                    says = rule(p[1], when)
                except (SyntaxError, TypeError, ValueError, re.error) as e:
                    sys.exit("%s:%d: %s" % (path, n, e))
                for a in p[0].removeprefix("live ").split(",") if live or p[0][0] != "l" else ():
                    out.setdefault(a.strip(" *"), []).append((says, p[2], bool(end)))
    return out


def number(low):
    """a whole number from `low` on, for argparse"""
    def read(text):
        if int(text) < low:
            raise argparse.ArgumentTypeError("%s: from %d on" % (text, low))
        return int(text)
    return read


def main(argv=None):
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("what", help="addresses (USA) with commas, a file of them, or converted | matched | native | native/DIR")
    ap.add_argument("--old", action="store_true", help="the converted text also where a native file replaces it")
    ap.add_argument("--source", metavar="FILE", help="this C file for the one function given, or func_X.c in this folder for each of them")
    ap.add_argument("--object", metavar="FILE", help="this object for the one function given")
    ap.add_argument("--unset", action="store_true", help="locals that nobody sets start with FF bytes, not at 0 as in the build: shows copies that got lost")
    ap.add_argument("--trace", type=number(0), default=0, metavar="N", help="print the first N runs that differ in full (one function)")
    ap.add_argument("--match", default="", metavar="REGEX", help="with --trace: only runs with a difference that matches")
    ap.add_argument("--seeds", type=number(1), default=4, help="how many made-up memories (default 4)")
    ap.add_argument("--more", type=number(0), default=20, help="up to how many others, as long as they show new ways (default 20)")
    ap.add_argument("--budget", type=number(1), default=80, help="runs of the game's function per memory (default 80)")
    ap.add_argument("--live", metavar="DIR", help="moments of the running game (tools/sbs/capture.py) in place of made-up memory; several folders with commas")
    ap.add_argument("--down", type=number(1), default=0, metavar="N", help="with --live: also all functions called from there, each on up to N moments")
    ap.add_argument("--at", metavar="PLACE", help="with --live: only on the moment of this place, as a report names it")
    ap.add_argument("--jobs", type=number(0), default=0, help="processes (default: all processors but two)")
    ap.add_argument("--every", type=number(1), default=1, metavar="N", help="only every Nth function")
    ap.add_argument("--tree", default=os.path.dirname(HERE), help="the built checkout (default: this one)")
    ap.add_argument("--cache", help="signatures and helpers (default: build/sbs of the tree)")
    ap.add_argument("--json", metavar="FILE", help="write every function's record")
    ap.add_argument("--known", action="store_true", help="show the known differences as well")
    ap.add_argument("-v", action="store_true", help="list every function")
    a = ap.parse_args(argv)
    try:
        from sbs import check, live, trace
    except ImportError as e:
        print("side_by_side: %s\n  python3 -m venv build/sbs/venv && build/sbs/venv/bin/pip install -r tools/sbs/requirements.txt" % e, file=sys.stderr)
        return 2
    began = time.time()
    try:
        s = check.Session(a.tree, a.cache or a.tree + "/build/sbs", a.seeds, a.jobs, a.old, lambda *x: print(*x, file=sys.stderr), known(KNOWN, bool(a.live)), a.more, a.live)
    except OSError as e:
        print("side_by_side: %s (is the checkout built? ./build.sh)" % e, file=sys.stderr)
        return 2
    except ValueError as e:
        ap.error("--live: %s" % e)
    objs, named = s.t.objs, True
    if os.path.isfile(a.what):
        with open(a.what) as f:
            addrs = [int(x, 16) for x in re.findall(r"\b[0-9A-Fa-f]{8}\b", f.read())]
    elif a.what in ("converted", "matched") or a.what.startswith("native"):    # (native: without the port's own sdk and runtime)
        named = False
        addrs = sorted(u for u, e in objs.items() if e[3] == a.what or a.what == "native" and e[3].startswith("native/") and e[3][7:] not in ("sdk", "runtime"))
        if not addrs:
            ap.error("no functions of this kind: " + a.what)
    else:
        try:
            addrs = [int(x, 16) for x in a.what.split(",")]
        except ValueError:
            ap.error("no address, file or kind of functions: " + a.what)
    gone = [u for u in addrs if u not in objs]
    if gone or not addrs:
        ap.error("no function " + ", ".join("%08X" % u for u in gone[:8]) if gone else "no address in " + a.what)
    for ok, says in ((a.live or not a.at and not a.down, "--at and --down: with --live"), (len(addrs) == 1 or not (a.at or a.trace or a.object), "--at, --trace and --object: one function"),
                     (a.trace or not a.match, "--match: with --trace"), (not (a.unset and (a.object or a.down)), "--unset: not with --object or --down, whose objects are as they are"),
                     (not (a.source and a.object), "--source or --object"), (not (a.trace and a.down), "--trace: --at takes it to a function further down, not --down")):
        if not ok:
            ap.error(says)
    if a.at:
        try:
            u, m = live.go(check.Checker(s.t, s.worlds), s.moments, a.at)
        except ValueError as e:
            ap.error("--at: %s" % e)
        if u != addrs[0]:
            ap.error("--at: this is a moment of %08X" % u)
        s.moments = {u: [lambda: m]}                                           # (one moment)
    if a.live and any(u not in s.moments for u in addrs):
        ap.error("--live: %s has moments of %s only" % (a.live, ", ".join("%08X" % u for u in sorted(s.moments))))
    if a.object and not os.path.isfile(a.object):
        ap.error("--object: no file " + a.object)
    addrs = addrs[::a.every]
    if a.unset:
        s.t.fill(addrs, s.jobs)
    if a.source:
        if not os.path.isdir(a.source) and len(addrs) > 1:
            ap.error("--source: one file is for one function")
        built = []
        for u in addrs:
            p = os.path.join(a.source, "func_%08X.c" % u) if os.path.isdir(a.source) else a.source
            if p != a.source and not os.path.isfile(p):
                built.append("%08X" % u)
                continue
            try:
                s.t.use(u, os.path.abspath(p))
            except (OSError, ValueError, subprocess.CalledProcessError) as e:
                print("side_by_side: %s" % e, file=sys.stderr)
                return 2
        if len(built) == len(addrs):
            ap.error("--source: no func_%s.c in %s" % (built[0], a.source))
        if built:
            print("as they are built, without a file in %s: %s" % (a.source, ", ".join(built[:12]) + (" ..." if len(built) > 12 else "")))
    if a.trace:
        return trace.trace(s, addrs[0], a.trace, a.budget, a.object, a.match)
    ready = time.time()

    def save(res):
        if a.json:
            with open(a.json + ".tmp", "w") as f:
                json.dump(res, f)
            os.replace(a.json + ".tmp", a.json)
    res, ran = {}, set()
    if a.live:
        for u in addrs:
            some, more = s.walk(u, a.budget, a.down, save=save, obj=a.object)
            ran |= more
            for k, r in some.items():
                live.merge(res, k, r)
    else:
        res = s.check(addrs, a.budget, a.object, save=save)
    save(res)
    new, grades = 0, collections.Counter()
    for k, r in sorted(res.items()):
        g = check.grade(r)
        grades[g] += 1
        new += g.startswith("differs")
        if a.v or g.startswith("differs") or g == "known" and a.known or len(res) <= 50:
            print("%s %s%s %s" % (k, g, ": " + r["untested"] if "untested" in r else "", r["path"]))
            if "runs" in r and "ways" in r:
                print("    %d inputs, %d of the %d ways its conditions can go; %s" % (r["runs"], *r["ways"], ", ".join(
                    "%d %s" % (r[x], y) for x, y in (("same", "the same"), ("diff", "differ"), ("wild", "of them impossible"), ("nan", "with a not-a-number")) if r[x])))
            at = r.get("places", {})
            for w in r.get("why", ()):
                print("    " + w + ("\n        at " + at[w] if w in at else ""))
            for w in r.get("lost", ()):
                print("    the checker stopped here, and this moment was not tested: " + w)
            for w, n in r.get("known", {}).items() if len(res) <= 50 or a.known else ():
                print("    known, %d times: %s\n        such as: %s" % (n, w, r["such"][w][0]))
            if g == "differs (upper bits)":
                for w in r["upper"][:2]:
                    print("    " + w + ("\n        at " + at[w] if w in at else ""))
            if r.get("left") and g != "same":
                print("    without the port's " + ", ".join(r["left"][:8]))
            if r.get("lacks") and g != "same":
                print("    the game's code takes %s, ours has no parameter for it" % ", ".join(r["lacks"]))
            if r.get("unread") and len(res) <= 50:
                print("    (r0, which nobody is known to read, is another: %s)" % "; ".join(r["unread"]))
    ways = [r["ways"] for r in res.values() if "ways" in r]
    print("%d functions in %.0f s (+ %.0f s to start): %s. %d%% of the ways their conditions can go were seen."
          % (len(res), time.time() - ready, ready - began, ", ".join("%d %s" % (n, g) for g, n in grades.most_common()),
             100 * sum(x for x, _ in ways) / max(1, sum(y for _, y in ways))))
    why = collections.Counter(re.sub(r"\bfunc_\w+", "a function", r["untested"]) for r in res.values() if "untested" in r)
    if why:
        print("untested: " + ", ".join("%d %s" % (n, w) for w, n in why.most_common(8)))
    ran -= {int(k, 16) for k in res}
    if ran:
        print("%d functions run in these moments and are not got to by calls of others, as %s" % (len(ran), ", ".join("%08X" % u for u in sorted(ran)[:8])))
    lost = [k for k, r in res.items() if "lost" in r or "untested" in r and (int(k, 16) in addrs if named else "stopped" in r["untested"])]
    if lost:
        print("not tested, or not on all moments: " + ", ".join(sorted(lost)[:12]))
    return 2 if lost else int(new > 0)


if __name__ == "__main__":
    sys.exit(main())
