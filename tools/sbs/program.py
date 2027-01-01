"""The game's program: code, function bounds, what the code of a function does (decoded with capstone)."""
import array
import bisect
import json
import os
import re
import capstone

TEXT, RO, DATA, DATA_END, BSS_END, IMAGE_END = 0x100000, 0x693000, 0x6FF000, 0x7279F0, 0x7AF434, 0x7B0000
LIBRARY = 0x100C00                              # below it: the compiler's runtime library
COPY, CLEAR, FILL_EABI, FILL, IDIV, UDIV, LDIV, ULDIV, F2L, L2F, UL2F = range(11)
ANY_REGISTER = 0xFFFF000F                       # r0 to r3, s0 to s15: see Game.sets
NOP, RETURN = 0xE320F000, 0xE12FFF1E
# the compiler's helpers that a C text writes as an operator or calls by name (USA addresses)
HELPERS = {0x0010E3C4: COPY, 0x0010E74C: COPY, 0x00110D44: COPY, 0x001163A0: COPY, 0x00116428: COPY, 0x00110490: CLEAR,
           0x001164F4: CLEAR, 0x001164C4: FILL_EABI, 0x001164A8: FILL, 0x001104E4: IDIV, 0x00110710: UDIV, 0x0011624C: LDIV,
           0x00115F34: ULDIV, 0x00114608: F2L, 0x00691F30: L2F, 0x00691F28: UL2F}
PANIC = 0x0010C1B8                              # what a system call that failed leads to: it writes down what its registers hold and ends the program
CC = ("eq", "ne", "hs", "lo", "mi", "pl", "vs", "vc", "hi", "ls", "ge", "lt", "gt", "le", "", "")


def holds(cc, f):
    """does condition cc (0..14) hold for the flags f = NZCV"""
    n, z, c, v = f >> 3 & 1, f >> 2 & 1, f >> 1 & 1, f & 1
    x = (z, c, n, v, c and not z, n == v, not z and n == v, True)[cc >> 1]
    return bool(x) != bool(cc & 1) if cc < 14 else True


def is_call(x):
    """bl, blx"""
    return x >> 28 != 15 and x & 0x0F000000 == 0x0B000000 or x >> 25 == 0x7D or x & 0x0FFFFFF0 == 0x012FFF30


def written(x):
    """the registers r0 to r14 that the ARM instruction x writes, as bits (a call: none, what it leaves is the called function's)"""
    op, load, rn, rd = x >> 25 & 7, x & 0x00100000, x >> 16 & 15, x >> 12 & 15
    if x >> 28 == 15 or op == 5:
        return 0
    moved = 1 << rn if not x & 0x01000000 or x & 0x00200000 else 0             # (an address that moves on)
    if op == 0 and x & 0x90 == 0x90:
        if x & 0x60:                                                           # ldrh, strh, ldrsb, ldrsh; ldrd, strd
            return moved | (1 << rd if load else 3 << rd if x & 0xF0 == 0xD0 else 0)
        if x & 0x01000000:                                                     # swp, ldrex, strex; ldrexd
            return (3 if x & 0x00F00000 == 0x00B00000 else 1) << rd
        return 1 << rn | (1 << rd if x & 0x00C00000 else 0)                    # mul, mla; umull and the others with two
    if op < 2:
        o, k = x >> 21 & 15, x >> 4 & 15
        if not 8 <= o <= 11:
            return 1 << rd
        if load or op == 1:                                                    # cmp and the others; msr, nop
            return 0
        if x & 0x90 == 0x80:                                                   # smlabb and the others; smlalbb
            return 1 << rn | (1 << rd if o == 10 else 0)
        return 1 << rd if k == 5 or k == 0 and not o & 1 or k == 1 and o == 11 else 0       # qadd, mrs, clz
    if op == 3 and x & 16:                                                     # sxtb, pkhbt, rev ...; smlad, smmul, usad8; smlald
        many = x & 0x0F800000 == 0x07000000
        return 1 << (rn if many or x & 0x0FF000F0 == 0x07800010 else rd) | (1 << rd if many and x >> 20 & 7 == 4 else 0)
    if op < 4:
        return moved | (1 << rd if load else 0)
    if op == 4:
        return (x & 0x7FFF if load else 0) | (1 << rn if x & 0x00200000 else 0)
    if op == 6:
        return (1 << rd | 1 << rn if load else 0) if x & 0x0FE00000 == 0x0C400000 else 1 << rn if x & 0x00200000 else 0
    return 1 << rd if x & 0x01000010 == 16 and load and rd != 15 else 0        # mrc, vmov


def vfp(x):
    """What the instruction x does to the float registers: (kind, the first s register, how many), or None. Kinds: 'calc' a float that it calculates,
    'set' another value, 'out' what is in them goes to registers r, 'store' to memory"""
    if x >> 28 == 15 or x & 0x0C000E00 != 0x0C000A00 or x & 0x0F000000 == 0x0F000000:
        return None
    dbl, load = x >> 8 & 1, x & 0x00100000
    one = lambda hi, lo: (x >> hi & 15) << 1 | x >> lo & 1
    d, n, m = (one(*q) & ~dbl for q in ((12, 22), (16, 7), (0, 5)))
    if not x & 0x02000000:
        if x & 0x0FE00000 == 0x0C400000:                                       # vmov of two
            return "out" if load else "set", m, 2
        return "set" if load else "store", d, x & 0xFF if x & 0x01200000 != 0x01000000 else 1 + dbl
    if x & 16:
        return None if x & 0x00C00000 else ("out" if load else "set", n + (x >> 21 & dbl), 1)                    # (vmrs, vmsr); vmov
    if x & 0x00B00000 == 0x00B00000:
        o = x >> 16 & 15
        if o in (4, 5):                                                        # vcmp
            return None
        if o == 7:                                                             # a float to a double, or back
            return "calc", one(12, 22) if dbl else (x >> 12 & 15) << 1, 2 - dbl
        if o in (12, 13):                                                      # a whole number of a float
            return "set", one(12, 22), 1
        if o == 0 and not x & 0x80:                                            # vmov
            return "set", d, 1 + dbl
    return "calc", d, 1 + dbl


CORE, LOAD, STORE, FLOAD, FSTORE, CALC, FMOVE, OUT, IN, MOVE = range(1, 11)


def moves(x):
    """what the instruction x does to the marks of the registers, as a number: the kind << 28 | which ones, see marks() in hooks.c"""
    kind, first, n = vfp(x) or ("", 0, 0)
    op, load, rn, rd = x >> 25 & 7, x & 0x00100000, x >> 16 & 15, x >> 12 & 15
    if x >> 28 == 15:
        return 0
    if kind and op == 6 and x & 0x0FE00000 != 0x0C400000:                      # vldr, vldm; vstr, vstm
        return (FLOAD if load else FSTORE) << 28 | min(n, 32) << 16 | first
    if kind == "calc":                                                         # (no double leaves a function of this game: one is compared to the last bit)
        return CALC << 28 | (n == 1) << 24 | n << 16 | first
    if kind == "out" or kind == "set" and (op == 6 or x & 16):                 # vmov between the two kinds of registers, of one or two
        return (OUT if kind == "out" else IN) << 28 | n << 16 | first << 8 | (rn << 4 if n == 2 else 0) | rd
    if kind == "set":
        if x & 0x000F0000:                                                     # a whole number of a float
            return CALC << 28 | n << 16 | first
        dbl = x >> 8 & 1
        return FMOVE << 28 | n << 16 | ((x & 15) << 1 | x >> 5 & 1 & ~dbl) << 8 | first
    if op == 4:
        return (LOAD if load else STORE) << 28 | x & 0xFFFF
    if op == 2 or op == 3 and not x & 16:                                      # ldr, str, also of a byte (which hooks.c sees by its size)
        return (LOAD if load else STORE) << 28 | 1 << rd
    if op == 0 and x & 0x90 == 0x90 and x & 0x60:                              # ldrh, ldrsb ...; ldrd, strd
        two = not load and x & 0x40
        return (LOAD if load or two and not x & 0x20 else STORE) << 28 | (3 if two else 1) << rd & 0xFFFF
    if x & 0x0FE00FF0 == 0x01A00000 or x & 0x0FA00FFF == 0x03800102 or x & 0x0FE00FFF == 0x02200102:              # mov; the highest bit: orr, bic; eor
        return MOVE << 28 | (x & 15 if op == 0 else rn) << 4 | rd
    return CORE << 28 | written(x)


def param_places(text):
    """{parameter: (its place in the game, bytes)} where a converted text gives them (// PARAM param_6 Stack[0x4]:8)"""
    return {n: (k, int(o or "0", 16), int(z)) for n, k, o, z in re.findall(r"^// PARAM (\w+) (\w+)(?:\[(0x[0-9a-f]+)\])?:(\d+)", text, re.M)}


class Game:
    def __init__(self, tree):
        m = json.load(open(tree + "/decomp/eu_usa_map.json"))
        self.eu = {int(k, 16): int(v["eu"], 16) for k, v in m.items()}
        for k, v in json.load(open(tree + "/native/extra_functions.json")).items():
            self.eu.setdefault(int(k, 16), int(v, 16))
        # functions that the map does not have: the converted text or the native file says where they are
        said = re.compile(r"USA ([0-9A-F]{8})\s*(?:<- |\()EU ([0-9A-F]{8})")
        self.places = {}                            # {USA address: {parameter: (its place, bytes)}} where a text gives them
        for rel, addrs in json.load(open(tree + "/decomp/jobs.json")):
            if rel.startswith("ghidra_fallback/") and addrs and (int(addrs[0], 16) not in self.eu or not rel.endswith(".cpp")):
                with open(tree + "/decomp/src/" + rel, errors="replace") as f:
                    t = f.read()
                for m in said.finditer(t):
                    self.eu.setdefault(int(m[1], 16), int(m[2], 16))
                ps = param_places(t)
                if ps:
                    self.places[int(addrs[0], 16)] = ps
        for d in ("hot", "robust", "compilefix", "gameplay", "core", "framework", "route", "game", "sdk", "runtime"):
            p = tree + "/native/" + d
            for f in os.listdir(p):
                m = re.fullmatch(r"func_([0-9A-F]{8})\.c", f)
                if m and int(m[1], 16) not in self.eu:
                    with open(p + "/" + f, errors="replace") as h:
                        for m in said.finditer(h.read()):
                            self.eu.setdefault(int(m[1], 16), int(m[2], 16))
        starts = self.starts = sorted(set(self.eu.values()) | {RO})
        self.end = dict(zip(starts, starts[1:]))
        # (without the code that part() names, and with what parts() has found: what a check names besides is not to change what is known of any function)
        self.begins, self.known = set(self.end), set(self.end)
        self.usa = {}
        for u, e in self.eu.items():
            self.usa.setdefault(e, u)
        self.code = open(tree + "/build/rom/eu_code.bin", "rb").read()
        w = self.words = array.array("I", self.code[:RO - TEXT])
        st = set(starts)
        self.thumb = set()
        for i, x in enumerate(w):
            if x >> 25 == 0x7D:
                t = TEXT + i * 4 + 8 + (((x & 0xFFFFFF) ^ 0x800000) - 0x800000) * 4 + (x >> 23 & 2)
                if t in st:
                    self.thumb.add(t)
        for a in starts[:-1]:                                                  # push {.., lr} of Thumb code, and no ARM instruction that always runs
            if w[a - TEXT >> 2] >> 8 & 0xFF == 0xB5 and w[a - TEXT >> 2] >> 28 != 14:
                self.thumb.add(a)
        thumb, todo = capstone.Cs(capstone.CS_ARCH_ARM, capstone.CS_MODE_THUMB), sorted(self.thumb)
        thumb.skipdata = True
        while todo:                                                            # what Thumb code calls with bl is Thumb code as well
            a = todo.pop()
            for _, _, m, op in thumb.disasm_lite(self.code[a - TEXT:self.end[a] - TEXT], a):
                if m == "bl" and op.startswith("#"):
                    t = int(op[1:], 16)
                    f = t if t in st else starts[bisect.bisect_right(starts, t) - 1]
                    if f not in self.thumb and f >= TEXT:
                        self.thumb.add(f)
                        todo.append(f)
        # constants that code adds to its own place (ldr r, [pc, #n]; ...; add r, pc, r): a copy of the code needs others
        self.offsets = set()
        for i, x in enumerate(self.words[:(RO - TEXT) >> 2]):
            if x & 0xFFFF0FF0 == 0xE08F0000:
                q = next((q for q in range(i - 1, max(i - 24, 0), -1) if self.words[q] & 0x0F7F0000 == 0x051F0000 and self.words[q] >> 12 & 15 == x & 15), None)
                if q is not None:
                    y = self.words[q]
                    self.offsets.add(TEXT + 4 * q + 8 + (y & 0xFFF) * (1 if y & 0x00800000 else -1))
        # places that code names relative to itself (add r, pc, #n): texts, tables, functions
        self.near = set()
        for i, x in enumerate(w):
            if x >> 28 != 15 and x & 0x0FFF0FFF == 0x01A0000F:                 # mov r, pc
                self.near.add(TEXT + 4 * i + 8)
            if x >> 28 != 15 and x & 0x0FFF0000 in (0x028F0000, 0x024F0000):
                n = x & 0xFF
                r = (x >> 8 & 15) * 2
                n = (n >> r | n << 32 - r) & 0xFFFFFFFF
                a, y, rd = TEXT + 4 * i + 8 + (n if x & 0x00800000 else -n), w[i + 1], x >> 12 & 15
                self.near.add(a)
                if y >> 28 == 14 and y & 0x0F6F0000 == 0x02000000 | 0x00400000 | rd << 16 or y >> 16 == 0xE280 | rd:      # and add r, r, #m: further away
                    m, r = y & 0xFF, (y >> 8 & 15) * 2
                    m = (m >> r | m << 32 - r) & 0xFFFFFFFF
                    self.near.add(a + m if y & 0x00800000 else a - m)
        # numbers of the program that look like what the checker puts into registers which nobody has set, see unset()
        self.alike = {x for x in w if x >> 24 & 0x7F == 0x0B}
        self.alike |= {v for v in ((x & 0xFF) >> (x >> 7 & 30) | (x & 0xFF) << 32 - (x >> 7 & 30) & 0xFFFFFFFF for x in w if x & 0x0E000000 == 0x02000000 and x >> 28 != 15) if v >> 24 & 0x7F == 0x0B}
        self.live, self.made = {}, {}
        self.takes = self.live                                                 # (for functions that are called: check.Tree knows more)
        for k, v in json.load(open(tree + "/native/robust/tools/livein3.json")).items():
            e = self.eu.get(int(k, 16))
            if e:
                self.live[e] = v["final"]
        self.this = {self.eu[int(x, 16)] for x in json.load(open(tree + "/native/returns_this.json")) if int(x, 16) in self.eu}
        self.helper, self.panic = {self.eu[u]: k for u, k in HELPERS.items() if u in self.eu}, self.eu.get(PANIC)
        self.fns, self.calling, self.stopping, self.named, self.may_set = {}, None, {}, None, {}
        self.cap = capstone
        self.md = capstone.Cs(capstone.CS_ARCH_ARM, capstone.CS_MODE_ARM)
        self.md.detail = True

    def addr(self, usa):
        """the EU address of a USA function; the converter named one that the map does not have by its EU address"""
        e = self.eu.get(usa)
        if e is None and TEXT <= usa < RO:
            e = self.eu[usa] = usa
        return e

    def word(self, a):
        return self.words[(a - TEXT) >> 2]

    def unset(self, v):
        """is this what the checker has put into a register that nobody has set (gamecpu.UNSET; its highest bit may be turned round), and no number of the program itself"""
        return v >> 16 & 0x7FFF == 0x0BAD and v not in self.alike

    def table(self, a):
        """is a table of functions at the address a in the program's data"""
        return TEXT <= a and a + 4 <= DATA_END and int.from_bytes(self.code[a - TEXT:a - TEXT + 4], "little") in self.end

    def pointed(self):
        """the functions whose address stands somewhere in the program: they can be called through a pointer, by nobody knows whom"""
        if self.named is None:
            some = (set(array.array("I", self.code[:DATA_END - TEXT & ~3])) | self.near) & self.end.keys()
            self.named = some | {self.canon(a) for a in some}
        return self.named

    def constructs(self, a):
        """does the function at a put the address of a table of functions at the start of what it gets in r0: it makes an object there and gives
        it back"""
        if a not in self.made:
            tables, own, self.made[a] = set(), {0}, False
            for p in self.fn(a).reach[:120] if a in self.end and a >= LIBRARY and a not in self.thumb else ():
                x = self.word(p)
                rn, rd = x >> 16 & 15, x >> 12 & 15
                if is_call(x):
                    to = self.canon(p + 8 + (((x & 0xFFFFFF) ^ 0x800000) - 0x800000) * 4)
                    own -= {1, 2, 3, 12} | (set() if to in self.this or self.constructs(to) else {0})
                    tables -= {0, 1, 2, 3, 12}
                elif rd in tables and rn in own and (x & 0x0F700FFF == 0x05000000 or x & 0x0F700000 == 0x04000000):       # str r, [r]; str r, [r], #n
                    self.made[a] = True
                    break
                elif x & 0x0F7F0000 == 0x051F0000:                             # ldr r, [pc, #n]
                    v = self.word(p + 8 + (x & 0xFFF) * (1 if x & 0x00800000 else -1))
                    tables = tables | {rd} if RO <= v < DATA_END - 12 and v & 3 == 0 and any(self.table(v + 4 * i) for i in range(3)) else tables - {rd}
                    own = own - {rd}
                elif x & 0x0FF00000 == 0x02800000 and rn in tables:            # add r, r, #n
                    tables, own = tables | {rd}, own - {rd}
                elif x & 0x0FF00FF0 == 0x01A00000:                             # mov
                    own = own | {rd} if x & 15 in own else own - {rd}
                elif x >> 26 & 3 == 0 and not x & 0x0F000000 == 0x03000000 and x >> 21 & 15 not in (8, 9, 10, 11) or x & 0x0C100000 == 0x04100000:
                    own, tables = own - {rd}, tables - {rd}
        return self.made[a]

    @staticmethod
    def somewhere(x):
        """does the instruction x go to what a register or the memory says: a call or a jump of which nobody knows where it leads (but for a return)"""
        return x & 0x0FFFFFD0 == 0x012FFF10 and x & 0x0FFFFFFF != 0x012FFF1E or x & 0x0C10F000 == 0x0410F000 and x >> 16 & 15 != 13 or x & 0x0FFFFFF0 == 0x01A0F000 and x & 15 != 14

    def sets(self, a):
        """The registers r0 to r3 (bits 0 on) and s0 to s15 (bits 16 on) that the function at a may write, with all that it calls. The game's compiler knows that of every
        function and keeps its own values in the others."""
        if a not in self.may_set:
            got, todo, seen = 0, [a], set()
            while todo and got != ANY_REGISTER:
                q = self.canon(todo.pop())
                if q in seen:
                    continue
                seen.add(q)
                f = self.fn(q) if q in self.known and q not in self.thumb and len(seen) < 300 else None
                if f is None or any(self.somewhere(self.word(p)) and p not in f.tables for p in f.reach):
                    got = ANY_REGISTER
                    break
                for _, regs in f.writes:
                    got |= regs
                todo += [to for _, to in f.calls + f.tails] + [f.end] * f.over
            self.may_set[a] = got
        return self.may_set[a]

    def stops(self, a):
        """does the function at a end the program: svc 3 or 0x3C, or jumps to one that does it and never comes back itself (what a failed check calls)"""
        if a not in self.stopping:
            self.stopping[a] = False
            if a in self.end and a not in self.thumb:
                f = self.fn(a)
                back = any(x & 0x0FFFFFF0 == 0x012FFF10 or x & 0x0E108000 == 0x08108000 or x & 0x0C10F000 == 0x0410F000 for x in map(self.word, f.reach))
                self.stopping[a] = self.word(a) & 0x0FFFFFFF in (0x0F000003, 0x0F00003C) or bool(not back and not f.over and f.tails) and all(
                    self.stops(self.canon(t)) for _, t in f.tails)
        return self.stopping[a]

    def empty(self, a):
        """does the function at a do nothing"""
        return LIBRARY <= a < RO and a & 3 == 0 and self.word(a) == RETURN

    def canon(self, a):
        """where a call really goes: past one-instruction branches and entries that only run on into the next function"""
        for _ in range(6):
            if not TEXT <= a < RO or a & 3:
                return a
            x = self.word(a)
            if x >> 24 == 0xEA:
                a = a + 8 + (((x & 0xFFFFFF) ^ 0x800000) - 0x800000) * 4
            elif x in (0xE1A00000, 0xE320F000) and a + 4 in self.end:
                a += 4
            elif x == 0xE28FC001 and self.word(a + 4) == 0xE12FFF1C:           # add ip, pc, #1; bx ip: to Thumb code
                return a + 8
            else:
                return a
        return a

    def part(self, a):
        """code that the map has no name for (a function jumps to it): from there to the end of the entry it lies in"""
        if a not in self.end:
            self.end[a] = self.end[self.starts[bisect.bisect_right(self.starts, a) - 1]]

    def fn(self, a, calls=()):
        """calls: functions our text calls; code that runs on into one of them ends there, for the one who asks so"""
        f = self.fns.get(a)
        if f is None:
            f = self.fns[a] = Function(self, a)
        cut = tuple(sorted(c for c in calls if f.start < c < f.end))
        if cut:
            f = self.fns.get((a, cut))
            if f is None:
                f = self.fns[a, cut] = Function(self, a, cut)
        return f

    def parts(self):
        """all code that functions jump to and the map has no name for (see part), given one: what is known of a function is not to depend on which others were looked at before"""
        some, todo = [], [a for a in self.starts if LIBRARY <= a < RO and a not in self.thumb]
        while todo:
            for to in {self.canon(to) for _, to in self.fn(todo.pop()).tails}:
                if LIBRARY <= to < RO and to & 3 == 0 and to not in self.end:
                    self.part(to)
                    some.append(to)
                    todo.append(to)
        return some

    def within(self, at):
        """the start of the function that has the instruction at `at`"""
        return self.starts[bisect.bisect_right(self.starts, at) - 1]

    def callers(self):
        """{EU address of a function: [places that call it or jump to it]}"""
        if self.calling is None:
            self.calling = {}
            for i, x in enumerate(self.words):
                if x >> 28 != 15 and x & 0x0E000000 == 0x0A000000:
                    to = self.canon(TEXT + 4 * i + 8 + (((x & 0xFFFFFF) ^ 0x800000) - 0x800000) * 4)
                    if to in self.end:
                        self.calling.setdefault(to, []).append(TEXT + 4 * i)
        return self.calling

    def name(self, a):
        u = self.usa.get(a) or self.usa.get(a & ~1)
        return "func_%08X" % u if u else "%08X" % a


SETTER = {"cmp", "cmn", "tst", "teq"}


class Function:
    """What the code at a does, as far as it can be reached from its start."""

    def __init__(self, g, a, calls=()):
        self.g, self.start = g, a
        hi, n = g.end[a], 0
        while hi < RO and hi not in calls and n < 4:                           # code that goes on in the next function
            over, table = self.flow(a, hi)[1:]
            if not over and not table:
                break
            hi, n = g.end[hi], n + (not table)                                 # (the map has some of a switch's cases as functions)
        self.end = hi
        self.calls, self.tails, self.special, self.tables, self.floads, self.counts = [], [], {}, set(), [], []
        self.fstores, self.writes, self.does = [], [], []
        self.walk()

    @staticmethod
    def leaves(x):
        """an unconditional instruction after which the next one does not run (returns, jumps other than b)"""
        return x >> 28 == 14 and (x & 0x0FFFFFFF == 0x012FFF1E or x & 0x0E108000 == 0x08108000 or x & 0x0C10F000 == 0x0410F000
                                  or (x & 0x0C00F000 == 0x0000F000 and (x >> 21) & 15 not in (8, 9, 10, 11) and x & 0x0F000000 != 0x03000000)
                                  or x & 0x0FFFFFF0 == 0x012FFF10)

    def flow(self, lo, hi):
        """the addresses that can run, in no order; whether the code runs on into hi; whether it jumps to places behind it that are no function's
        start (a switch's cases, a part shared with it)"""
        g, seen, todo, over, table = self.g, set(), [lo], False, False
        while todo:
            p = todo.pop()
            while p not in seen:
                if p == hi:
                    over = True
                if not lo <= p < hi:
                    break
                seen.add(p)
                x = g.word(p)
                c = x >> 28
                if c != 15 and x & 0x0F000000 == 0x0A000000:
                    to = p + 8 + (((x & 0xFFFFFF) ^ 0x800000) - 0x800000) * 4
                    if lo <= to < hi:
                        todo.append(to)
                    elif hi <= to < hi + 0x2000 and to not in g.begins:
                        table = True                                           # a jump into the middle of what the map has as the next function
                    if c == 14:
                        break
                elif x & 0x0FFFFFF0 in (0x008FF100, 0x079FF100):              # add pc, pc, r, lsl 2; ldr pc, [pc, r, lsl 2]
                    q = p + 8
                    for _ in range(512):
                        if q + 4 > hi:
                            break
                        y = g.word(q)
                        if x & 0x04000000:
                            if hi <= y < hi + 0x2000 and not y & 3:
                                table = True
                            if not lo <= y < hi:
                                break
                            todo.append(y)
                        else:
                            if y & 0x0F000000 != 0x0A000000:
                                break
                            todo.append(q)
                        q += 4
                    if c == 14:
                        break
                elif self.leaves(x):
                    break
                p += 4
        return seen, over, table

    def walk(self):
        g, cap = self.g, self.g.cap
        reach, self.over, _ = self.flow(self.start, self.end)                  # over: runs on into the next function
        self.reach = sorted(reach)
        rid = {getattr(cap.arm, "ARM_REG_R%d" % i): i for i in range(13)}
        rid.update({cap.arm.ARM_REG_SP: 13, cap.arm.ARM_REG_LR: 14, cap.arm.ARM_REG_PC: 15, cap.arm.ARM_REG_SB: 9, cap.arm.ARM_REG_SL: 10,
                    cap.arm.ARM_REG_FP: 11, cap.arm.ARM_REG_IP: 12})
        sid = {getattr(cap.arm, "ARM_REG_S%d" % i): i for i in range(32)}
        did = {getattr(cap.arm, "ARM_REG_D%d" % i): i for i in range(16)}
        whole = {}                                                             # {s register: the load that filled it last}
        for p in self.reach:
            x = g.word(p)
            c = x >> 28
            kind, first, n = vfp(x) or ("", 0, 0)
            regs = written(x) & 15 | ((1 << n) - 1 << first & 0xFFFF) << 16 if kind in ("calc", "set") else written(x) & 15
            if regs:
                self.writes.append((p, regs))
            self.does.append((p, moves(x)))
            if x & 0x0FBF0E50 == 0x0EB80A40 and c != 15 and (x & 15) << 1 | x >> 5 & 1 in whole:      # a whole number made a float: it was no float in memory
                self.floads.remove(whole.pop((x & 15) << 1 | x >> 5 & 1))
            for i in range(first, first + n) if kind in ("calc", "set") else ():
                whole.pop(i, None)
            if c == 15:
                if x & 0xFE000000 == 0xFA000000:
                    self.calls.append((p, p + 8 + (((x & 0xFFFFFF) ^ 0x800000) - 0x800000) * 4 + (x >> 23 & 2) | 1))
                continue
            if x & 0x0E000000 == 0x0A000000:
                to = p + 8 + (((x & 0xFFFFFF) ^ 0x800000) - 0x800000) * 4
                if x & 0x01000000:
                    self.calls.append((p, to))
                elif not self.start <= to < self.end:
                    self.tails.append((p, to))
                if c != 14:
                    self.special[p] = (c, None)
                continue
            if x & 0x0FFFFFF0 in (0x008FF100, 0x079FF100):
                self.tables.add(p)                                             # a switch
            if x & 0x0F300E00 == 0x0D100A00 or x & 0x0E100E00 == 0x0C100A00 and x & 0x0FE00000 != 0x0C400000:
                self.floads.append(p)                                          # vldr, vldm
                if x & 0x0F300F00 == 0x0D100A00:
                    whole[first] = p
            elif x & 0x0E100E00 == 0x0C000A00 and x & 0x0FE00000 != 0x0C400000:
                self.fstores.append(p)                                         # vstr, vstm
            if x & 0x0E000090 == 0x00000010 and x & 0x01900000 != 0x01000000:
                self.counts.append((p, x >> 8 & 15))                           # a shift by a register
            top = x & 0x0FFFFFFF
            alu = x & 0x0C000000 == 0 and x & 0x00100000 and not (x & 0x02000090 == 0x90) and x & 0x0FFFFFD0 != 0x012FFF10
            vcmp = x & 0x0FBE0E50 == 0x0EB40A40
            if x & 0x0FBE0F50 == 0x0EBC0A40:                                   # vcvt.s32.f32, vcvt.u32.f32
                self.special[p] = (c, ("cvt", ("s", (x & 15) << 1 | x >> 5 & 1), ("i", x >> 16 & 1)))
                continue
            if not alu and not vcmp:
                if c != 14 and top != 0x0EF1FA10:
                    self.special[p] = (c, None)
                continue
            s = None
            for i in g.md.disasm(g.code[p - TEXT:p - TEXT + 4], p):
                if vcmp:
                    o = i.operands
                    dbl = o[0].reg in did
                    s = ("fcmp", ("d", did[o[0].reg]) if dbl else ("s", sid.get(o[0].reg, 0)),
                         ("i", 0) if len(o) < 2 or o[1].type != cap.arm.ARM_OP_REG else ("d", did[o[1].reg]) if dbl else ("s", sid.get(o[1].reg, 0)))
                    break
                ops = []
                for o in i.operands:
                    if o.type == cap.arm.ARM_OP_REG and o.reg in rid:
                        sh = None
                        if o.shift.type:
                            sh = (o.shift.type, o.shift.value if o.shift.type <= 5 else ("r", rid.get(o.shift.value, 0)))
                        ops.append(("r", rid[o.reg], sh))
                    elif o.type == cap.arm.ARM_OP_IMM:
                        ops.append(("i", o.imm & 0xFFFFFFFF))
                m = i.mnemonic
                base = m[:3]
                if len(ops) < 2:
                    break
                if base in SETTER:
                    s = (base, ops[0], ops[1])
                elif base in ("mov", "mvn"):
                    s = ("mov", ops[1], ("i", 0 if base == "mov" else 0xFFFFFFFF))
                elif base in ("lsl", "lsr", "asr", "ror"):
                    s = (base, ops[1], ops[2] if len(ops) > 2 else ("i", 0))
                elif len(ops) > 2:
                    s = ({"sub": "cmp", "add": "adds", "and": "tst", "eor": "teq", "rsb": "rsb", "orr": "orr", "bic": "bic"}.get(base, "alu"), ops[1], ops[2])
                break
            if s or c != 14:
                self.special[p] = (c, s)
        self.relative = any(g.word(p) & 0x0FFF0FF0 == 0x008F0000 for p in self.reach)     # add r, pc, r: an address calculated from the code's place
        self.ways = 2 * sum(1 for c, s in self.special.values() if c != 14)
