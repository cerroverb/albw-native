"""Finds inputs that take a function of the game through its branches: runs it, looks at the conditions that have only gone
one way so far, finds where the two compared values came from (memory, an argument, a call's result) and changes them."""
import collections
import random
from .gamecpu import SP, STACK, valid
from .program import DATA, IMAGE_END, holds
from .world import FRESH, FRESH_SIZE, HEAP, fbits, flt

M = 0xFFFFFFFF


def sgn(v):
    return (v & M ^ 0x80000000) - 0x80000000


def usual(v):
    """does v look like a float"""
    return 0x35800000 <= v & 0x7FFFFFFF < 0x4E800000


def below(v):
    """a number below 0 to compare v with: -1, or -v if v looks like a float"""
    return v ^ 0x80000000 if usual(v) else M


def flags(kind, a, b):
    """NZCV of a comparison (None: not modelled)"""
    if kind == "fcmp":
        x, y = flt(a), flt(b)
        return 3 if x != x or y != y else 6 if x == y else 8 if x < y else 2
    if kind in ("cmp", "rsb"):
        if kind == "rsb":
            a, b = b, a
        r = a - b & M
        return (r >> 31) << 3 | (r == 0) << 2 | (a >= b) << 1 | ((a ^ b) & (a ^ r)) >> 31
    if kind in ("cmn", "adds"):
        r = a + b & M
        return (r >> 31) << 3 | (r == 0) << 2 | (a + b > M) << 1 | (~(a ^ b) & (a ^ r) & M) >> 31
    r = {"tst": a & b, "teq": a ^ b, "orr": a | b, "bic": a & ~b & M, "mov": a ^ b, "lsl": a << (b & 63) & M, "lsr": a >> (b & 63) if b < 32 else 0,
         "asr": sgn(a) >> min(b & 63, 31) & M}.get(kind)
    if r is None:
        return None
    c = 0
    if kind == "lsl" and 0 < b <= 32:
        c = a >> 32 - b & 1
    elif kind == "lsr" and 0 < b <= 32:
        c = a >> b - 1 & 1
    return (r >> 31) << 3 | (r == 0) << 2 | c << 1


def wanted(kind, cc, out, a, b, ops):
    """[(which operand, new value)] that make condition cc come out as `out`"""
    got = []
    if kind == "fcmp":
        x, y = flt(a), flt(b)
        tries = [(0, v) for v in (b, fbits(y + 1.0) if abs(y) < 1e6 else 0, fbits(y - 1.0) if abs(y) < 1e6 else 0, fbits(y + 0.01) if abs(y) < 1e6 else 0, fbits(y - 0.01) if abs(y) < 1e6 else 0)]
        tries += [(1, v) for v in (a, fbits(x + 1.0) if abs(x) < 1e6 else 0, fbits(x - 1.0) if abs(x) < 1e6 else 0)]
    elif kind == "adds" and b < 0x10000 and not 0 < a < 0x10000:               # an object's address + an offset is never 0
        return []
    elif kind in ("cmp", "cmn", "adds", "rsb", "teq", "mov"):
        n = -b & M if kind in ("cmn", "adds") else b
        o = -a & M if kind in ("cmn", "adds") else a
        # (one below 0 early: a text may compare with a sign where the game does not, or the other way round)
        tries = [(0, v & M) for v in (n, n + 1, below(n), n - 1, n + 16)] + [(1, v & M) for v in (o, o + 1, o - 1)] + [(0, fbits(flt(n) + 1) if usual(n) else 5), (0, 0)]
    elif kind in ("tst", "bic"):
        k = b if kind == "tst" else ~b & M
        tries = [(0, a & ~k), (0, a | k), (0, a | (k & -k)), (0, a | 0x80000000), (0, 0)]
        if kind == "tst":
            tries += [(1, b & ~a), (1, b | a)]
    elif kind in ("lsl", "lsr", "asr"):
        tries = [(0, a ^ 1 << i) for i in ((31 - b, 32 - b) if kind == "lsl" else (b - 1, b)) if 0 <= i < 32] + [(0, 0), (0, M)]
    elif kind == "orr":
        tries = [(0, 0), (1, 0), (0, 1)]
    else:
        return []
    for w, v in tries:
        if ops[1 + w][0] == "i":
            continue
        f = flags(kind, v if w == 0 else a, v if w == 1 else b)
        if f is not None and holds(cc, f) == out and (w, v) not in got:
            got.append((w, v))
    return got


def limits(z, v, isfloat, how="z"):
    """values at the edges of what a load of z bytes (or a float) can give: a sign or a width that ours has wrong shows there. how: a byte or a short
    in a register, without a sign (z), with one (s)"""
    if isfloat or z == 4 and below(v) != M:                                    # (or looks like one: nobody knows)
        return (v ^ 0x80000000 if v & 0x7FFFFFFF else 0xBF800000), 0, 0x80000000 if isfloat else M
    if z == 4:
        return 0, M
    top = {1: (0x80,), 2: (0x180, 0x8000)}[z]
    return (0,) + ((*top, (1 << 8 * z) - 1) if "z" in how else ()) + ((*(-x & M for x in top), M) if "s" in how else ())


def inputs_only(run, i, j):
    """for each access i..j: is it a read of something that the run has not written before"""
    wrote, out = set(), []
    for n, (w, a, _, _) in enumerate(run.log(0, j)):
        if w:
            wrote.add(a & ~3)
        if n >= i:
            out.append(not w and a & ~3 not in wrote)
    return out


def sources(run, regs, floats, value, pos, ncalls, isfloat, truth=lambda c: False):
    """[(patch key, its value now, 'int' if it was converted)] of places the value may have come from, nearest first
    truth(call): does the called function only give 0 or 1"""
    out, seen, late = [], set(), []
    calls = [(c.log1, n, c) for n, c in enumerate(run.calls[:ncalls])]
    k, i = len(calls) - 1, pos

    def call():
        _, n, c = calls[k]
        if c.res[0] == value == 0 and n < ncalls - 1:
            late.append((("c", c.key, "r0"), value, None))                     # (many things are 0: the last call's result first)
        elif c.res[0] == value:
            inside = c.known and any(not w and x == value and z <= 4 and not STACK <= a < STACK + 0x40000 for w, a, z, x in run.log(c.log0, min(c.log1, pos)))
            (late if inside and value > 1 and not truth(c) else out).append((("c", c.key, "r0"), value, None))  # (read by the called function: rather that word)
        elif c.res[2] == value:
            out.append((("c", c.key, "s0"), value, None))
    log, own = run.log(max(0, pos - 600), pos), inputs_only(run, max(0, pos - 600), pos)
    for (w, a, z, v), mine in zip(reversed(log), reversed(own)):
        i -= 1
        while k >= 0 and calls[k][0] > i:
            call()
            k -= 1
        if len(out) >= 4:
            return out + late
        if w or STACK <= a < SP or not mine:
            continue
        if SP <= a < SP + 64:
            key = ("k", (a - SP) // 4)
            if v == value and z == 4 and key not in seen:
                seen.add(key)
                out.append((key, v, None))
            continue
        key = ("m", a, z)
        if key in seen:
            continue
        if v == value or z < 4 and (v ^ 1 << 8 * z - 1) - (1 << 8 * z - 1) & M == value:
            seen.add(key)
            out.append((key, v, None))
        elif isfloat and z <= 4 and v < 0x100000 and fbits(float(v)) == value:
            seen.add(key)
            out.append((key, v, "int"))
    while k >= 0 and len(out) < 4:
        call()
        k -= 1
    out += late
    out += [(("r", j), v, None) for j, v in enumerate(regs) if v == value]
    out += [(("s", j), v, None) for j, v in enumerate(floats) if v == value]
    return out


class Explorer:
    """All runs of one function: for every new way through it, `found(run, inputs)` is called."""

    def __init__(self, cpu, f, found):
        self.cpu, self.f, self.found = cpu, f, found
        self.bits, self.often, self.any, self.tried, self.shaken, self.runs, self.words = 0, [0, 0, 0], 0, {}, {}, 0, []
        self.cases = {at: set() for at in f.tables}                            # switches: the numbers they have got
        self.edged, self.level = {}, set()                                     # {(comparison, which value of `edges`): inputs that gave it}; had equal ones
        self.loaded, self.edge = set(), False                                  # (load, as a float, which value of its edges) tried; is this run one of those
        self.args = ()                                                         # (key, is it a float) of the parameters that are whole words
        self.narrow = {}                                                       # {key: (bytes, 0 for a bool; how it is made a word: 'z', 's' or both)} of the others
        self.closed = ()                                                       # registers that are none of its inputs
        self.within = {}                                                       # {key: (lowest, highest) number that its callers can give}
        self.kept = None, {}
        self.real = set()                                                      # words of the memory that it loads into float registers
        some = {o[1] for _, s in f.special.values() if s and s[0] in ("cmp", "teq") for o in s[1:] if o[0] == "i"}
        self.numbers = tuple(sorted(x for x in some if 0 < x < 0x10000))[:16]  # that it compares something with

    def went(self, at):
        """the ways that the condition at `at` went: 2 it was true, 4 it was not"""
        ways = 0
        for slot in self.cpu.slot.get(at, ()):
            ways |= self.bits >> 8 * slot & 6
        return ways

    def covered(self, at, out):
        return self.went(at) & (2 if out else 4)

    def ways(self, parts):
        """(ways its conditions went, ways there are)"""
        return sum(bin(self.went(p)).count("1") for f in parts for p, (c, _) in f.special.items() if c != 14), sum(f.ways for f in parts)

    def seen(self, parts):
        """the ways its conditions went, one by one, and where the conditions are"""
        asked = sorted({p for f in parts for p, (c, _) in f.special.items() if c != 14})
        return [p | w for p in asked for w in (0, 1) if self.covered(p, w)], asked

    def count(self, bits):
        for i in range(len(self.often) - 1, 0, -1):
            self.often[i] |= self.often[i - 1] & bits
        self.often[0] |= self.bits & bits
        self.bits |= bits

    def once(self, inputs, patches, expand):
        """a run whose repairs are all made before it starts"""
        p, left = dict(patches), 40
        while True:
            run = self.cpu.run(self.f, inputs, p, expand, left > 0)
            again = self.cpu.changed or run.wild and self.cpu.denied and left > 0
            self.runs += 0.25 if again else 1                                  # (one with many calls and accesses takes long)
            self.runs += (self.cpu.e.z.n + 100 * len(run.calls)) // 8000
            if run.wild and self.cpu.denied and left > 0:                      # a 0 chosen for a condition is used as an address: not on this way, then
                del p[self.cpu.denied]
                left -= 1
                self.cpu.restore()
                continue
            if not self.cpu.changed:
                return run, p
            left -= 1 if self.cpu.changed is True else 0.2                     # (one call's result at a time)
            self.cpu.restore()

    def step(self, patches, always=False):
        """one run; compared when it goes a new way (or one that was compared less than four times). -> inputs that may lead on"""
        run, p = self.once(self.inputs, patches, self.expand)
        goals, clean = [], not run.nan and not run.wild                        # (a way seen only in an impossible run does not count as seen)
        fresh = run.bits & ~(self.bits if clean else self.any)
        events = self.cpu.e.events()
        level = {last for _, _, _, last, a, b, _, _ in events if last and a == b} - self.level if clean else ()     # equal for the first time
        if always or fresh or level or clean and run.bits & ~self.often[-1]:
            self.level.update(level)
            self.found(run, self.inputs)
            if clean:
                self.count(run.bits)
        if always or fresh:
            self.any |= run.bits
            goals = self.goals(run, self.inputs, p, events)
            near = {}                                                          # what was read shortly before a condition that has only gone one way
            for at, out, _, last, _, _, pos, _ in events[::-1]:
                goal = (at, not out)
                if last and goal not in near and len(near) < 40 and not self.covered(*goal):
                    near[goal] = [(a, z, v) for w, a, z, v in run.log(max(0, pos - 30), pos) if not w and z <= 4 and not STACK <= a < STACK + 0x40000][-10:]
            self.hot.append((near, p))
            if clean:
                self.deep.append((bin(run.bits).count("1"), len(run.calls), len(self.deep), run.bits, p))
        self.cpu.restore()
        return goals

    def seed(self, world, inputs, budget, expand=()):
        rng = random.Random(world.seed)
        self.inputs, self.expand, self.hot, self.deep, self.opened = inputs, expand, [], [], set()
        self.end = self.runs + budget
        self.turn([{}])
        self.shake(rng)
        # from the inputs that get furthest: each comparison's edges, each condition turned alone, each load's edges; again from what that leads to
        left, done = [2 * budget, budget, budget], set()
        for _ in range(4):
            before, some = self.bits, [p for p in self.furthest() if id(p) not in done]
            done |= {id(p) for p in some}
            for k, one in enumerate((self.compared, self.alone, self.at_edges)):
                began = self.runs
                self.end = began + left[k]
                for p in some[:24 - 6 * k]:
                    if self.runs < self.end:
                        self.turn(one(p))
                left[k] -= self.runs - began
            if self.bits == before:
                break
        # ways compared less than four times: the same inputs with other numbers
        for _ in range(12):
            if self.runs < self.end and self.bits & ~self.often[-1] and self.deep:
                q = self.mutate(rng, rng.choice(self.deep)[4], ())
                if q:
                    self.step(q)

    def turn(self, queue):
        """turns every condition that has only gone one way"""
        while queue and self.runs < self.end:
            queue = self.step(queue.pop(0), not self.hot) + queue

    def shake(self, rng):
        """where the compared values are not copies of an input: words that were read before the condition get other values at random"""
        while self.runs < self.end:
            left = [(goal, words, p) for near, p in self.hot[::-1] for goal, words in near.items() if not self.covered(*goal) and self.shaken.get(goal, 0) < 40]
            if not left:
                break
            for goal, words, p in left[:60]:
                if self.runs >= self.end:
                    break
                if self.covered(*goal):
                    continue
                self.shaken[goal] = self.shaken.get(goal, 0) + 1
                q = self.mutate(rng, p, words)
                if q is None:
                    self.shaken[goal] = 40
                    continue
                for g in self.step(q)[:6]:
                    if self.runs < self.end:
                        self.step(g)

    def furthest(self):
        """the inputs that get furthest: two, then those that go the most ways the others do not go"""
        left, some, todo = sorted(self.deep, key=lambda d: d[:3]), [], 0
        while left and len(some) < 24:
            d = left.pop() if len(some) < 2 else max(left, key=lambda d: bin(d[3] & ~todo).count("1"))
            if len(some) >= 2:
                if not d[3] & ~todo:
                    break
                left.remove(d)
            some.append(d[4])
            todo |= d[3]
        return some

    def alone(self, p):
        """each condition of a run turned alone (a wrong one may only matter when all others hold). -> inputs that may lead on"""
        run, p = self.once(self.inputs, p, self.expand)
        todo, new = self.goals(run, self.inputs, p, self.cpu.e.events(), True), []
        self.cpu.restore()
        for q in todo:
            if self.runs < self.end:
                new += self.step(q, True)
        return new

    def compared(self, p):
        """each comparison of a run at its edges. -> inputs that may lead on"""
        run, p = self.once(self.inputs, p, self.expand)
        todo, new = self.edges(run, self.inputs, p, self.cpu.e.events()), []
        self.cpu.restore()
        for q, spec, v, more in todo:
            if q and self.runs < self.end:
                new += self.step(q, True)
                if any(last == spec and a == v for _, _, _, last, a, _, _, _ in self.cpu.e.events()):
                    continue
            for key, q, x, y in more:                                          # (it was not a copy of that input)
                if self.runs < self.end:
                    new += self.step(self.aim(q, key, spec, v, x, y), True)
        return new

    def aim(self, p, key, spec, v, x0, y0):
        """moves the float input `key` until comparison `spec` gets the value v. It had y0 with the input x0; from there on along the line through the last
        two (a sum is rounded, the first try only comes near; a sign may be turned round on the way)"""
        for _ in range(5):
            _, q = self.once(self.inputs, p, self.expand)
            now = next((a for _, _, _, last, a, _, _, _ in self.cpu.e.events() if last == spec), None)
            self.cpu.restore()
            if now == v or key not in p:
                break
            x = flt(p[key])
            if now is None:                                                    # just past the end of the way there: one step back
                if abs(x) < 1e-6:
                    break
                p = {**p, key: p[key] + (-1 if (x > 0) == (x > x0) else 1) & M}
                continue
            y = flt(now)
            if not (x != x0 and abs(y - y0) < 1e8 and 1e-6 < abs((y - y0) / (x - x0)) < 1e6):
                break
            to = x + (flt(v) - y) * (x - x0) / (y - y0)
            if not abs(to) < 1e8:
                break
            x0, y0, p = x, y, {**q, key: fbits(to)}
        return p

    def at_edges(self, p):
        """each parameter, each load and each called function's result of a run gets the values at the edges of its kind, a byte or a short also the
        numbers that the function compares something with (a letter that ours lets through where the game does not)"""
        run, p = self.once(self.inputs, p, self.expand)
        now = lambda key: p.get(key, self.inputs["rsk".index(key[0])][key[1]])
        todo = [(key, key, 4, now(key), isfloat, "") for key, isfloat in self.args] + [(key, key, z, now(key), 0, how) for key, (z, how) in self.narrow.items() if z]
        for slot, a, z, v in self.cpu.e.loads():
            if z <= 4 and not a & z - 1 and self.cpu.may_change(a):
                todo.append((slot, ("k", (a - SP) // 4) if SP <= a < SP + 64 else ("m", a, z), z, v, self.cpu.e.fload[slot], "z"))
        todo += [((c.at, i), ("c", c.key, i), 4, v, i == "s0", "") for c in run.calls for i, v in self.cpu.gives(c)]
        pages = {a >> 12 for _, a, _, _ in run.log(0)}
        self.cpu.restore()
        new = []
        for slot, key, z, v, isfloat, how in todo:
            if z == 4 and valid(v) and v >> 12 in pages:                       # (an address that was followed)
                continue
            real = isfloat or z == 4 and usual(v)                              # (its edges are others: a word may be looked at both ways)
            for n, x in enumerate(limits(z, v, isfloat, how) + (self.numbers if z < 4 and key[0] == "m" else ())):
                if (slot, real, n) not in self.loaded and self.runs < self.end and self.possible(run, key, x):
                    self.loaded.add((slot, real, n))
                    if x != v:
                        self.edge = True
                        new += self.step({**p, key: x}, True)
                        self.edge = False
        return new

    def goals(self, run, inputs, p, events, every=False):
        """inputs that may turn a condition that has only gone one way (every: any condition, one input for each)"""
        out, regs, floats = [], [p.get(("r", i), v) for i, v in enumerate(inputs[0])], [p.get(("s", i), v) for i, v in enumerate(inputs[1])]
        self.words = [(a, z, v) for w, a, z, v in run.log(0, 1500) if not w and z <= 4 and not STACK <= a < STACK + 0x40000][:400]
        self.real |= {a for slot, a, z, _ in self.cpu.e.loads() if self.cpu.e.fload[slot] == 1}
        done, specs, times, first = set(), self.cpu.specs, collections.Counter(e[:2] for e in events), {}
        for e in events if not every else ():                                  # a loop: what may end it the first time round as well
            if times[e[:2]] > 2 and not times[e[0], 1 - e[1]]:
                first.setdefault(e[0], e)
        for i, (at, went, spec, last, a, b, pos, ncalls) in enumerate([*first.values(), *events[::-1]]):
            if at in self.cases and last:                                      # a switch: each of its cases
                self.cases[at].add(a)
                if specs[last - 1][1][0] == "cmp" and b < 200 and at not in self.opened:
                    self.opened.add(at)
                    out += [q for k in range(b + 1) if k not in self.cases[at] for q in self.moved(run, p, regs, a, k, pos, ncalls)[:1]]
            goal = (at, not went)
            if goal in done or last == 0 or not every and (self.covered(*goal) or self.tried.get(goal, 0) >= 24):
                continue
            if i >= len(first):
                done.add(goal)
            c, ops = specs[spec - 1][0], specs[last - 1][1]
            kind, n = ops[0], 0
            if kind == "cmp" and not every:                                    # floats made whole numbers: the place of something in a grid
                for x, y, w in ((a, b, 0), (b, a, 1)):
                    if abs(sgn(x)) < 0x100000 and abs(sgn(y)) < 0x100000 and self.cpu.e.noted(x):
                        v = next((v for q, v in wanted(kind, c, not went, a, b, ops) if q == w), None)
                        out += self.whole(run, p, floats, sgn(x), sgn(v), pos) if v is not None else []
            for w, v in wanted(kind, c, not went, a, b, ops):
                q = self.given(run, p, regs, floats, a if w == 0 else b, v, pos, ncalls, kind == "fcmp", self.tried.get(goal, 0) // 3)
                if q:
                    out.append(q)
                    n += 1
                    both = self.together(run, p, a if w == 0 else b, v, pos) if not every else None
                    if both and both != q:
                        out.append(both)
                if n >= (2 if every else 4):
                    break
            if n == 0:
                bits = kind == "cmp" and usual(b) and (usual(a) or not a & 0x7FFFFFFF)      # (floats compared as whole numbers)
                for w, v in wanted(kind, c, not went, a, b, ops)[:4 if bits else 3]:
                    q = [x for _, x, _ in self.shifted(run, p, floats, a if w == 0 else b, v, pos)] if bits or kind == "fcmp" else self.moved(
                        run, p, regs, a if w == 0 else b, v, pos, ncalls)
                    out += q
                    n += len(q)
            self.tried[goal] = self.tried.get(goal, 0) + max(1, n // 2)
        return out

    def edges(self, run, inputs, p, events):
        """[(input or None, comparison, value, more for `aim`)] that give every comparison equal values and, a whole number's, a negative one:
        `<` for `<=`, a sign where the game has none"""
        out, regs, floats = [], [p.get(("r", i), v) for i, v in enumerate(inputs[0])], [p.get(("s", i), v) for i, v in enumerate(inputs[1])]
        for _, _, _, last, a, b, pos, ncalls in events[::-1]:
            kind, x, _ = self.cpu.specs[last - 1][1] if last else ("", None, None)
            if kind not in ("cmp", "fcmp") or x[0] == "i":
                continue
            bits = kind == "cmp" and usual(b) and (usual(a) or not a & 0x7FFFFFFF)
            for w, v in enumerate((b, below(b), 0x80000000)[:1 + (kind == "cmp") + bits]):         # (-0.0 is below 0 with a sign and big without)
                n = self.edged.get((last, w), 0)
                if v != a and n < 2:
                    q = self.given(run, p, regs, floats, a, v, pos, ncalls, kind == "fcmp")
                    if kind == "cmp" and not bits:
                        q = q or next(iter(self.moved(run, p, regs, a, v, pos, ncalls)), None)
                    more = [(*q, flt(a)) for q in self.shifted(run, p, floats, a, v, pos)[:3]] if bits or kind == "fcmp" else ()
                    if q or more:
                        out.append((q, last, v, more))
                        self.edged[last, w] = n + 1
        return out

    def given(self, run, p, regs, floats, now, v, pos, ncalls, isfloat, skip=0):
        """the input that turns the compared value `now` into v, when it is a copy of one. skip: not the first ones, they were no help"""
        got = None
        for key, old, how in sources(run, regs, floats, now, pos, ncalls, isfloat, lambda c: c.known and self.cpu.limits(c.target) == (0, 1)):
            if v >= 0xFFFF0000 and (HEAP <= old < FRESH + FRESH_SIZE or DATA <= old < IMAGE_END):
                continue                                                       # an object's address does not become a small negative number
            if not self.possible(run, key, v):
                continue
            q = dict(p)
            if key[0] == "m" and key[2] < 4:
                if v >= 1 << 8 * key[2] and v < M - 0x7F:
                    continue
                q[key] = v & (1 << 8 * key[2]) - 1
            elif how == "int":
                q[key] = max(0, int(flt(v))) if abs(flt(v)) < 1e6 else 0
            else:
                q[key] = v
            if q != p:
                got, skip = q, skip - 1
            if q == p or skip < 0:
                break
        return got

    def together(self, run, p, now, v, pos):
        """the input that turns all words that have this value now into v: two that had to be equal stay equal. None: there is only one"""
        same = [("m", a, z) for w, a, z, x in run.log(max(0, pos - 200), pos) if not w and x == now and z == 4 and self.cpu.may_change(a) and not SP <= a < SP + 64]
        if now < 0x100 or len(set(same)) < 2 or not all(self.possible(run, k, v) for k in same):
            return None
        return {**p, **dict.fromkeys(same, v)}

    def possible(self, run, key, v):
        """can the input `key` have the value v: a bool is no other number (and the emulated x87 makes tiny floats 0)"""
        if key[0] == "s" or key[2:] == ("s0",):                                # no float is a tiny number or none
            return not 0 < v & 0x7FFFFFFF < 0x800000 and v & 0x7FFFFFFF <= 0x7F800000
        if key in self.closed or key in self.within and not self.within[key][0] <= sgn(v) <= self.within[key][1]:
            return False
        if key in self.narrow:
            z, how = self.narrow[key]
            n = 8 * z
            return v < 2 if not z else v < 1 << n - ("z" not in how) or "s" in how and v >= (1 << 32) - (1 << n - 1)
        if key[0] != "c":
            return True
        c = next((c for c in run.calls if c.key == key[1]), None)
        if c is None or v > 1 and self.cpu.result_use(c.at) == "bool" and not (c.known and self.cpu.limits(c.target)):
            return c is None
        if v > 1 and c.known and self.cpu.bool(c.target):
            return False
        return not c.known or (v < 2 or not self.cpu.small(c.target)) and self.cpu.fit(c.target, v) == v

    def moved(self, run, p, regs, now, v, pos, ncalls):
        """inputs that turn the compared value `now` into v: when it is one of them, or one of them plus a number. Else the words read last are
        tried: `now` may be one of them plus another one (a list's next element minus the place of the link in it)."""
        got = [(key, old) for key, old, how in sources(run, regs, (), now, pos, ncalls, False) if not how][:1]
        if not got:
            near = [(("m", a, z), x) for w, a, z, x in run.log(max(0, pos - 12), pos)[::-1] if not w and z <= 4 and not STACK <= a < STACK + 0x40000][:3]
            more = [(("c", c.key, "r0"), c.res[0]) for c in run.calls[:ncalls][-1:]] + [(("r", i), x) for i, x in enumerate(regs)]
            got = [(key, old) for key, old in near + more if (now - old + 0x8000 & M) < 0x10000][:1] or [q for q in near if q[0][2] == 4][:2]
        out = []
        for key, old in got:
            new = old + v - now & M
            if self.possible(run, key, new) and (key[0] != "m" or key[1] not in self.real or usual(new) or not new & 0x7FFFFFFF):
                out.append({**p, key: new & (1 << 8 * key[2]) - 1 if key[0] == "m" else new})
        return out

    def changed(self, run):
        """{address: the value that was there first} of the words that a run read and then wrote, called functions included"""
        if self.kept[0] is not run:
            first, both = {}, {}
            for w, a, z, x in run.log(0):
                if z == 4 and a not in both:
                    if not w:
                        first.setdefault(a, x)
                    elif a in first:
                        both[a] = first[a]
                    else:
                        both[a] = None
            self.kept = run, {a: x for a, x in both.items() if x is not None and self.cpu.may_change(a) and not STACK <= a < STACK + 0x40000}
        return self.kept[1]

    def shifted(self, run, p, floats, now, v, pos):
        """[(which one, input, its value now)], the same for floats: those that the function has read and that are next to the value now, moved by the difference (a speed less the
        fall of a frame), and those it has read last, by the ratio (a share of a time). None beyond 100 million: the game has no such numbers"""
        d = flt(v) - flt(now)
        if not abs(d) < 1e6:
            return []
        words = {("m", a, z): x for _, a, z, x in self.cpu.e.loads() if z == 4 and self.cpu.may_change(a) and not STACK <= a < STACK + 0x40000}
        words.update({("s", i): x for i, x in enumerate(floats)})
        words = {key: x for key, x in words.items() if 1e-4 < abs(flt(x)) < 1e6}
        near = [(key, flt(x) + d) for _, key, x in sorted((abs(flt(x) - flt(now)), key, x) for key, x in words.items())[:4]]
        if flt(now) and abs(flt(v) / flt(now)) < 1e6:
            last = dict.fromkeys(key for w, a, z, _ in run.log(max(0, pos - 60), pos)[::-1] for key in [("m", a, z)] if not w and key in words)
            near[1:1] = [(key, flt(words[key]) * flt(v) / flt(now)) for key in [*last, *[k for k in words if k[0] == "s"]][:2]]
        # it, or it with the other sign, was just read where something had been added to what was there first
        old = self.changed(run)
        for a in [a for w, a, z, x in run.log(max(0, pos - 60), pos)[::-1] if not w and z == 4 and a in old and abs(flt(x)) == abs(flt(now))][:1]:
            words["m", a, 4] = old[a]
            near.insert(0, (("m", a, 4), flt(old[a]) + d))
        return [(key, {**p, key: fbits(x)}, flt(words[key])) for key, x in near if abs(x) < 1e8 and fbits(x) != p.get(key, words[key])]

    def whole(self, run, p, floats, now, v, pos):
        """inputs that may turn a whole number that was made of floats into v: the floats read last, moved by the difference, up and down"""
        d, words = v - now, {}
        for w, a, z, x in run.log(max(0, pos - 80), pos)[::-1]:
            if not w and z == 4 and self.cpu.may_change(a) and not STACK <= a < STACK + 0x40000 and (usual(x) or not x & 0x7FFFFFFF):
                words.setdefault(("m", a, z), x)
        words.update({("s", i): x for i, x in enumerate(floats[:4])} if len(words) < 4 else {})
        return [{**p, key: fbits(flt(x) + e)} for key, x in list(words.items())[:4] for e in (d, -d) if d and abs(flt(x)) < 1e6][:6]

    def mutate(self, rng, p, near):
        words = near if near and rng.random() < 0.75 else self.words
        if not words:
            return None
        q = dict(p)
        for _ in range(rng.choice((1, 1, 2, 3))):
            a, z, v = rng.choice(words)
            k = rng.randrange(6)
            if z == 4 and (k < 3 or a in self.real):
                x = flt(v)
                n = fbits(rng.choice((-x, x * 0.5, x + 1, x - 1, 0.0, x * 2, 1.0)) if x == x and 1e-6 < abs(x) < 1e6 else rng.uniform(-30, 30))
            elif k == 3:
                n = rng.choice(words)[2]
            else:                                                              # (a float with another bit of its exponent is no number of the game)
                n = rng.choice((0, 1, 2, 3, 4, 7, 0xFF, M, M - 0xFF, v ^ 1 << (31 if z == 4 and usual(v) else rng.randrange(8 * z)), v + 1, v - 1))
            q["m", a, z] = n & (1 << 8 * z) - 1
        return q
