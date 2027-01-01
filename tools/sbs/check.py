"""Checks functions: explores the game's code of each, runs ours beside it on every new way through, and says what differs."""
import collections
import concurrent.futures
import glob
import hashlib
import json
import multiprocessing
import operator
import os
import random
import re
import struct
import time
from unicorn.x86_const import UC_X86_REG_EAX, UC_X86_REG_EDX
from . import elf32
from . import engine
from . import live
from . import program
from . import reading
from . import signatures
from .explore import Explorer
from .gamecpu import ALIAS, GameCpu, LIMITS, STACK, STACK_SIZE, UNSET, valid
from .pccpu import EXACT, Missing, NOTHING, PcCpu, STUBS, arrived, beside
from .program import DATA, Game, IMAGE_END, LIBRARY, RO, TEXT, param_places
from .world import FRESH, FRESH_SIZE, HEAP, HEAP_SIZE, PAGE, TLS, worlds

NATIVE = ("runtime", "sdk", "core", "framework", "hot", "route", "game", "gameplay", "robust", "compilefix")
SUCH = 40                                       # how many texts of a known difference a record keeps


class Signatures(dict):
    """{EU address: signature}. Where the code of a function from a matched source does not read its floats in s0 and on, but what they would be in
    otherwise (a whole register, the stack), they are there (__softfp in the source, or a class of one float: the PC's compiler does not say):
    looked at when first asked for."""

    def __init__(self, sigs, g, matched):
        super().__init__(sigs)
        self.g, self.open = g, {a for a in matched if any(l[0] == "s" for p in sigs[a]["p"] for l in p[6])}

    def get(self, a, default=None):
        s = super().get(a, default)
        if a in self.open:
            self.open.discard(a)
            f, had = self.g.fn(a), {l for p in s["p"] for l in p[6]}
            if not {"s%s" % n for n in reading.float_inputs(f, 2)} & had:
                t = signatures.place({**s, "p": [["i" if p[0] == "f" else p[0], p[1], p[2], p[3], False] for p in s["p"]]})
                if {l for p in t["p"] for l in p[6]} - had & (set(self.g.takes.get(a, ())) | {"k%d" % n for n in reading.stack_inputs(f)}):
                    s = self[a] = t
        return s


class Tree:
    """what one built checkout has: the game's code, our object and signature of every function"""

    def __init__(self, tree, cache, jobs=8, old=False, log=print):
        """old: the converted text also where a native file replaces it"""
        self.tree, self.cache, self.unset = tree, cache, "zero"
        g = self.g = Game(tree)
        by = signatures.load(tree, cache + "/sigs.json", jobs, log=log)
        self.lib, own = self.library()
        self.objs = {}                              # {USA address: [object, source, signature, kind]}
        jobs = {}
        for rel, addrs in json.load(open(tree + "/decomp/jobs.json")):
            for a in addrs:
                jobs.setdefault(a, []).append(rel)
        for a, rels in jobs.items():
            rel = next((r for r in rels if self.defines(r, a)), rels[0]) if len(rels) > 1 else rels[0]
            kind = "converted" if rel.startswith("ghidra_fallback/") else "matched"
            self.objs[int(a, 16)] = [tree + "/build/decomp/obj/" + rel + ".final.o", rel, by.get("build/decomp/" + rel, {}).get("func_" + a), kind]
        linked = dict(self.objs)
        for d in NATIVE:
            for f in sorted(os.listdir(tree + "/native/" + d)):
                if f.endswith(".c"):
                    for n, s in by.get("native/%s/%s" % (d, f), {}).items():
                        m = re.fullmatch(r"func_([0-9A-F]{8})", n)
                        if m:
                            linked[int(m[1], 16)] = [tree + "/build/nobj/native/%s/%s.o" % (d, f[:-2]), "native/%s/%s" % (d, f), s, "native/" + d]
        for u, (o, d, f) in own.items():            # (a file may give several functions names of its own)
            if linked[u][3] in ("matched", "converted") if u in linked else u in g.eu:
                linked[u] = [o, "native/%s/%s" % (d, f), None, "native/" + d]
        self.sig = {}                               # {EU address: signature of the definition that is linked}
        for u, e in linked.items():
            if e[2] is None:
                e[2] = self.matched(e, by)
            if e[2] and u in g.eu:
                if u in g.places and e[3] == "converted":
                    self.put_right(e[2], g.places[u])
                if g.usa.get(g.eu[u]) == u or g.eu[u] not in self.sig:         # (two American functions can have one European address)
                    self.sig[g.eu[u]] = e[2]
        self.sig = Signatures(self.sig, g, [g.eu[u] for u, e in linked.items() if e[3] == "matched" and g.eu.get(u) in self.sig])
        self.sig.update((n, s[n]) for s in by.values() for n in EXACT if n in s)
        if old:
            for u, e in self.objs.items():
                if e[2] and u in g.places and e[3] == "converted":
                    self.put_right(e[2], g.places[u])
        else:
            self.objs = linked
        self.linked = linked
        self.alias = dict(l.split()[:2] for l in open(tree + "/build/aliases.txt") if l.strip())
        # {USA address: (bits, with a sign)}: results that callers get through an adapter which extends them (tools/boolret.py)
        with open(tree + "/build/boolret.s") as f:
            self.extends = {int(a, 16): (8 if k == "b" else 16, s == "s") for a, s, k in re.findall(r"call func_([0-9A-F]{8})__bool\n\s+mov([sz])([bw])l ", f.read())}
        self.used, self.takes = self.results()
        # what a called function takes: the table leaves out what only says how far something is shifted, what comes back from the stack, and what is handed on through a pointer
        g.takes = {a: sorted({*l, *(q for q in map(reading.WATCHED.__getitem__, self.takes.get(a, ())) if q[0] == "r")}) for a, l in g.live.items()}
        g.callers()                                                            # (made here once for all processes)

    def defines(self, rel, a):
        """does the object of this source have func_a for the others (several sources can be made for one function, one has it)"""
        try:
            return any(y[4] and y[5] and y[0].startswith("func_" + a) for y in elf32.Elf(self.tree + "/build/decomp/obj/" + rel + ".final.o").syms)
        except (OSError, ValueError):
            return False

    def fill(self, addrs, jobs):
        """Takes these functions from objects of their own, in which locals that nobody sets start with FF bytes. The build starts them at 0: there
        a copy that has got lost can look right. (Not the matched C++ sources: their objects have other names inside. Nor the port's own runtime.)"""
        self.unset, todo = "pattern", []
        os.makedirs(self.cache + "/unset", exist_ok=True)
        for u in addrs:
            o, rel, s, kind = self.objs[u]
            if rel.endswith(".c") and kind not in ("matched", "native/runtime", "native/sdk"):
                src = self.tree + ("/" if rel.startswith("native/") else "/build/decomp/") + rel
                obj = "%s/unset/%s.o" % (self.cache, rel[:-2].replace("/", "_"))
                self.objs[u] = [obj, rel, s, kind]
                todo.append((src, obj))
        with concurrent.futures.ThreadPoolExecutor(jobs) as ex:
            list(ex.map(lambda x: signatures.compile_c(self.tree, *x, self.unset, True), dict.fromkeys(todo)))

    def use(self, usa, src):
        """takes the function from this C file instead"""
        obj = "%s/%08X.o" % (self.cache, usa)
        s = signatures.build(self.tree, src, obj, self.unset).get("func_%08X" % usa)
        if s is None:
            raise ValueError("%s does not define func_%08X" % (src, usa))
        with open(src, errors="replace") as f:
            self.put_right(s, param_places(f.read()))
        self.objs[usa] = self.linked[usa] = [obj, src, s, "source"]
        self.sig[self.g.addr(usa)] = s

    @staticmethod
    def put_right(sig, places):
        """parameters whose place in the game the text gives (// PARAM param_6 Stack[0x4]:8)"""
        for p in sig["p"]:
            q = places.get(p[1])
            if q and q[0] == "Stack":
                p[6] = ["k%d" % (q[1] // 4 + i) for i in range(p[3])]

    @staticmethod
    def matched(entry, by):
        """a matched source's definition has its C++ name, the text of a function that is only a jump that of the function jumped to: the
        symbol at the same place as func_X in the object"""
        try:
            e = elf32.Elf(entry[0])
        except (OSError, ValueError):
            return None
        src = by.get(("" if entry[3].startswith("native") else "build/decomp/") + entry[1], {})
        places = {(y[5], y[1]) for y in e.syms if re.fullmatch(r"func_[0-9A-F]{8}(__impl)?", y[0])}
        return next((src[y[0]] for y in e.syms if (y[5], y[1]) in places and y[0] in src), None)

    def library(self):
        """{name: object} of what the port's own objects define besides game functions, {USA address: (object, folder, file)} of those"""
        out, own = {}, {}
        for o in sorted(glob.glob(self.tree + "/build/nobj/native/*/*.o")):
            if not any(os.path.exists("%s/native/%s/%s%s" % (self.tree, o.split("/")[-2], os.path.basename(o)[:-2], x)) for x in (".c", ".cpp", ".S")):
                continue                                                       # (what a file that is gone has left: tools/link.sh does not link it)
            try:
                e = elf32.Elf(o)
            except (OSError, ValueError):
                continue
            for y in e.syms:
                m = re.fullmatch(r"func_([0-9A-F]{8})", y[0])
                if m and y[5] and y[4]:
                    own[int(m[1], 16)] = o, o.split("/")[-2], os.path.basename(o)[:-2]
                elif y[5] and y[5] < 0xFF00 and y[4] and y[3] in (1, 2) and not y[0].startswith("func_"):
                    out.setdefault(y[0], o)
        return out, own

    def results(self):
        """{EU address: [callers that read r0 after the call, ... s0, callers, ... r1, ...]}: see reading.results_used, and {EU address: what the function takes}: see reading.After.
        Kept for this program, as these files read it, with the code that the map has no name for"""
        key = hashlib.sha1(self.g.code + json.dumps([sorted(self.g.eu.items()), sorted(self.g.thumb)]).encode())
        for p in reading.__file__, program.__file__, self.tree + "/tools/indirect_args_scan.py":
            with open(p, "rb") as f:
                key.update(f.read())
        p = "%s/used-%s.json" % (self.cache, key.hexdigest()[:16])
        if not os.path.exists(p):
            with open(p + ".%d" % os.getpid(), "w") as f:
                parts = self.g.parts()
                self.g.known.update(parts)
                after = reading.After(self.g)
                after.sites = reading.Sites(self.g, self.tree + "/tools")
                json.dump([parts, reading.results_used(self.g, after), {a: after.takes(a) for a in self.g.end}], f)
            os.replace(f.name, p)                                              # (another run may be reading it)
        with open(p) as f:
            parts, *some = json.load(f)
        for a in parts:
            self.g.part(a)
        self.g.known.update(parts)
        return [{int(k): v for k, v in x.items()} for x in some]


class Start:
    """what a run began with, for the conditions of known.txt: names has its registers and the words on its stack (r0, s0, k0) and w(address), h(), b(): a word, two bytes, a byte"""

    def __init__(self, g, world, run, inputs):
        self.g, self.world, self.put = g, world, [(k[1], v.to_bytes(8, "little")[:k[2]]) for k, v in run.patches.items() if k[0] == "m"]
        self.names = {"%s%d" % (k, i): run.patches.get((k, i), v) for k, some in zip("rsk", inputs) for i, v in enumerate(some)}
        self.names.update(w=lambda a: self.read(a, 4), h=lambda a: self.read(a, 2), b=lambda a: self.read(a, 1))

    def read(self, a, n):
        at = [a + i & 0xFFFFFFFF for i in range(n)]
        out = bytearray(self.g.code[x - TEXT] if TEXT <= x < DATA else self.world.page(x & ~0xFFF)[x & 0xFFF] for x in at)
        for to, data in self.put:
            for i, x in enumerate(at):
                if to <= x < to + len(data):
                    out[i] = data[x - to]
        return int.from_bytes(out, "little")


class Checker:
    def __init__(self, t, worlds):
        self.t, self.g, self.worlds = t, t.g, worlds
        self.know, self.most, self.alone = None, 600, {}                       # {function: the ways seen so far}, runs at most, and extent() of live.py
        self.maybe, self.jumps, self.again, self.began = [], [], False, (None, None)            # see prepare, start
        engine.no_dumps()
        hk = engine.load(t.cache)
        self.blank = (b"\0" if t.unset == "zero" else b"\xFF") * GameCpu.BLANK # (what neither side writes is the same in both)
        self.game = GameCpu(t.g, hk, t.sig, self.blank)
        self.ours = PcCpu(t.g, hk, t.sig, engine.clib(t.cache), t.alias, t.lib)
        self.ours.site_args = lambda c, named=False: self.sites.args(self.within(c.at), c.at, named)
        self.ours.outgoing = lambda at: self.sites.outgoing(self.within(at))
        self.ours.object_of, touched = self.object_of, {}
        self.ours.touches = lambda a, i: reading.touches(t.g, a, i, 3, touched)[0]
        self.writes = {}
        self.game.may_write = lambda a, i: reading.may_write(t.g, a, i, 3, self.writes)
        self.sites, self.uses = reading.Sites(t.g, t.tree + "/tools"), {}
        self.game.result_use, self.game.limits, self.ours.takes = self.result_use, self.limits, self.takes_float
        self.game.comes_from = lambda at, reg, times=False: self.sites.comes_from(self.within(at), at, reg, times)
        self.ours.leaves, self.left, self.floats, self.after = self.leaves, {}, {}, reading.After(t.g, t.takes)
        self.ours.publishes, self.ours.hands_back, self.vector, self.behind = self.publishes, self.hands_back, {}, {}
        self.ours.reads = lambda a, l: l in reading.WATCHED and reading.WATCHED.index(l) in self.after.takes(a)
        self.ours.no_effect, self.second, self.ignored, self.hk, self.rules = self.no_effect, None, {}, hk, ()
        self.ours.excuse, self.under = self.excused, (None, "")                # under: (the function that is checked, its object)

    def object_of(self, a):
        u = self.g.usa.get(a)
        return (self.t.linked[u][0], ["func_%08X%s" % (u, x) for x in ("", "__bool", "__impl")]) if u in self.t.linked else None

    def result_use(self, at):
        if at not in self.uses:
            self.uses[at] = reading.result_use(self.g, at) if TEXT <= at < RO else None
        return self.uses[at]

    def limits(self, a):
        return self.sites.given(a, 4)

    def takes_float(self, a, n, at):
        """does the function at a take register s<n> from the call at `at`: it reads it, or calls something unknown and the caller has set it"""
        if a not in self.floats:
            self.floats[a] = reading.float_inputs(self.g.fn(a), 2) if a in self.g.end and a not in self.g.thumb and a >= LIBRARY else {None}
        return n in self.floats[a] or None in self.floats[a] and "s%d" % n in self.sites.floats(self.within(at), at)

    def leaves(self, a):
        """What our definition without a result at EU address a leaves for a caller that uses one, as some matched sources do not say that the
        function has a result: see reading.leftover. 'call' only if the game's code passes the last called function's result on, too."""
        u = self.g.usa.get(a)
        path = self.under[1] if a == self.under[0] else self.t.linked[u][0] if u in self.t.linked else ""
        if (a, path) not in self.left:
            got = None
            try:
                got = reading.leftover(self.ours.md, path, ("func_%08X" % u, "func_%08X__impl" % u)) if path else None
            except (OSError, ValueError):
                pass
            self.left[a, path] = got if got != "call" or self.sites.passes(self.g.fn(a)) else None
        return self.left[a, path]

    def publishes(self, a, i, deep=3):
        """Does our definition of the function at a say itself what number i of albw_s012_get() is behind it: it stores it there, or a function does whose results it hands on. (The game's
        code may leave the register alone: it gives back what it has got.)"""
        if (a, i, deep) not in self.vector:
            own, (path, names) = self.vector.get(a), self.object_of(a) or ("", ())
            if own is None:
                own = frozenset()
                try:
                    with open(path, "rb") as h:
                        own = reading.vector_stores(self.ours.md, path, names) if b"albw_s012_get" in h.read() else own
                except (OSError, ValueError):
                    pass
                self.vector[a] = own
            says = i in own
            if not says and deep and a in self.g.known and a not in self.g.thumb and a >= LIBRARY:
                f = self.g.fn(a)
                says = any(self.publishes(self.g.canon(to), i, deep - 1) for _, to in f.tails) or any(
                    self.publishes(self.g.canon(to), i, deep - 1) and (lambda read, back: 2 + i in back - read)(*self.after.look((p - TEXT >> 2) + 1, 400)) for p, to in f.calls)
            self.vector[a, i, deep] = says
        return self.vector[a, i, deep]

    def wanted(self, c, i, given):
        """Does somebody read what is in WATCHED[i] behind this call: the code there, or, when this function hands it on, its callers. Nobody knows all of those of one that a table names:
        then given() says whether it looks like a result"""
        if c.at not in self.behind:
            self.behind[c.at] = self.after.look((c.at - TEXT >> 2) + 1)
        read, back = (set(), range(5)) if c.tail else self.behind[c.at]        # (a jump: nothing of this function comes after it)
        start = self.parts[0].start
        return i in read or i in back and (self.t.used.get(start, (0,) * 11)[(0, 3, 1, 6, 7)[i]] > 0 or start in self.g.pointed() and given())

    def hands_back(self, c, i):
        """is what this call gets in s<i> also a result of it: the game's code leaves it alone, our definition gives it back, and somebody reads it"""
        return i < 3 and not self.g.sets(c.target) >> 16 + i & 1 and (not i and (self.t.sig.get(c.target) or {"ret": ""})["ret"] == "f" or self.publishes(c.target, i)) and (
            self.wanted(c, 2 + i, lambda: True))

    def other(self):
        """a second emulator of the game's side, for runs beside the one that is compared"""
        p = self.second
        if p is None:
            p = self.second = GameCpu(self.g, self.hk, self.t.sig, self.blank)
        p.result_use, p.limits, p.refs, p.inside, p.may_write = self.result_use, self.limits, self.game.refs, self.game.inside, self.game.may_write
        if getattr(p, "world", None) is not self.game.world:
            p.seed(self.game.world)
        return p

    def yes_or_no(self, entry, sig, run, inputs, expand):
        """Does the difference only come from a yes or no that is neither 1 nor 0? Bytes and results with other numbers become 1, those that only
        decide which way the game's code goes; then ours has to do the same. (Our compiler looks at one bit of a bool.)"""
        if not sig["yes"]:                                                     # (nothing in the text is one)
            return False
        some = {("m", a, 1): 1 for i, a, z, v in self.game.e.loads() if z == 1 and v > 1 and self.game.may_change(a) and not self.game.signed(i)}
        some.update({("c", c.key, "r0"): 1 for c in run.calls if c.res[0] > 1 and self.unsure(c)})
        if not some:
            return False
        p, fit = self.other(), {}
        odd = {k[1] for k in some if k[0] == "m"}
        def but(a, z, v):
            for i in range(z):
                if a + i in odd:
                    v &= ~(0xFF << 8 * i)
            return v
        def acts(r):
            """all that the run does, but for the bytes in question"""
            return (r.status, r.bits, [(c.target, [c.r[i] for i in range(4) if "r%d" % i in self.gets(c)]) for c in r.calls], r.r[0] if sig["ret"] in "il" else 0,
                    [(w, a, z, but(a, z, v) if not w and odd else v) for w, a, z, v in r.log(0)])
        want = acts(run)
        def same(more):
            q = p.run(self.parts[0], inputs, {**run.patches, **more}, expand, False)
            if acts(q) == want:
                return q
            p.restore()
        q = same(some)
        if not q:
            for k in list(some)[:16]:
                if same({**fit, k: 1}):
                    p.restore()
                    fit[k] = 1
            q = same(fit) if fit else None
        if not q:
            return False
        keep, self.game, self.ours.no_effect = self.game, p, lambda *a: None
        try:
            _, why, _, notes, _, _ = self.side(entry, sig, q, inputs, False)
            return not why and not any(k == "upper" for k, _ in notes)
        finally:
            self.game, self.ours.no_effect = keep, self.no_effect
            p.restore()

    def gets(self, c):
        """the registers that call c hands on"""
        return self.g.takes.get(c.target, ("r0", "r1", "r2", "r3")) if c.known else self.sites.args(self.within(c.at), c.at)

    def unsure(self, c):
        """may the call give back a yes or no: not when it is known that it gives a whole number, an address, a float or nothing"""
        s = self.t.sig.get(c.target) if c.known else None
        return not s or bool(s["rw"] or s["bool"])

    def no_effect(self, n, values):
        """Does the function that the game calls in call n of this run read and write the same, and give the same back, with our values, {register or
        stack word: value}? Tried on a second emulator, every time: it may depend on something else, too. None: it did not get to its end, or
        called something made up."""
        run, inputs, expand = self.now
        n = self.ours.place_of(run, n)
        c = run.calls[n]
        key, p = (c.target, *sorted(values)), self.other()
        q = p.run(self.parts[0], inputs, dict(run.patches), expand, False, (n, values))
        same = False
        if q.status == "the other call":
            d, s = q.calls[n], self.t.sig.get(c.target) or {"ret": "l"}
            k = {"v": (), "f": (2,), "d": (2, 3), "l": (0, 1)}.get(s["ret"], (0,))
            here = {c.sp + 4 * int(l[1:]) for l in values if l[0] == "k"}      # (it may read the argument itself)
            k += tuple(i for i in range(5) if self.g.sets(c.target) >> (0, 1, 16, 17, 18)[i] & 1 and self.wanted(c, i, lambda: self.after.gives(c.target, i)))     # and what else is read
            if c.cut:                                                          # stopped half-way: as far as both have got
                x, y = ([r for r in e.log(a.log0, a.log1) if not STACK <= r[1] < a.sp and r[1] & ~3 not in here] for e, a in ((p.e, d), (self.game.e, c)))
                a, b = (None if r.cut in LIMITS else r.cut for r in (d, c))    # what they came to in the end; None: more was to come. The other one has not got past that
                same = all(map(operator.eq, x, y)) and (a is None or len(y) <= len(x)) and (b is None or len(x) <= len(y)) and (None in (a, b) or a == b)
            elif not d.cut and d.made == c.made:                               # (what is made up is the same as well as long as it goes the same way)
                x, y = (e.effects(a.log0, a.log1, STACK, a.sp) for e, a in ((p.e, d), (self.game.e, c)))
                same = bool(x and y) and x[1] == y[1] and [r for r in x[0] if r[0] not in here] == [r for r in y[0] if r[0] not in here] and all(c.res[i] == d.res[i] for i in k)
        p.restore()
        if c.made:                                                             # (what it had done until then; what the made-up one does with them nobody knows)
            return None if same and self.ignored.get(key, True) else False
        self.ignored[key] = same and self.ignored.get(key, True)
        return same

    def within(self, at):
        return next((f for f in self.parts if f.start <= at < f.end), self.parts[0])

    def prepare(self, usa, obj=None, also=(), inside=()):
        """-> (function, our entry, signature, functions whose code ours has inside) or raises Missing
        also: calls that ours has inside; inside: functions that it has inside only where the game's code jumps to them"""
        g = self.g
        eu = g.addr(usa)
        if eu is None or eu not in g.end:
            raise Missing("no address in the game")
        if eu in g.thumb or eu < LIBRARY:
            raise Missing("Thumb code or the compiler's runtime library")
        path, _, s, kind = self.t.objs[usa]
        s = self.t.sig.get(eu) if kind == "matched" or s is None else s
        if s is None:
            raise Missing("no signature")
        if s["sret"] == "registers":
            raise Missing("its result is a structure that the 3DS gives in registers, the PC in memory")
        if s["va"]:
            raise Missing("it takes arguments without names, which stand at other places on the 3DS")
        try:
            syms = self.ours.load(obj or path)
        except OSError:
            raise Missing("no object")
        except ValueError as e:
            raise Missing(str(e))
        self.under, n = (eu, obj or path), "func_%08X" % usa
        full = next((x for x, u in EXACT.items() if u == usa and x in syms and x in self.t.sig), None)     # the body, with all of the game's parameters
        entry, s = (syms[full], self.t.sig[full]) if full else (syms.get(n) or syms.get(n + "__bool") or syms.get(n + "__impl"), s)
        if entry is None:
            raise Missing("no symbol")
        if g.canon(eu) != eu and g.canon(eu) not in self.ours.outside:         # it is one jump, and ours has the code of the function jumped to
            self.ours.refs.discard(g.canon(eu))
        refs = self.game.refs = self.ours.refs | self.ours.far
        f = g.fn(eu, refs)
        expand, todo, self.maybe, self.jumps = [eu] * (eu in also), [f], [], []
        self.game.inside = frozenset(inside)
        while todo and len(expand) < 8:                                        # code that Ghidra took over from the function jumped to
            q = todo.pop()
            self.jumps += [to for to in map(g.canon, [t for _, t in q.tails] + [q.end] * q.over) if to in refs and to in g.end and to != eu]
            for i, (_, to) in enumerate(q.tails + q.calls):
                to = g.canon(to)
                if i < len(q.tails) and LIBRARY <= to < RO and to & 3 == 0:
                    g.part(to)
                if to in g.end and to >= LIBRARY and to not in expand and to not in g.helper and to not in g.thumb and to != eu and (
                        to not in self.ours.refs or to in self.ours.mine | self.ours.along):       # (one of the same file: our compiler may have it inside)
                    if to not in refs and (i < len(q.tails) or kind != "converted") or to in also:     # (a template's body, which our object has under another name)
                        expand.append(to)
                        todo.append(g.fn(to))
                    elif to not in self.maybe:
                        self.maybe.append(to)
                self.again |= to == eu
        self.parts = [f] + [g.fn(a) for a in (*expand, *inside) if a != eu]
        self.ours.direct = {g.canon(to) for q in self.parts for _, to in q.calls + q.tails} | {eu} | set(self.parts[0].g.helper)
        self.takes = {"s%d" % i for i in reading.float_inputs(f, 0, frozenset((*expand, *inside)))}
        self.lacks = sorted((self.takes | set(g.takes.get(eu, ()))) - {l for p in s["p"] for l in p[6]} - ({"r0"} if s["sret"] else set()))
        return f, entry, s, tuple(expand)

    def inputs(self, world, usa, eu, sig):
        regs, fl, st = world.entry(usa, sig)
        own = {l for p in sig["p"] for l in p[6]} | ({"r0"} if sig["sret"] else set())
        live = set(self.g.live.get(eu, ("r0", "r1", "r2", "r3"))) | own | self.takes         # (the table's alone: what neither that nor our text has stays marked as set by nobody, see arrived)
        none = struct.unpack("<I", self.game.blank[:4])[0]
        for (_, i), (lo, hi) in self.explorer.within.items():
            regs[i] = regs[i] if world.real else lo + regs[i] % (hi - lo + 1) & 0xFFFFFFFF
        regs = [none if i in self.room and "r%d" % i not in own else v if "r%d" % i in live else UNSET | i for i, v in enumerate(regs)]
        fl = [v if "s%d" % i in live else UNSET | 0x100 | i for i, v in enumerate(fl)]
        return regs, fl, st

    def side(self, entry, sig, run, inputs, tiny):
        """(why ours stopped, differences, what did not count, notes, differences that are known and after which it went on: [(difference, why it is none, its text)], was it
        compared to its end). A difference is (kind, the number of the call or the register, text, the bytes of a store that differ or when the game made the call)"""
        out, new = self.once_beside(entry, sig, run, inputs, tiny, False), lambda out: any(not self.excused(w) for w in out[1])
        if any(w[0] == "order" for w, *_ in out[4]) and new(out):               # known to come at another place: is it one that ours leaves out?
            other = self.once_beside(entry, sig, run, inputs, tiny, True)      # (that shows only when ours has come to its end, or to one that is known)
            out = other if not new(other) and (other[0] in ("ok", self.ours.KNOWN) or other[0].startswith("ours ends")) else out
        return out

    def once_beside(self, *what):
        while True:                                                            # (as GameCpu.run: with all pages of the running game that it uses there from the beginning)
            had = len(self.ours.chunks)
            out = self.ours_beside(*what)
            if len(self.ours.chunks) == had:
                return out

    def ours_beside(self, entry, sig, run, inputs, tiny, without):
        o, whole = self.ours, False
        self.run_ = run
        try:
            status, n = o.run(entry, sig, self.game, run, inputs, tiny, without)
            here = o.here                                                      # ours is at call n, or has done all its work
            while status == "ok" and not o.why and n < len(o.calls) and (run.status == "ok" or o.calls[n].known):     # (a run that went astray "calls" what it finds on its stack)
                c = o.calls[n]
                if not self.g.empty(c.target):
                    o.why.append(("missing call", n, "the game calls %s (EU %X), ours ends after %d calls" % (self.g.name(c.target) if c.known else "%08X" % c.target, c.at, n)))
                    if not o.go_on(0):
                        status, here = o.KNOWN if o.over else status, True
                        break
                    o.missed(self.game, c)                                     # (known: what it did happens all the same, and the next one is looked at)
                n += 1
            c = o.calls[n] if n < len(o.calls) else None
            if o.why or o.over:
                pass
            elif status == "ok" and run.status == "ok":
                whole = True
                self.final(run, sig)
            elif o.stuck and (c or run.status == "ok") and not any(k == "left out" for k, _ in o.notes):       # the game got further
                o.why.append(("stop", n, o.stuck + (", before call %d %s (EU %X)" % (n, self.g.name(c.target) if c.known else "%08X" % c.target, c.at) if c else "")))
            elif status == "ok":
                status = "ours ends, the game's run: " + run.status
            if not whole and all(self.mark(run, self.placed(w)) or self.excused(w) for w in o.why):
                # Nothing that counts, but ours was not compared to its end: what the game had written before that has to be there. All of it when ours has done all its
                # work or is at a call that comes after it. Else that before the last call which both have made: of what comes then ours may be at another place than the
                # game (our compiler keeps a count in a register as long as a loop goes on), and only where ours has written as well the game's number has to have been there.
                made = {id(q) for q in o.calls[:n] + o.dropped}
                first = next((q for q in run.calls if id(q) not in made), None)          # (not always c: ours may make that one before another, which the game made first)
                end = first.log0 if first else self.game.e.z.n
                last = max((q.log0 for q in o.calls[:n] if q.log0 <= end), default=0)
                if any(w[0] == "stop" for w in o.why):                         # (ours is stuck, for a reason that is known: what it does until then may be anything)
                    end = last
                sure = here and c is first if c else o.past and o.done or run.status != "ok" and (status.startswith("ours ends") or status == "as far as the game's run")
                self.until(run, end if sure else last, end)
            return status, [self.placed(w) for w in o.why], o.soft - {""}, o.notes, o.passed, whole
        finally:
            o.restore()

    def placed(self, w):
        """a difference with the time when the game made the call that it is about"""
        o, run = self.ours, self.run_
        if len(w) != 3 or not isinstance(w[1], int) or w[1] >= len(o.calls):
            return w
        c = o.calls[w[1]]
        early = run.nan == c.log0 + 1 and next((i for i, q in enumerate(run.calls) if q is c), run.nan_calls) < run.nan_calls             # (no access between it and a not-a-number)
        return w + (c.log0 - early,)

    def mark(self, run, why):
        """Was there something before this difference that the game's real inputs do not do: 'nan' a number that is none, 'wild' a place that is none, 'shift' one by 32
        or more; else ''"""
        kind, end = why[0], self.game.e.z.n
        if kind == "store" and len(why) > 3 and not isinstance(why[3], int):                                   # when the game had last written one of the bytes that differ (never: ours has; none: ours had the same there first)
            at = min((x if x >= 0 else end for x in (self.game.e.last(a, 1, end) for a in why[3])), default=end)
        else:
            at = why[3] if len(why) > 3 else end                               # when it made the call
        wild = min((x for x in (self.game.astray(run), self.ours.smashed) if x), default=0)
        return ("nan" if 0 < run.nan <= at + 1 else "wild" if 0 < wild <= at or run.status != "ok" and kind == "stack" else               # (its frame was
                "shift" if 0 < run.shift <= at + 1 else "")                                                                              # written over, too)

    def both(self, entry, sig, run, inputs, expand):
        """(why ours stopped, [(difference, its mark)], what did not count, notes, known differences) of our function on the inputs of a run"""
        self.now, self.game.turned = (run, inputs, expand), False
        out = self.side(entry, sig, run, inputs, False)
        if out[1] and self.game.turned:                                        # an angle, say, that looks like an address in the copy of the code
            self.game.plain = True
            other = self.side(entry, sig, run, inputs, False)
            self.game.plain = False
            out = out if other[1] else other
        status, why, soft, notes, passed, whole = out
        if any(self.mark(run, w) != "nan" for w in why):
            # The port has the PC make tiny results 0, as the 3DS does; the emulated one does not. So again with tiny numbers that are read taken as 0, which the port does
            # not: only what is there both times is no matter of tiny numbers. (One comparison may end before the other: what comes after that place counts as well)
            place = lambda w: (w[0], w[1], re.split(": game | = [0-9A-F]{8}", w[2])[0])
            other, again, more, few, also, end = self.side(entry, sig, run, inputs, True)
            both, had = {place(w) for w in why} & {place(w) for w in again}, len(why)
            if whole and end:
                why = [w for w in why if place(w) in both]
            elif not whole:
                first = min((w[3] for w in why if len(w) > 3 and w[0] != "store"), default=0)
                status, notes, why = other, few, [w for w in again if place(w) in both or len(w) < 4 or w[0] == "store" or w[3] >= first]
            soft, passed = soft | more | ({"tiny"} if len(why) < had else set()), passed + also
        return status, [(w, self.mark(run, w)) for w in why], soft, notes, passed

    def reason(self, text):
        """why this difference is none, as known.txt has it, or None"""
        return next((why for says, why, _ in self.rules if says(text, self.start())), None)

    def start(self):
        if self.began[0] is not self.now[0]:
            self.began = self.now[0], Start(self.g, self.game.world, *self.now[:2])
        return self.began[1]

    def named(self, w, m, yes=False):
        """the text of a difference as it is reported, and as known.txt has it. m: its mark"""
        return {"wild": "[wild] ", "shift": "[shift by 32 or more] "}.get(m) or ("[yes or no] " if yes else "[edge] " if self.explorer.edge else "")

    def excused(self, w):
        """(why the difference w of the run that is being compared is none, does nothing count that comes after it, its text), or None"""
        m = self.mark(self.run_, self.placed(w)) if self.rules else "nan"
        text = self.named(w, m) + w[2]
        return next(((why, end, text) for says, why, end in self.rules if says(text, self.start())), None) if m != "nan" else None

    def compare(self, entry, sig, run, inputs, expand, rec):
        status, why, soft, notes, passed = self.both(entry, sig, run, inputs, expand)
        rec["runs"] += 1
        rec["soft"].update(soft)

        def count(reason, text):
            """one more known difference, and what it was"""
            rec["known"][reason] += 1
            some = rec["such"].setdefault(reason, [])
            if len(some) < SUCH and text not in some:
                some.append(text)
            return True
        for _, reason, text in passed:
            count(reason, text)

        def left(some, yes=False):
            """those that nothing explains, each on its own"""
            out = []
            for w, m in some:
                text = self.named(w, m, yes) + w[2]
                reason = self.reason(text)
                if not (reason and count(reason, text)):
                    out.append((w, m))
            return out
        real = [(w, m) for w, m in why if m != "nan"]
        new = left(real)
        yes = any(not m for _, m in new) and (rec["diff"] < 12 or rec["yes"] == rec["diff"]) and self.yes_or_no(entry, sig, run, inputs, expand)
        if yes:
            new = left([q for q in new if not q[1]], True) + [q for q in new if q[1]]
        for kind, x in notes:
            if kind == "ignored":
                rec["ignored"].add(x)
            elif kind == "left out":
                rec["left"].add(x)
            elif kind == "unread":
                if len(rec["unread"]) < 3 and x not in rec["unread"]:
                    rec["unread"].append(x)
            elif (real or not why) and not run.nan and not ((reason := self.reason(x)) and count(reason, x)) and x not in rec["upper"] and len(rec["upper"]) < 6:
                rec["upper"].append(x)
        if new:
            shown = next(k for k in ("", "wild", "shift") if any(m == k for _, m in new))              # those that count, or else what they come from
            new = [w for w, m in new if m == shown]
            rec["diff"] += 1
            rec["wild"] += shown == "wild"
            rec["shift"] += shown == "shift"
            rec["yes"] += bool(yes) and not shown
            for w in new[:3]:
                mark = self.named(w, shown, yes)
                k = "%s %s %s" % (w[0], w[1], mark)
                if k not in rec["kinds"] and len(rec["why"]) < 10:
                    rec["kinds"].append(k)
                    rec["why"].append(mark + w[2])
        elif why and not real:
            rec["nan"] += 1
        elif not why and status == "ok" and run.status == "ok":
            rec["same"] += 1
        elif not why:
            rec["part"][status if status != "ok" else run.status] += 1

    def until(self, run, sure, end):
        """compares what the game had written after `end` accesses, or before it went astray, and has not written again later. (Ours may have gone on: then it had the same
        there at some time since the last call before that which both have made.) Of what it has written after `sure` accesses only what ours has written, too (which may have got less far: then the game had the same as ours)"""
        g, o = self.game, self.ours
        end, calls = min([(end, None)] + [(x - 1, n) for x, n in ((g.astray(run), None), (run.nan, run.nan_calls)) if x], key=lambda x: (x[0], x[1] is None))
        written = lambda log: {q for w, a, z, *_ in log if w for q in range(a, a + z)}
        got, later, late = g.e.effects(0, end, STACK, STACK + STACK_SIZE), written(g.e.log(end)), written(g.e.log(min(sure, end), end))
        own = written(o.e.log(o.stood[0]) + [(1, a, len(data)) for a, data, _ in o.given[o.stood[2]:]])          # (ours itself, since that call)
        out, same = [], lambda x, y, some: all((x ^ y) >> 8 * i & 255 == 0 for i in some)
        for a, v, _, which in got[1] if got else ():
            some = [i for i in range(4) if which >> i & 1 and a + i not in later]
            if not some or not valid(a):
                continue
            x = o.u32(a) if self.there(o, a & ~0xFFF) else self.start().read(a, 4)
            if not same(v, x, some) and (len(some) < 4 or o.alike(g, v, x, 0, (a, end)) is None):
                out.append((a, v, x, some, [i for i in some if not same(v, x, [i])]))
        last, between = self.around(end, calls)
        had, since = self.held({a for a, *_ in out}, between=between) if out else {}, written(g.e.log(last, end))        # (where the game has written, ours has to have done so, too)
        then = self.held({a for a, _, _, _, other in out if any(a + i in late for i in other)}, g.e.log(0, end), ((last, 0), (end, 0)))
        for a, v, x, some, other in out:                                       # (what ours has written since that call the game has to have had there at one time since then, all of it)
            here = [i for i in some if a + i in own]
            need = {i for i in other if a + i in since}
            if (any(a + i not in late for i in other) or {*here} & {*other} and not any({*here} & {*other} <= did and same(x, y, here) for y, did in then[a])) and not any(
                    need <= did and (same(v, y, some) or len(some) == 4 and o.alike(g, v, y, 0, (a, end)) is not None) for y, did in had[a]):
                o.differ(("store", "", "kept before %s %08X%s: game %08X ours %08X" % (
                    "the game's run goes astray" if run.status != "ok" else "ours goes another way", a, beside(a, self.got(run)), v, x), [a + i for i in other]))

    def got(self, run):
        """what the function has got in the registers that it takes: {'r0': the value}"""
        regs, live = self.now[1][0], self.g.live.get(self.parts[0].start, ("r0", "r1", "r2", "r3"))
        return {"r%d" % i: run.patches.get(("r", i), v) for i, v in enumerate(regs) if "r%d" % i in live}

    def around(self, at, calls=None):
        """(How many accesses the game had made after the last call before its access number `at` that both have made, two moments of ours: after that call, and before the first one behind it.)
        A moment: how many accesses ours had made, and how many entries `given` had. calls: how many calls the game had made then (one may touch no memory)"""
        steps, number = self.ours.steps, {id(c): i for i, c in enumerate(self.run_.calls)}
        before = [(c, (n, j)) for c, n, _, j in steps if (number[id(c)] < calls if calls is not None else c.log1 <= at)]
        since, gone = max((x for _, x in before), default=(0, 0)), {id(c) for c, _ in before}
        return max((c.log1 for c, _ in before), default=0), (
            since, max(since, min(((n, i) for c, n, i, _ in steps if id(c) not in gone), default=(1 << 32, 1 << 32))))           # (two calls the other way round leave one moment)

    def held(self, words, log=None, between=None):
        """{address of a word: [(what ours had there, the bytes of it that it had written)], one after the other}. log: instead what was written in these accesses. between: only from
        one moment to another one, see `around`, and first what was there at the first one, of which nothing counts as written"""
        now, (since, to) = {a: self.start().read(a, 4) for a in words}, between or ((0, 0), (1 << 32, 1 << 32))
        out, begun, did = {a: [] for a in words}, not between, {a: set() for a in words}
        some = [(n, 1, n, a, v.to_bytes(8, "little")[:z]) for n, (w, a, z, v) in enumerate((self.ours.e.log() if log is None else log) if words else ()) if w]
        if log is None:                                                        # (and what calls have written, each at its time)
            some = sorted([(n, 0, i, a, data) for i, (a, data, n) in enumerate(self.ours.given)] + some, key=lambda x: x[:2])
        for _, own, i, a, data in [*some, (0, 1, 1 << 32, 0, b"")]:             # (after the last one, too, it may be the first moment)
            if not begun and i >= since[1 - own]:
                begun = True
                for q in out:
                    out[q].append((now[q], set()))
            if i >= to[1 - own]:
                break
            for q in range(a & ~3, a + len(data), 4):
                if q in now:
                    i, j = max(q, a), min(q + 4, a + len(data))
                    b = bytearray(now[q].to_bytes(4, "little"))
                    b[i - q:j - q] = data[i - a:j - a]
                    now[q] = int.from_bytes(b, "little")
                    if begun:
                        did[q] = did[q] | {*range(i - q, j - q)}
                        out[q].append((now[q], did[q]))
        return out

    def final(self, run, sig):
        """compares memory and the result at the end"""
        g, o, out = self.game, self.ours, []
        for p in sorted(run.touched | o.touched | o.e.written()):
            if TEXT <= p < DATA or p >> 24 in (0x6A, 0x6B, 0x6C, 0x6D) or p >= ALIAS or STACK <= p < STACK + STACK_SIZE or p == 0x0F000000:
                continue
            world = g.world.page(p)
            a, b = (bytes(c.uc.mem_read(p, 4096)) if self.there(c, p) else world for c in (g, o))
            if a == b:
                continue
            x, y, z = (struct.unpack("<1024I", q) for q in (a, b, world))
            for i in range(1024):
                if x[i] != y[i]:
                    s = o.alike(g, x[i], y[i], 0, (p + 4 * i, g.e.z.n)) if not arrived(self.g, x[i]) else None
                    if s is not None:
                        o.soft.add(s)
                    elif len(out) <= o.MANY:
                        out.append((p + 4 * i, x[i], y[i], z[i]))
        at, had, then, late = run.nan - 1, {}, {}, set()
        if out and run.nan:                                                    # what ours had there around the time when a not-a-number was compared, what the game had then, and where it wrote later
            last, between = self.around(at, run.nan_calls)
            had, then = (self.held({a for a, *_ in out}, *what) for what in ((None, between), (g.e.log(0, at), ((at, 0), (at, 0)))))
            since, late = ({q for w, a, z, _ in log if w for q in range(a, a + z)} for log in (g.e.log(last, at), g.e.log(at)))
        for a, x, y, z in out:
            of = ", what it has got in %s" % arrived(self.g, x) if arrived(self.g, x) else ""
            other = [i for i in range(4) if (x ^ y) >> 8 * i & 255]
            when = [a + i for i in other]
            stay = [i for i in range(4) if a + i not in late] if had else []
            if {*stay} & {*other}:                                             # a byte that the game has not written since: did ours have the same there (all such bytes at one time), and has gone on
                need = {i for i in stay if i in other and a + i in since}      # (see `until`)
                same = any(need <= did and all((v ^ then[a][0][0]) >> 8 * i & 255 == 0 for i in stay) for v, did in had[a])
                when = g.e.z.n if same else max([g.e.last(a + i, 1, at) for i in stay if i in other] + [min(last, at - 1)])
            o.differ(("store", "", "at the end %08X%s: game %08X ours %08X (before %08X%s)" % (a, beside(a, self.got(run)), x, y, z, of), when))
        k = sig["ret"]
        u = self.t.used.get(self.parts[0].start, (0,) * 11)
        part = u[9] and any(self.sites.result(q) for q in self.parts)          # a caller keeps a part of r0, which the code sets on purpose
        # a vector in s0 to s2, which ours puts where albw_s012_get() says (native/runtime/vec3ret.c), or the function that it called last has
        says = any(STUBS + 0x200 + 4 * i in o.dirty for i in range(3))         # (then it says all that somebody reads, also what the game's code leaves as it got it)
        vector = says or k != "d" and (u[6] and run.own_s[1] or u[7] and run.own_s[2])
        for i in range("fd".find(k) + 1, 3) if vector else ():
            if i and (u[6] or u[7]) and not u[5 + i]:                          # (who takes the one of the two does not take the other)
                continue
            a, b = run.s[i], o.u32(STUBS + 0x200 + 4 * i)
            s = o.same(a, b, 0, 6 | run.marks[4 + i]) if run.own_s[i] or says and i and u[5 + i] else ""
            if s is None:
                o.why.append(("result", "s%d" % i, "result s%d: game %08X ours %08X" % (i, a, b)))
            else:
                o.soft.add(s)
        some = u[3] or u[10] if u[10] and any(self.sites.result(q, "r1") for q in self.parts) else u[3]          # (or keep a part of it)
        if k != "l" and some and run.own_r[1] and not sig["sret"]:              # (a function that leaves r1 alone may be called with something in it)
            o.why.append(("result", "r1", "ours gives one word; the game gives r1 = %08X as well, and %s" % (
                run.r[1], "%d of %d callers read it" % (some, u[2]) if u[2] else "what jumps here hands it on")))
        if k == "v":
            f = self.parts[0]
            # (one that leaves r0 alone has given nothing: who reads it then knows what was in it. What the last call gave is there in ours as well)
            if (u[8] or u[0] and any(self.sites.result(q) for q in self.parts)) and f.start not in self.g.this and (run.own_r[0] or run.calls) and not (
                    self.sites.passes(f) and self.leaves(f.start) == "call"):
                o.why.append(("result", "r0", "ours has no result; the game gives r0 = %08X, and %s" % (
                    run.r[0], "%d of %d callers read it" % (u[0], u[2]) if u[2] else "what jumps here hands it on")))
            if u[1] and run.own_s[0] and not vector:                           # (one that leaves s0 alone may be called with something in it)
                o.why.append(("result", "s0", "ours has no result; the game gives s0 = %08X, and %d of %d callers read it" % (run.s[0], u[1], u[2])))
            return
        uc = o.uc
        if k not in "fd" and u[1] and run.own_s[0] and not vector and not u[0]:
            o.why.append(("result", "s0", "ours gives a whole number; the game gives s0 = %08X, and %d of %d callers read it" % (run.s[0], u[1], u[2])))
        if k in "fd" and (u[8] or u[0] and any(self.sites.result(q) for q in self.parts)) and run.own_r[0] and not u[1]:
            o.why.append(("result", "r0", "ours gives a float; the game gives r0 = %08X, and %d of %d callers read it" % (run.r[0], u[8] or u[0], u[2])))
        if k in "fd":
            pairs = [("s%d" % i, run.s[i], o.u32(STUBS + 0x110 + 4 * i)) for i in range(1 + (k == "d"))]
        else:
            eax, more = uc.reg_read(UC_X86_REG_EAX), self.t.extends.get(self.usa)
            if more:
                eax &= (1 << more[0]) - 1
                eax |= -(eax & 1 << more[0] - 1) & 0xFFFFFFFF if more[1] else 0
            pairs = [("r0", run.r[0], eax)]
            if k == "l":
                pairs.append(("r1", run.r[1], uc.reg_read(UC_X86_REG_EDX)))
        for l, a, b in pairs:
            s, read = o.same(a, b, 0, 6 | run.marks[4 + int(l[1])] if l[0] == "s" else run.marks[int(l[1])]), u[0] or part if l == "r0" else u[3 if l == "r1" else 1]
            last = run.calls[-1] if run.calls and not run.own_r[0] and run.calls[-1].res[0] == a else None    # handed on: what a call through a pointer
            handed = last and (not last.known or (self.t.sig.get(last.target) or {"rw": 0})["rw"])            # gives is made up
            if s is None and l == "r0" and sig["rw"] and (a ^ b) & (1 << 8 * sig["rw"]) - 1 == 0 and (handed or not u[5] and not part):
                s = "upper bits"                                               # nobody is known to look at them
            if s is None and l == "r0" and sig["rw"] and u[0] and not u[4] and not part and bool(a) == bool(b) and self.parts[0].start not in self.g.pointed():
                s = "bool"                                                     # all who read it only ask whether it is 0 (and no table names the function)
            given = read or l[0] == "r" and any(self.sites.result(q, l) for q in self.parts)        # a caller reads it, or the code sets it on purpose
            if s is None and k == "f" and (a | b) & 0x7FFFFFFF < 0x800000:     # (a small whole number as a float: the emulated x87 makes it 0)
                s = "tiny"
            if s is not None:
                o.soft.add(s)
            elif sig["bool"] and a > 0xFFFF and b == 1 and not u[4] and not part:
                o.soft.add("bool")                                             # ours says 1 where the game gives on an address or bits, which are only tested
            elif STACK <= a < STACK + STACK_SIZE or not given or not read and b == NOTHING:
                o.soft.add("result")
                if l == "r0" and not self.g.unset(a):
                    o.notes.append(("unread", "game %08X ours %s" % (a, "nothing" if b == NOTHING else "%08X" % b)))
            else:
                o.why.append(("result", l, "result %s: game %08X ours %08X%s" % (l, a, b, "" if read else " (no direct caller)")))

    @staticmethod
    def there(c, p):
        return p in c.mapped or p in c.stay or DATA <= p < IMAGE_END or HEAP <= p < HEAP + HEAP_SIZE or FRESH <= p < FRESH + FRESH_SIZE or p == TLS

    def check(self, usa, budget=40, obj=None):
        """the record of one function"""
        self.usa, self.rules = usa, self.t.rules.get("%08X" % usa, []) + self.t.rules.get("", [])
        r, self.best = self.once(usa, budget, obj), ((), ())
        if r["diff"] and (self.maybe or self.jumps or self.again):             # calls our text does not name, jumps to functions it also calls:
            maybe, jumps = tuple(self.maybe), tuple(dict.fromkeys(self.jumps))[:8]      # perhaps it has their code; it may have made its calls of itself a loop
            along = tuple(a for a in maybe if a in self.ours.along)
            best, some = ((), ()), [(m, ()) for m in dict.fromkeys((along, maybe)) if m] + [((), (j,)) for j in jumps] + [((self.g.addr(usa),), ())] * self.again
            share = lambda r: r["diff"] / max(1, r["runs"])
            while r["diff"] and some:                                          # the one that explains most, then those that alone explain something
                tries = []
                for o in some:
                    self.forget()
                    now = best[0] + o[0], best[1] + o[1]
                    tries.append((self.once(usa, budget, obj, *now), now, o))
                    if not tries[-1][0]["diff"]:
                        break
                tries = sorted((x for x in tries if share(x[0]) < share(r)), key=lambda x: share(x[0]))
                if tries:
                    r, best, _ = tries[0]
                some = [o for _, _, o in tries[1:]]
            self.best = best
        r["soft"], r["ignored"], r["left"] = sorted(r["soft"]), sorted(r["ignored"]), sorted(r["left"])
        return r

    def runs(self, budget):
        """more runs for a function with many conditions"""
        return max(budget, min(self.most, sum(f.ways for f in self.parts)))

    def forget(self):
        self.ignored = {}                                                      # {(function, registers): were they without effect whenever it was tried}
        self.game.forget()
        self.ours.forget()
        if self.second:
            self.second.forget()

    def explore(self, f, sig, found):
        """the explorer for a function, which knows the function's parameters"""
        x, w, own = Explorer(self.game, f, found), self.g.word(f.start), {l for p in sig["p"] for l in p[6]}
        given = {(i, l): self.sites.extended(f.start, l, p[2]) for i, p in enumerate(sig["p"]) if p[2] for l in p[6]}
        whole = {k for k, how in given.items() if "w" in how}                  # (a caller gives more than our definition takes)
        x.narrow = {(l[0], int(l[1:])): (0, "") if i in sig["bools"] else (sig["p"][i][2], how or "zs"[i in sig["signed"]]) for (i, l), how in given.items() if (i, l) not in whole}
        x.args = [((l[0], int(l[1:])), p[0] == "f") for i, p in enumerate(sig["p"]) if (not p[2] or (i, p[6][0]) in whole) and p[0] in "if"
                  for l in p[6] if l[0] != "k" or int(l[1:]) < 16]
        taken = {reading.WATCHED[q] for q in self.t.takes.get(f.start, ())}
        self.room = [i for i in range(4) if w >> 16 == 0xE92D and w >> i & 1 and "r%d" % i not in taken]              # push {r3, ...}: only room for a local, which starts as ours
        x.closed = {("r", i) for i in self.room if "r%d" % i not in own}
        some = {("r", int(l[1:])): self.sites.taken(f.start, l) for p in sig["p"] if p[0] == "i" for l in p[6] if l[0] == "r"}
        x.within = {k: r for k, r in some.items() if r and -0x8000 <= r[0] and r[1] <= 0xFFFF}       # (0 or 1, the number of a state: no address)
        self.game.narrow, self.explorer = set(x.narrow) | set(x.within) | x.closed, x
        return x

    @staticmethod
    def record():
        return {"runs": 0, "same": 0, "diff": 0, "wild": 0, "shift": 0, "yes": 0, "nan": 0, "part": collections.Counter(), "soft": set(), "why": [], "kinds": [],
                "upper": [], "unread": [], "ignored": set(), "left": set(), "known": collections.Counter(), "such": {}}

    def once(self, usa, budget, obj=None, also=(), inside=()):
        self.maybe, self.jumps, self.again = [], [], False
        rec = self.record()
        try:
            f, entry, sig, expand = self.prepare(usa, obj, also, inside)
        except Missing as e:
            rec["untested"] = str(e)
            return rec
        x = self.explore(f, sig, lambda run, inputs: self.compare(entry, sig, run, inputs, expand, rec))
        if self.know is not None:
            x.bits = self.know.get((usa, expand, inside), 0)
        budget, idle = self.runs(budget), 0
        for i, w in enumerate(self.worlds if self.t.live is None else self.t.live[usa]):
            if i >= self.t.seeds:                                              # a further one as long as they show new ways, for a while
                seen, ways = x.ways(self.parts)
                if seen == ways or idle > 1 or x.runs > 15000:
                    break
            before = x.bits
            self.game.seed(w)
            self.ours.seed(w)
            x.seed(w, self.inputs(w, usa, f.start, sig), budget, expand)
            idle = 0 if x.bits != before else idle + 1
        rec["expand"] = [self.g.name(a) for a in (*expand, *inside)]
        rec["lacks"] = self.lacks                                              # registers the code reads as it got them, without a parameter in ours
        rec["ways"], rec["gameruns"], rec["size"] = x.ways(self.parts), x.runs, len(f.reach)
        if self.know is not None:
            self.know[usa, expand, inside], (rec["seen"], rec["asked"]) = x.bits, x.seen(self.parts)
        return rec


def grade(r):
    if "runs" not in r or "untested" in r:
        return "untested"
    if r["diff"] > r["wild"] + r["shift"] + r.get("yes", 0):
        return "differs"
    if r.get("yes"):
        return "differs (yes or no)"
    if r["shift"]:
        return "differs (wide shift)"
    if r["upper"]:
        return "differs (upper bits)"
    if r["diff"]:
        return "differs (wild pointers)"
    return "known" if r["known"] else "same" if r["same"] else "no clear run"


class Session:
    """checks many functions of a tree in several processes"""

    def __init__(self, tree, cache, seeds=4, jobs=0, old=False, log=print, rules=None, more=20, folder=None):
        """seeds: made-up memories that every function is tried on; more: up to how many others when they still show new ways.
        rules: {address, '' for all: [(pattern, why a difference that matches is none)]}; folder: moments of the running game, see live.py (several with commas)"""
        os.makedirs(cache, exist_ok=True)
        self.jobs, self.log = jobs or max(1, (os.cpu_count() or 2) - 2), log
        engine.load(cache)                                                     # (built once, here: the processes only load them)
        engine.clib(cache)
        self.t = Tree(tree, cache, self.jobs, old, log)
        self.t.rules, self.t.seeds, self.t.live = rules or {}, seeds, {} if folder else None
        self.worlds = worlds(seeds + more, self.t.g.code, ((HEAP, HEAP_SIZE), (FRESH, FRESH_SIZE), (DATA, IMAGE_END - DATA), (TLS, PAGE)), cache)
        for w in self.worlds:                                                  # (made once, here: the processes share them)
            for p in range(64):
                w.page(0xE0000000 | p << 12)
        self.moments = live.load(folder.split(","), self.t.g, self.worlds[0]) if folder else {}

    def walk(self, u, budget, down=0, patience=3000, save=None, obj=None):
        """The records of function u on its moments of the running game (live.walk), and with `down` of all that it calls from there. A place at which a process ends (the
        emulator crashes now and then) is tried once more; one where it ends again, or that takes more than `patience` seconds, is left out and stands in the
        record as "lost". -> (records, functions that ran and could not be checked)"""
        ctx, objs, some = multiprocessing.get_context("fork"), self.t.objs, self.moments[u]
        limit, turn = live.Limit(ctx.Array("I", len(objs)), {f: i for i, f in enumerate(objs)}, down), ctx.Value("I", 0)
        self.share = max(1, -(-down // len(some)), down // 4)                  # (from places far from each other, when there are so many)
        random.Random(1).shuffle(some)
        res, running, told, ran, skip, failed, redo = {}, [], time.time(), set(), set(), collections.Counter(), []
        had, owed = collections.defaultdict(set), collections.defaultdict(dict)          # {number of a moment: places there that are tested}, {the same: {place where a process ended: function}}
        start = min(self.jobs, len(some))
        while start or running:
            for start in range(start, 0, -1):
                rx, tx = ctx.Pipe(False)
                q = ctx.Process(target=self.down, args=(u, turn, budget, down, tx, limit, obj, frozenset(skip), redo.pop() if redo else None))
                q.start()
                tx.close()
                running.append([q, rx, time.time(), None])
            start = 0
            for x in list(running):
                q, rx, since, at = x
                done = lost = False
                while not done and rx.poll(0.01):
                    try:
                        f, got = json.loads(rx.recv())
                    except (EOFError, OSError):                                # it has ended before its time
                        done = lost = True
                        break
                    x[2] = time.time()
                    if isinstance(got, dict):
                        live.merge(res, "%08X" % f, got)
                        had[at[1]].add(at[3])
                        for place in at[3], *got.get("lost", ()):
                            owed[at[1]].pop(place, None)
                    elif f:
                        x[3] = at = f, *got                                    # what it does next: (function, number of the first moment, what, place)
                    else:
                        done = True
                        ran.update(got)
                if not done and time.time() - x[2] > patience:
                    q.kill()
                    done = lost = True
                    failed[at] += 1                                            # (not again)
                if not done:
                    continue
                q.join()
                running.remove(x)
                if lost:
                    if at is None:
                        raise RuntimeError("the checker's process ended before its first function")
                    f, i, what, place = at
                    failed[at] += 1
                    if down and what == "check":
                        owed[i][place] = f
                    if failed[at] > 1:
                        skip.add((what, place))
                        owed[i].pop(place, None)
                        live.merge(res, "%08X" % f, {"lost": [place + (" (on the way down)" if what == "down" else "")], "path": objs[f][1], "kind": objs[f][3]})
                        if down and what == "check":
                            limit.back(f)                                      # (another moment may be tested in its place)
                    redo.append((i, frozenset(had[i]), dict(owed[i])))
                    start += 1
            if time.time() > told + 60:
                told = time.time()
                self.log("  %d functions" % len(res))
                if save:
                    save(res)
        return res, {f for f in ran if "%08X" % f not in res}

    def down(self, u, turn, budget, down, conn, limit, obj, skip, first):
        def moments():                                                         # (each process takes the next one when it is ready)
            if first:
                yield first[0], self.moments[u][first[0]]
            while True:
                with turn.get_lock():
                    i, turn.value = turn.value, turn.value + 1
                if i >= len(self.moments[u]):
                    return
                yield i, self.moments[u][i]
        tell = lambda f, what: conn.send(json.dumps((f, what)))
        tell(0, sorted(live.walk(Checker(self.t, self.worlds), u, moments(), budget, down, tell, limit, obj, skip, self.share, *(first or ())[1:])))
        conn.close()
        os._exit(0)

    def child(self, addrs, now, conn, budget, obj):
        c, out = Checker(self.t, self.worlds), {}
        for u in addrs:
            now.value, began = u, time.time()
            r = out["%08X" % u] = c.check(u, budget, obj)
            r["path"], r["kind"], r["time"] = self.t.objs[u][1], self.t.objs[u][3], round(time.time() - began, 2)
            c.forget()
        conn.send(json.dumps(out))
        conn.close()
        os._exit(0)

    def check(self, addrs, budget=60, obj=None, patience=900, save=None):
        """{'XXXXXXXX': record}. A function that kills its process or takes longer than `patience` seconds is reported as that.
        save: called with the records so far every minute"""
        ctx = multiprocessing.get_context("fork")
        addrs = [u for u in addrs if u in self.t.objs]
        size = max(1, min(20, len(addrs) // (4 * self.jobs) + 1))
        chunks, res, running, again = [addrs[i:i + size] for i in range(0, len(addrs), size)], {}, [], set()
        began, told = time.time(), 0
        while chunks or running:
            while chunks and len(running) < self.jobs:
                part, now = chunks.pop(0), ctx.Value("L", 0, lock=False)
                rx, tx = ctx.Pipe(False)
                q = ctx.Process(target=self.child, args=(part, now, tx, budget, obj))
                q.start()
                tx.close()
                running.append([q, rx, part, now, time.time(), 0])
            for x in list(running):
                q, rx, part, now, since, at = x
                got = None
                if rx.poll(0.01):
                    try:
                        got = json.loads(rx.recv())
                    except (EOFError, OSError):
                        got = {}
                elif now.value != at:
                    x[4], x[5] = time.time(), now.value
                elif time.time() - since > patience:
                    q.kill()
                    got = {}
                if got is None:
                    continue
                q.join()
                running.remove(x)
                res.update(got)
                if not got:
                    bad = now.value
                    if bad not in part:
                        raise RuntimeError("the checker's process ended before its first function")
                    if bad in again:
                        res["%08X" % bad] = {"untested": "the checker stopped at it", "path": self.t.objs[bad][1], "kind": self.t.objs[bad][3]}
                    else:                                                      # (the emulator crashes now and then: once more, alone)
                        again.add(bad)
                        chunks.append([bad])
                    if len(part) > 1:
                        chunks.insert(0, [u for u in part if u != bad])
            if time.time() - began > told + 60:
                told += 60
                self.log("  %d of %d" % (len(res), len(addrs)))
                if save:
                    save(res)
        return res
