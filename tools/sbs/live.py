"""The memory of the running game in place of made-up memory. capture.py takes it at the entrance of a function, with what the function gets. Here it
becomes a world: the program's data and the addresses of functions and constants, which the port has elsewhere, go to their places in the game, the
rest stays where it is. From a moment of one function the game's code runs on to those of the functions that it calls, and so on down."""
import array
import bisect
import collections
import functools
import itertools
import json
import mmap
import os
import random
import re
import time
from unicorn import UcError
from . import gamecpu
from .gamecpu import SP, STACK, STACK_SIZE
from .program import BSS_END, DATA, DATA_END, IMAGE_END, RO, TEXT, Function
from .world import PAGE, TLS, World

RO_AT, DATA_AT, BSS_AT, OWN_END = 0x30000000, 0x30100000, 0x30200000, 0x30288000        # where tools/link.sh puts the game's data
CODE_AT, CODE_END = 0x08048000, 0x09800000      # and the port's own program
FRAMES = 0x5C000000                             # the frames of the functions above a call, STACK_SIZE for each
NOTHING = 0xFFFFFFFF                            # a page of zeros
# where the checker keeps something of its own: the program, RET, the thread's block and the made-up objects, the frames, the PC's side and the stacks, the copies of the code
OWN = (0, IMAGE_END), (0x0F000000, 0x14000000), (0x1FF80000, 0x1FF82000), (FRAMES, 0x6E000000), (STACK, STACK + STACK_SIZE), (gamecpu.ALIAS, 1 << 32)


class Names:
    """what an address in the port's program is in the game. names: {name: address}, see capture.py"""

    def __init__(self, g, names):
        self.map, near = {}, []
        for n, at in names.items():
            m = re.fullmatch(r"func_([0-9A-F]{8})(__\w+)?", n)
            if m:
                eu = g.addr(int(m[1], 16))
                if eu and (at not in self.map or not m[2]):
                    self.map[at] = eu
                continue
            m = re.fullmatch(r"\w*_([0-9a-f]{8})", n)                          # a constant that stands in the game's code
            if m and TEXT <= int(m[1], 16) < RO and CODE_AT <= at < CODE_END:
                near.append((at, int(m[1], 16)))
        self.near = sorted(near)
        self.at = [a for a, _ in self.near]

    def __call__(self, w):
        for at, to, end in (DATA_AT, DATA, DATA_END), (BSS_AT, DATA_END, BSS_END), (RO_AT, RO, DATA):
            if at <= w <= at + end - to:
                return w - at + to
        if not CODE_AT <= w < CODE_END:
            return w
        if w in self.map:
            return self.map[w]
        i = bisect.bisect_right(self.at, w) - 1
        return self.near[i][1] + w - self.at[i] if i >= 0 and w - self.at[i] < 64 else w


def changed(raw, of):
    """a page with every word w that is of(w) instead"""
    w = array.array("I", raw)
    for i, v in enumerate(w):
        if v > 0xFFFF:
            w[i] = of(v)
    return w.tobytes()


class Store:
    """a folder that capture.py wrote"""

    def __init__(self, path):
        self.path, self.name = path, os.path.basename(os.path.normpath(path))
        with open(path + "/shots.json") as f:
            self.shots = json.load(f)
        with open(path + "/pages.bin", "rb") as f:
            self.data = mmap.mmap(f.fileno(), 0, access=mmap.ACCESS_READ) if os.path.getsize(path + "/pages.bin") else b""

    def pages(self, shot):
        """{address of a page: its number in the file}"""
        d = array.array("I")
        with open(self.path + "/" + shot["map"], "rb") as f:
            d.frombytes(f.read())
        bad = [k for k in d[1::2] if k != NOTHING and (k + 1) * PAGE > len(self.data)]
        if bad:
            raise ValueError("%s/%s: page %d is not in pages.bin" % (self.path, shot["map"], bad[0]))
        return dict(zip(d[::2], d[1::2]))

    def page(self, k):
        return bytes(PAGE) if k == NOTHING else self.data[k * PAGE:(k + 1) * PAGE]


def bitmap(pages, more=None):
    """one bit for every page there is, those of `more` as well: for hooks.c"""
    b = bytearray(more or 1 << 17)
    for p in pages:
        b[p >> 3] |= 1 << (p & 7)
    return bytes(b)


class Live(World):
    """one moment of the running game; made-up objects (base) stay beside it, for what the search for inputs changes"""

    def __init__(self, store, shot, names, base, seed):
        self.seed, self.image, self.mood, self.base, self.depth = seed, base.image, base.mood, base, 0
        self.shot, self.names, self.store, self.pages, self.regions = shot, names, store, {}, dict(base.regions)
        self.way = ["%s:%d" % (store.name, seed)]                              # how one gets here, see way()
        host = store.pages(shot)
        self.at = {a: k for a, k in host.items() if not RO_AT <= a < OWN_END}
        bad = next((a for a in self.at if any(lo <= a < hi for lo, hi in OWN)), None)
        if bad is not None:
            raise ValueError("it has memory at %08X, where the checker keeps something of its own" % bad)
        part = lambda a, n: b"".join(changed(store.page(host.get(p, NOTHING)), names) for p in range(a, a + n + PAGE - 1 & -PAGE, PAGE))[:n]
        self.regions[DATA, IMAGE_END - DATA] = (part(DATA_AT, DATA_END - DATA) + part(BSS_AT, BSS_END - DATA_END)).ljust(IMAGE_END - DATA, b"\0")
        self.real, self.tls = frozenset(a >> 12 for a in self.at), shot["tls"] or TLS
        self.bits = bitmap(self.real)

    def page(self, p):
        if p not in self.at:
            return World.page(self, p)
        if p not in self.pages:
            self.pages[p] = changed(self.store.page(self.at[p]), self.names)
        return self.pages[p]

    def make(self, p):
        return self.base.page(p)

    def entry(self, usa, sig):
        """what the function gets: on the PC all of it is on the stack, behind the return address"""
        raw, val = self.shot["stack"][1:], {}
        st = [self.names(v) for v in raw]
        if sig["sret"]:
            val["r0"] = st[0]
        for p in sig["p"]:                                                     # (a float is no address, whatever it looks like)
            val.update((l, (raw if p[0] in "fd" else st)[p[5] // 4 + i]) for i, l in enumerate(p[6]))
        return tuple([val.get(l + str(i), 0) for i in range(n)] for l, n in (("r", 4), ("s", 16), ("k", 16)))


class Below(World):
    """The moment of a call that a function of the game makes from another moment, with the memory as it is then. The frames of that function go to
    FRAMES, because the function called starts at the top of the stack again; an address in the copy of its code (of a text, say) becomes the game's."""

    def __init__(self, base, cpu, c, call):
        self.seed, self.image, self.mood, self.base, self.depth, self.shot, self.tls = base.seed, base.image, base.mood, base, base.depth + 1, base.shot, base.tls
        self.way = base.way + [call]
        self.regions, self.over = base.regions, dict(getattr(base, "over", ()))
        lo, hi, by = c.sp, SP + 0x100, FRAMES + self.depth * STACK_SIZE - STACK
        one = lambda v: v + by if lo <= v < hi else cpu.real(v)
        for p in cpu.touched | cpu.e.written():
            if not STACK <= p < STACK + STACK_SIZE and p != gamecpu.RET:
                try:
                    self.over[p] = changed(cpu.uc.mem_read(p, PAGE), one)
                except UcError:                                                # (a write to a place that is not there)
                    pass
        frame = range(lo & -PAGE, SP + PAGE, PAGE)
        self.over.update((p + by, changed(cpu.uc.mem_read(p, PAGE), one)) for p in frame)
        more = {p + by >> 12 for p in frame}
        self.real, self.bits = base.real | more, bitmap(more, base.bits)
        self.given = [one(v) for v in c.r], list(c.s), [one(v) for v in c.stack]

    def page(self, p):
        return self.over[p] if p in self.over else self.base.page(p)

    def region(self, a, n):
        got = bytearray(self.base.region(a, n))
        for p, d in self.over.items():
            if a <= p < a + n:
                got[p - a:p - a + PAGE] = d
        return bytes(got)

    def entry(self, usa, sig):
        return tuple(map(list, self.given))


def load(folders, g, base):
    """{function (USA): its moments} of these folders; each is made when it is called"""
    made, out, stores = {}, collections.defaultdict(list), [Store(p) for p in folders]
    twice = [n for n, k in collections.Counter(s.name for s in stores).items() if k > 1]
    if twice:
        raise ValueError("two folders with the name %s: a report could not say which of them it means" % twice[0])
    for s in stores:
        with open(s.path + "/names.json", "rb") as f:
            raw = f.read()
        names = made[raw] = made.get(raw) or Names(g, json.loads(raw))         # (one for all the moments of one build)
        for n, shot in enumerate(s.shots):
            out[int(shot["func"], 16)].append(functools.partial(Live, s, shot, names, base, n))
    return dict(out)


def extent(c, eu):
    """the function at eu as below() runs it: where its code runs on into another function, that is a call"""
    g = c.g
    if eu not in c.alone:
        f = Function(g, eu)
        on = g.starts[bisect.bisect_right(g.starts, f.start):bisect.bisect_left(g.starts, f.end)]
        c.alone[eu] = Function(g, eu, on) if on else f
    return c.alone[eu]


def below(c, u, world, want, inside=None):
    """[(function, its moment)] for the calls that the game's function u makes from this moment, those of which want(function, the how manieth call) is true.
    inside: gets for each call, one after the other, (the function called, all functions that run in it)"""
    g, cpu, out, count = c.g, c.game, [], itertools.count()
    eu = g.addr(u)
    if eu not in g.end or eu in g.thumb:
        return out

    def ran():
        if inside:
            inside[-1][1].update(g.usa[a] for a in cpu.e.blocks() if a in g.end and a in g.usa)

    def at(q):
        to, n = g.usa.get(q.target) if q.known else None, next(count)
        if inside is not None:
            ran()
            inside.append((to, {to} - {None}))
        if to is not None and want(to, n):
            out.append((to, Below(world, cpu, q, "%08X.%d" % (u, n))))
    cpu.forget()
    cpu.seed(world)
    cpu.refs, cpu.inside, cpu.at_call, cpu.e.z.quiet = (), (), at, 1
    if inside is not None:
        cpu.e.watch_blocks(gamecpu.ALIAS, RO - TEXT, TEXT)
    try:
        cpu.run(extent(c, eu), world.entry(u, c.t.sig.get(eu) or {"p": (), "sret": False}), {}, (), False)
        ran()
    finally:
        cpu.at_call, cpu.e.z.quiet = None, 0
        cpu.e.watch_blocks()
        cpu.restore()
        cpu.forget()
    return out


def name(make):
    """the name of the moment that make() makes, one of load()"""
    a = getattr(make, "args", ())
    return "%s:%d" % (a[0].name, a[-1]) if a else "the moment given"


def way(world):
    """the name of a moment, for go(): 'tour:17>00490B60.5>004D033C.2' is what a function gets from call 2 of 004D033C, when that runs as call 5 of
    00490B60 has it, which runs from moment 17 of the folder tour (all counted from 0)"""
    return ">".join(world.way)


def go(c, moments, place):
    """(function, moment) of the place with this name"""
    first, *calls = place.split(">")
    for u, some in moments.items():
        for make in some:
            if name(make) == first:
                m = make()
                for call in calls:
                    f, k = call.split(".")
                    if int(f, 16) != u:
                        raise ValueError("%s: this is a moment of %08X, not of %s" % (place, u, f))
                    got = below(c, u, m, lambda to, i: i == int(k))
                    if not got:
                        raise ValueError("%s: %s makes no such call" % (place, call))
                    u, m = got[0]
                return u, m
    raise ValueError("%s: no such moment" % place)


def merge(out, u, r):
    """adds the record r of function u to those in `out`. One of a check that did not come to its end ("lost") takes nothing away from the others, nor they from it"""
    q, done = out.get(u), lambda x: "runs" in x and "untested" not in x
    if q is None or not done(q) or not done(r):
        out[u] = {**(q or {}), **r, **({} if q is None or done(r) else q)}
        if done(r) or q and done(q):
            out[u].pop("untested", None)
    else:
        for x in ("runs", "same", "diff", "wild", "shift", "yes", "nan", "gameruns", "time"):
            q[x] = q.get(x, 0) + r.get(x, 0)
        for x in ("why", "upper", "unread", "kinds", "soft", "ignored", "left", "expand", "lacks"):
            q[x] += [w for w in r.get(x, ()) if w not in q[x]][:8]
        for x in ("known", "part"):
            for w, n in r[x].items():
                q[x][w] = q[x].get(w, 0) + n
        for w, some in r["such"].items():
            q["such"][w] = [*q["such"].get(w, ()), *(x for x in some if x not in q["such"].get(w, ()))][:40]
        for x in ("seen", "asked"):
            q[x] = sorted({*q[x], *r[x]})
        q["ways"] = len(q["seen"]), 2 * len(q["asked"])
        q["places"] = {**r.get("places", {}), **q.get("places", {})}
    if q is not None and ("lost" in q or "lost" in r):
        out[u]["lost"] = q.get("lost", []) + r.get("lost", [])


class Limit:
    """on how many moments each function has been checked, for all processes"""

    def __init__(self, count, place, most):
        self.count, self.place, self.most = count, place, most                 # an array with a lock; {function: its place there}; 0: any number

    def left(self, f):
        return not self.most or self.count[self.place[f]] < self.most

    def take(self, f):
        with self.count.get_lock():
            ok = self.left(f)
            self.count[self.place[f]] += ok
        return ok

    def back(self, f):
        with self.count.get_lock():
            self.count[self.place[f]] -= 1


def walk(c, u, moments, budget, down, tell, limit, obj=None, skip=(), share=1, checked=(), owed=()):
    """Checks function u on these moments, [(number, how it is made)], and with `down` all that it calls from there as well: every function that runs in one of them,
    each on up to `down` moments (at most `share` of them out of one). tell(function, record) gets the results, tell(function, (number, what, place)) what comes next;
    skip: what is left out, because the checker has stopped there before. A moment that is gone through again after that: checked: the places that have been,
    owed: {the place where it stopped: the function}, which has its share already. -> the functions that ran"""
    objs, ran, missed = c.t.objs, set(), collections.Counter()
    own = {f for f in objs if f == u or objs[f][3] not in ("native/sdk", "native/runtime")}     # (those do on purpose what the 3DS does not)
    c.know, c.most, owed = {}, 100 if down else 600, dict(owed)

    def may(f, *what):
        tell(f, what)
        return what[1:] not in skip

    def check(f, i, m):
        if not may(f, i, "check", way(m)):
            return
        began, c.t.live = time.time(), {f: [m]}
        r = c.check(f, budget, obj if f == u else None)
        r["time"], r["path"], r["kind"] = round(time.time() - began, 2), objs[f][1], objs[f][3]
        if "why" in r:
            r["places"] = dict.fromkeys(r["why"] + r["upper"], way(m))         # {a difference: where it was seen first}
        tell(f, r)
        c.forget()

    def go_down(f, i, m):
        """from this moment of f into the calls in which something runs that needs more moments, a few at a time: each keeps the memory as it is then"""
        if way(m) in checked:
            taken[f] += 1
        elif owed.pop(way(m), None) or needed(f) and limit.take(f):
            taken[f] += 1
            check(f, i, m)
        inside = []
        if may(f, i, "down", way(m)):
            below(c, f, m, lambda to, n: False, inside)
        ran.update(*(some for _, some in inside))
        order = [n for n, (to, _) in enumerate(inside) if to is not None]
        random.Random(way(m)).shuffle(order)                                   # (not always the first ones)
        while order:
            follow, hope = {}, collections.Counter()
            while order and len(follow) < 16:
                n = order.pop()
                some = {q for q in inside[n][1] if needed(q) and taken[q] + hope[q] < share}
                if some:
                    follow[n] = some
                    hope.update(some)
            for n, (to, there) in zip(sorted(follow), below(c, f, m, lambda to, n: n in follow) if follow else ()):
                had = {q: taken[q] for q in follow[n] if needed(q)}
                if had:
                    go_down(to, i, there)
                missed.update(q for q in had if taken[q] == had[q] and limit.left(q))         # (what Thumb code calls, say, is not got to this way)
    needed = lambda f: f in own and (limit.left(f) or f in owed.values()) and taken[f] < share and missed[f] < 6
    for i, moment in moments:
        taken = collections.Counter()
        if not may(u, i, "moment", name(moment)):
            continue
        try:
            m = moment()
        except (OSError, ValueError) as e:                                     # (its memory is not there, or not to be read)
            tell(u, {"lost": ["%s (%s)" % (name(moment), e)], "path": objs[u][1], "kind": objs[u][3]})
            continue
        if down:
            go_down(u, i, m)
        else:
            check(u, i, m)
        while owed:                                                            # (it did not get there again)
            place, f = owed.popitem()
            limit.back(f)
            tell(f, {"lost": [place], "path": objs[f][1], "kind": objs[f][3]})
    return ran & own
