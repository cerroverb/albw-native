"""What happened in a run that differs: the inputs, every access and call of the game's function, and the differences."""
import re
from .check import Checker, Missing
from .world import flt


def show(v, n=4):
    x = flt(v)
    return "%0*X" % (2 * n, v) + (" (%.5g)" % x if n == 4 and x == x and 1e-6 < abs(x) < 1e9 else "")


def trace(session, usa, want, budget, obj, match=""):
    c, left = Checker(session.t, session.worlds), [want]
    try:
        c.prepare(usa, obj)
    except Missing as e:
        print("untested: %s" % e)
        return 2
    c.forget()
    if not session.moments:
        on(c, session.worlds, usa, left, budget, obj, match)
    for make in session.moments.get(usa, ()):                                  # (one after the other: each is all of the game's memory)
        if left[0] > 0:
            worlds = [make()]
            session.t.live, c.know = {usa: worlds}, {}
            on(c, worlds, usa, left, budget, obj, match)
    if left[0] == want:
        print("no run differs")
    return int(left[0] < want)


def on(c, worlds, usa, left, budget, obj, match):
    """prints runs that differ on these memories, as many as left[0] says"""
    g = c.g
    r = c.check(usa, budget, obj)                                              # (finds out whose code ours has inside)
    c.forget()
    if c.know is not None and not r["diff"] and not r["upper"]:
        return
    c.know = c.know if c.know is None else {}
    f, entry, sig, expand = c.prepare(usa, obj, *c.best)
    print("func_%08X at EU %X, %d instructions%s" % (usa, f.start, len(f.reach), "; with the code of " + ", ".join(map(g.name, expand)) if expand else ""))
    print("our parameters: " + (", ".join("%s in %s" % (p[1] or "?", "+".join(p[6])) for p in sig["p"]) or "none"))

    def found(run, inputs):
        if left[0] <= 0:
            return
        log, r = run.log(), c.record()
        c.compare(entry, sig, run, inputs, expand, r)                          # (what a report says of this run alone: nothing that is known)
        why = c.both(entry, sig, run, inputs, expand)[1] if r["why"] else []
        if not any(re.search(match, x) for x in [w[2] for w, mark in why if mark != "nan"] + r["upper"]):
            return
        left[0] -= 1
        regs, floats, stack = inputs
        get = lambda k, v: run.patches.get(k, v)
        print("\n--- memory %d, %s" % (c.game.world.seed, run.status))
        for x in r["upper"]:
            print("  %s  (upper bits)" % x)
        for w, mark in why:
            print("  %s%s%s" % (w[2], {"": "", "nan": "  (after a not-a-number)", "wild": "  (after an address that is none)", "shift": "  (after a shift by 32 or more)"}[mark],
                                "  (known)" if mark != "nan" and c.reason(c.named(w, mark) + w[2]) else ""))
        places = [l for p in sig["p"] for l in p[6]] or ["r0"]
        print("  in: " + ", ".join("%s = %s" % (l, show(get((l[0], int(l[1:])), (regs if l[0] == "r" else floats if l[0] == "s" else stack)[int(l[1:])]))) for l in places))
        starts, ends = {}, {}
        for n, q in enumerate(run.calls):
            starts.setdefault(q.log0, []).append((n, q))
            ends.setdefault(q.log1, []).append((n, q))
        inside = 0
        for i in range(len(log) + 1):
            for n, q in ends.get(i, ()):
                if inside:
                    inside -= 1
                    print("      gives back r0 = %s, s0 = %s%s" % (show(q.res[0]), show(q.res[2]), "  (stopped half-way)" if q.cut else ""))
            for n, q in starts.get(i, ()):
                inside += 1
                print("    call %d at EU %X: %s(%s; %s)" % (n, q.at, g.name(q.target), ", ".join("%X" % x for x in q.r), ", ".join("%.4g" % flt(x) for x in q.s[:3])))
                if q.log1 == q.log0:
                    inside -= 1
                    print("      gives back r0 = %s, s0 = %s%s" % (show(q.res[0]), show(q.res[2]), "  (stopped half-way)" if q.cut else ""))
            if i < len(log) and not inside:
                w, a, n, v = log[i]
                print("    %s %08X %s" % ("write" if w else "read ", a, show(v, n)))
    x = c.explore(f, sig, found)
    for w in worlds:
        if left[0] > 0:
            c.game.seed(w)
            c.ours.seed(w)
            x.seed(w, c.inputs(w, usa, f.start, sig), c.runs(budget), expand)
    c.forget()
