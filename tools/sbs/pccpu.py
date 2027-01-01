"""The PC's side: runs our i386 object of the same function on the same memory. Every call of a game function stops; it is
compared with the game's call (which function, its arguments, all it read) and then gets what the game's call wrote and
gave back."""
import re
import struct
import capstone
from unicorn import (UC_ARCH_X86, UC_ERR_FETCH_PROT, UC_ERR_FETCH_UNMAPPED, UC_ERR_READ_UNMAPPED, UC_ERR_WRITE_UNMAPPED, UC_HOOK_MEM_READ_UNMAPPED,
                     UC_HOOK_MEM_WRITE, UC_HOOK_MEM_WRITE_UNMAPPED, UC_MODE_32, UC_PROT_ALL, UC_PROT_EXEC, UC_PROT_READ, UC_PROT_WRITE, Uc, UcError)
from unicorn.x86_const import (UC_CPU_X86_NEHALEM, UC_X86_REG_CR4, UC_X86_REG_CS, UC_X86_REG_DS, UC_X86_REG_EAX, UC_X86_REG_EBP, UC_X86_REG_EBX,
                               UC_X86_REG_ECX, UC_X86_REG_EDI, UC_X86_REG_EDX, UC_X86_REG_EFLAGS, UC_X86_REG_EIP, UC_X86_REG_ES, UC_X86_REG_ESI,
                               UC_X86_REG_ESP, UC_X86_REG_FPCW, UC_X86_REG_FPSW, UC_X86_REG_FPTAG, UC_X86_REG_FS, UC_X86_REG_GDTR, UC_X86_REG_GS,
                               UC_X86_REG_MXCSR, UC_X86_REG_SS)
from .elf32 import Elf
from .engine import Engine, Regs
from .gamecpu import ALIAS, COPIES, COPIES_SIZE, GameCpu, RET, SP, STACK, STACK_SIZE, UNSET, valid
from .program import CLEAR, COPY, DATA, DATA_END, F2L, FILL, FILL_EABI, IDIV, IMAGE_END, L2F, LDIV, RO, TEXT, UDIV, UL2F, ULDIV
from .world import FRESH, FRESH_SIZE, HEAP, HEAP_SIZE, PAGE, TLS, fbits, flt

# our own memory is where made-up addresses and sums of them do not get to
CODE, CODE_SIZE = 0x6A000000, 0x00800000        # our objects' code and constants
OURD, OURD_SIZE = 0x6B000000, 0x00400000        # their data; the global offset table is its first part
GOT, GOT_SIZE = OURD, 0x40000
OSTACK, OSP = 0x6C000000, 0x6C030000            # our stack: elsewhere than the game's, so that addresses in it can be told apart
STUBS, SMASHED = 0x6D000000, 0x6D001000         # STUBS: float results; SMASHED: __stack_chk_fail stops here
FATAL, SYSTEM = SMASHED + 16, SMASHED + 32      # and here the port's own error message, and a system call of the 3DS, which it has not (native/runtime/intrinsics.c)
TRAPS, TRAPS_SIZE = 0x6D010000, 0x10000         # what helpers of the port call that is not here (the window, files): does nothing, gives 0
THREAD = 0x6D030000                             # the PC thread's own block: the stack guard at gs:20 (the game's thread block is another: TLS)
GP = [UC_X86_REG_EAX, UC_X86_REG_ECX, UC_X86_REG_EDX, UC_X86_REG_EBX, UC_X86_REG_ESI, UC_X86_REG_EDI, UC_X86_REG_EBP]
M = 0xFFFFFFFF
NOTHING = 0x0DEB0002                            # what is in eax after a call of ours that gives no result
# native versions with exact parameters, for ours to call: a call of one is a call of the game's function
EXACT = {"albw_anim_rotation": 0x0051E5F8, "albw_collision_sweep": 0x004A7620, "albw_collision_sweep_area": 0x004A9F98, "albw_kcl_walk": 0x004317D4}


def blank(a):
    """the number that stands at a in our stack until somebody writes there: each place has one of its own"""
    return 0x0DEA0000 | a - OSP + 0x4000 >> 2 & 0xFFFF


OFILL = struct.pack("<%dI" % (OSP - OSTACK >> 2), *map(blank, range(OSTACK, OSP, 4)))


class Missing(Exception):
    """the object needs something the checker does not have"""


def segment(base, access):
    lim = 0xFFFFF
    return struct.pack("<Q", lim & 0xFFFF | (base & 0xFFFFFF) << 16 | access << 40 | (lim >> 16) << 48 | 0xC << 52 | (base >> 24) << 56)


def arrived(g, v):
    """the register that held v when the function was called, one that nobody knows to be a parameter of it, or None"""
    n = v - UNSET
    return None if not g.unset(v) else "r%d" % n if 0 <= n < 4 else "s%d" % (n - 0x100) if 0x100 <= n < 0x110 else None


def beside(a, regs):
    """' (r1+20)' for an address that lies behind what one of these registers points to, {name: value}; '' when there is none"""
    near = [(a - v, l) for l, v in regs.items() if 0 <= a - v < 0x2000 and v >= 0x1000]
    return " (%s+%X)" % min(near)[::-1] if near else ""


def upper(g, o):
    """are the two the same byte or short, extended in different ways; or both not 0, ours 1"""
    return any((g ^ o) & k == 0 and g & ~k & M in (0, ~k & M) and o & ~k & M in (0, ~k & M) for k in (0xFF, 0xFFFF)) or o == 1 and g != 0


class PcCpu:
    LIMIT = 400000                              # instructions in one stretch (a frame of 10 KB is cleared byte by byte)
    # what the game's side has and ours has not: its stack (the address of a local that came by a way that is not followed) and the two copies of the code
    THEIRS = (STACK, STACK + STACK_SIZE), (ALIAS, ALIAS + RO - TEXT), (COPIES, COPIES + COPIES_SIZE)
    MANY, KNOWN = 4096, "a known end"           # differences of one run; why it stopped, see go_on
    site_args = staticmethod(lambda c, named=False: ["r0"])     # which registers the game's code sets for a call through a pointer (named: for another one)
    leaves = staticmethod(lambda a: None)       # what our definition without a result leaves in eax: 'call', a stack slot's number or None
    no_effect = staticmethod(lambda n, v: False)        # does the function called in call n do the same with these values, {'r1': v} (None: cannot be told)
    takes = staticmethod(lambda a, n, at: True) # does the game's function at a take s<n> from the call at `at`
    reads = staticmethod(lambda a, l: False)    # does the code of the game's function at a read register l as it gets it, for sure
    object_of = staticmethod(lambda a: None)    # (our object of the function at the game's address a, the names it has there) or None
    touches = staticmethod(lambda a, i: ())     # the distances of the bytes that the function at a may read of what it gets in r<i>
    excuse = staticmethod(lambda why: None)     # (why this difference is known to be none, whether nothing counts that comes after it, its text) or None
    publishes = staticmethod(lambda a, i: True) # does our definition of the function at a say itself what number i of albw_s012_get() is behind it
    hands_back = staticmethod(lambda c, i: False)       # does this call give back what it gets in s<i> as it is, and somebody reads it there
    outgoing = staticmethod(lambda at: (0, 0))  # how many bytes at the end of the frame of the code at `at` are arguments, up to how many may be

    def __init__(self, g, hk, sigs, helpers=None, alias=None, lib=None):
        """sigs: {EU address: signature of our definition}; helpers: an object with the C library's functions;
        alias: {name: func_X}; lib: {name: object} of the port's own functions"""
        self.g, self.sigs, self.alias, self.lib, self.extra, self.depth = g, sigs, alias or {}, lib or {}, {}, 0
        uc = self.uc = Uc(UC_ARCH_X86, UC_MODE_32)
        uc.ctl_set_cpu_model(UC_CPU_X86_NEHALEM)
        uc.mem_map(TEXT, DATA - TEXT, UC_PROT_READ)
        uc.mem_write(TEXT, g.code[:DATA - TEXT])
        uc.mem_map(CODE, CODE_SIZE, UC_PROT_READ | UC_PROT_EXEC)
        for a, n in ((DATA, IMAGE_END - DATA), (HEAP, HEAP_SIZE), (FRESH, FRESH_SIZE), (OSTACK, STACK_SIZE), (TLS, PAGE), (OURD, OURD_SIZE)):
            uc.mem_map(a, n, UC_PROT_READ | UC_PROT_WRITE)
        uc.mem_map(RET, PAGE, UC_PROT_READ)
        uc.mem_map(STUBS, PAGE, UC_PROT_ALL)
        uc.mem_map(SMASHED, PAGE, UC_PROT_READ)
        uc.mem_map(TRAPS, TRAPS_SIZE, UC_PROT_READ)
        self.traps, self.names = {}, {}                                        # {name: address}, {address: name}
        self.exact = {}                                                        # {such an address: (the game's function, name)} for those in EXACT
        uc.mem_map(THREAD, PAGE, UC_PROT_READ | UC_PROT_WRITE)
        # flat segments, gs = the thread's block
        uc.mem_write(STUBS + 0x800, bytes(8) + segment(THREAD, 0x93) + segment(0, 0x9B) + segment(0, 0x93))
        uc.reg_write(UC_X86_REG_GDTR, (0, STUBS + 0x800, 0x7FF, 0))
        uc.reg_write(UC_X86_REG_CS, 16)
        for r in (UC_X86_REG_SS, UC_X86_REG_DS, UC_X86_REG_ES, UC_X86_REG_FS):
            uc.reg_write(r, 24)
        uc.reg_write(UC_X86_REG_GS, 8)
        uc.reg_write(UC_X86_REG_CR4, uc.reg_read(UC_X86_REG_CR4) | 0x600)
        # STUBS+0: fld dword [+0x100]; ret   +0x10: fld qword; ret   +0x20: fstp qword [+0x110]; jmp RET   +0x30: fstp dword; jmp RET
        s = STUBS
        for at, op, to in ((0, 0x05D9, 0x100), (0x10, 0x05DD, 0x100), (0x20, 0x1DDD, 0x110), (0x30, 0x1DD9, 0x110)):
            uc.mem_write(s + at, struct.pack("<HI", op, s + to) + (b"\xC3" if to == 0x100 else b"\xE9" + struct.pack("<i", RET - (s + at + 11))))
        e = self.e = Engine(uc, hk, entries=1 << 21)                          # (each of the game's list, byte by byte: more than the same work can need, see run)
        for a, b in ((0, TEXT - 1), (DATA, CODE - 1), (STUBS + 0x200, STUBS + 0x20B), (0x6E000000, M)):
            e.hook(UC_HOOK_MEM_WRITE, "hk_write", a, b)
        e.hook(UC_HOOK_MEM_READ_UNMAPPED | UC_HOOK_MEM_WRITE_UNMAPPED, "hk_unmapped", 1, 0)
        self.first = Regs(uc, GP + [UC_X86_REG_ESP, UC_X86_REG_EFLAGS, UC_X86_REG_MXCSR, UC_X86_REG_FPCW, UC_X86_REG_FPSW, UC_X86_REG_FPTAG])
        self.after = Regs(uc, [UC_X86_REG_EAX, UC_X86_REG_EDX, UC_X86_REG_ECX, UC_X86_REG_ESP])
        self.ends = Regs(uc, [UC_X86_REG_EIP, UC_X86_REG_ESP])
        self.md = capstone.Cs(capstone.CS_ARCH_X86, capstone.CS_MODE_32)
        self.md.detail = True
        self.lazy, self.touched, self.dirty, self.floats, self.refs, self.own, self.direct = [], set(), set(), {}, set(), {}, set()
        self.chunks, self.stay, self.instead, self.own_writes = [], set(), (), None
        self.syms = {"__stack_chk_fail": SMASHED, "runtime_fatal": FATAL, "abort": FATAL, "software_interrupt": SYSTEM, "_GLOBAL_OFFSET_TABLE_": GOT}
        self.code, self.data, self.gotn, self.got, self.starts = CODE, GOT + GOT_SIZE, 0x10, {}, []
        if helpers:
            self.syms.update(self.load(helpers))
        self.base = (self.code, self.data, self.gotn, len(self.starts))

    def forget(self):
        """frees the loaded objects (all but the helpers), and wipes them"""
        had = min(self.code, CODE + CODE_SIZE), min(self.data, OURD + OURD_SIZE), GOT + self.gotn
        self.code, self.data, self.gotn, n = self.base
        for a, b in zip((self.code, self.data, GOT + self.gotn), had):
            self.uc.mem_write(a, bytes(b - a))
        del self.starts[n:]
        self.got = {k: v for k, v in self.got.items() if v < GOT + self.gotn}
        self.floats, self.extra, self.own = {}, {}, {}
        self.uc.ctl_flush_tb()

    # ---------------------------------------------------------------- objects
    def resolve(self, name):
        name = name.split("@")[0]                                              # (fmodf@GLIBC_2.0)
        for d in (self.syms, self.extra):
            if name in d:
                return d[name]
        name = self.alias.get(name, name)
        if name in EXACT and self.g.addr(EXACT[name]):
            at = self.trap(name)
            self.exact[at] = self.g.addr(EXACT[name]), name
            return at
        m = re.fullmatch(r"func_([0-9A-Fa-f]{8})(__bool|__impl|__decomp)?", name)
        if m:
            n = int(m[1], 16)
            a = self.g.addr(n)
            if a is None:
                if RO <= n < IMAGE_END:
                    return n
                raise Missing(name)
            return a
        m = re.search(r"_?([0-9A-Fa-f]{8})$", name)
        if m and not name.startswith("_Z") and int(m[1], 16) < IMAGE_END:
            return int(m[1], 16)
        obj, why = self.lib.get(name), name
        if obj and self.depth < 4:                                             # a helper of the port: its object comes along
            refs = self.refs
            self.depth += 1
            try:
                self.load(obj)
                self.far, self.along = self.far | self.refs, self.along | self.mine
            except Missing as e:
                self.extra.pop(name, None)
                why = "%s (for %s)" % (e, name)
            finally:
                self.depth -= 1
                self.refs = refs
            if name in self.extra:
                return self.extra[name]
        if self.depth == 0:
            raise Missing(why)
        return self.trap(name)

    def trap(self, name):
        """an address that stops the program, for a function that is not there"""
        if name not in self.traps:
            if 16 * len(self.traps) >= TRAPS_SIZE:
                raise Missing("room")
            self.traps[name] = TRAPS + 16 * len(self.traps)
            self.names[self.traps[name]] = name
        return self.traps[name]

    def load(self, path):
        """places an object's sections; -> {symbol: address}. Game functions and data are at their addresses in the game."""
        e = Elf(path)
        if not self.depth:
            self.far, self.along = set(), set()                                # what the objects that come along call, and the functions in them
        if e.machine != 3:
            raise Missing("no i386 object")
        at, local, uc = {}, set(), self.uc
        for i, x in enumerate(e.sec):
            if x[2] & 2 and x[5] and x[1] in (1, 8) and not e.names[i].startswith((".eh_frame", ".init_array", ".note")):
                a = max(x[8], 4)
                if x[2] & 0x400:
                    local.add(i)
                if x[2] & 1:
                    self.data = (self.data + a - 1) & -a
                    at[i], self.data = self.data, self.data + x[5]
                    if self.data > OURD + OURD_SIZE:
                        raise Missing("room")
                else:
                    self.code = (self.code + a - 1) & -a
                    at[i], self.code = self.code, self.code + x[5]
                    if self.code > CODE + CODE_SIZE - 0x1000:
                        raise Missing("room")
        out = {y[0]: at[y[5]] + y[1] for y in e.syms if y[5] in at and y[0]}
        if self.depth:                                                         # (known before the rest is resolved: helpers can need each other)
            for k, v in out.items():
                if not k.startswith("func_"):
                    self.extra.setdefault(k, v)
        und = [self.alias.get(y[0], y[0]) for y in e.syms if y[5] == 0]
        und = ["func_%08X" % EXACT[n] if n in EXACT else n for n in und]
        und = [self.g.addr(int(n[5:13], 16)) or 0 for n in und if re.match(r"func_[0-9A-F]{8}", n)]
        mine = {self.g.addr(int(y[0][5:], 16)) or 0 for y in e.syms if y[4] and y[5] and re.fullmatch(r"func_[0-9A-F]{8}", y[0])}
        outside = {b for a in und for b in (a, self.g.canon(a))}
        refs = outside | {b for a in mine for b in (a, self.g.canon(a))}
        for i, a in at.items():
            d = bytearray(e.data(i))
            for off, k, si in e.rels(i):
                y = e.syms[si]
                if y[5] in at and not (y[4] and re.fullmatch(r"func_[0-9A-F]{8}", y[0]) and self.g.addr(int(y[0][5:], 16))):
                    v = at[y[5]] + y[1]
                elif y[5] in at:                                               # a game function that calls itself: a call like any other
                    v = self.resolve(y[0])
                elif y[5] == 0:
                    v = out[y[0]] if y[0] in out else self.resolve(y[0])
                elif y[5] == 0xFFF1:
                    v = y[1]
                else:
                    raise Missing("section " + e.names[y[5]] if y[5] < len(e.names) else y[0])
                w, p = struct.unpack_from("<I", d, off)[0], a + off
                if y[5] in local:                                              # thread-local: gs:0x800 and on
                    if k not in (17, 32) or y[1] >= 0x700 or self.depth == 0:
                        raise Missing("thread-local data")
                    w += 0x800 + y[1]
                elif k == 1:                                                     # R_386_32
                    w += v
                elif k in (2, 4):                                              # PC32, PLT32
                    w += v - p
                elif k == 9:                                                   # GOTOFF
                    w += v - GOT
                elif k == 10:                                                  # GOTPC
                    w += GOT - p
                elif k in (3, 43):                                             # GOT32, GOT32X (without a base register: the slot's address)
                    slot = self.slot(v)
                    w += slot if k == 43 and off >= 1 and d[off - 1] & 0xC7 == 5 else slot - GOT
                else:
                    raise Missing("relocation %d" % k)
                struct.pack_into("<I", d, off, w & M)
            uc.mem_write(a, bytes(d))
            if OURD <= a:
                self.starts.append((a, bytes(d)))
        self.refs, self.mine, self.outside = refs, mine, outside
        return out

    def slot(self, v):
        if v not in self.got:
            if self.gotn >= GOT_SIZE:
                raise Missing("room")
            self.got[v] = GOT + self.gotn
            self.gotn += 4
            self.uc.mem_write(self.got[v], struct.pack("<I", v))
        return self.got[v]

    # ---------------------------------------------------------------- memory (as on the game's side)
    own_stack = OSTACK, OSP
    seed = GameCpu.seed
    fetch, more = GameCpu.fetch, GameCpu.more

    def restore(self):
        """puts the memory back as the world has it, and our own variables as they start"""
        if self.own_writes:
            self.watch(False)
        for a, d in self.starts:
            self.uc.mem_write(a, d)
        GameCpu.restore(self)

    patch = GameCpu.patch

    def u32(self, a):
        return struct.unpack("<I", self.uc.mem_read(a, 4))[0]

    def wants_float(self, at):
        """does the code after a call take a float result: does it use more x87 registers than it has loaded itself"""
        if at not in self.floats:
            got, p, own = None, at, 0
            for _ in range(4):
                for i in self.md.disasm(bytes(self.uc.mem_read(p, 160)), p):
                    m = i.mnemonic
                    if m[0] == "f" and m not in ("fldcw", "fnstcw", "fstcw", "fnstsw", "fstsw", "fnclex", "fninit"):
                        q = re.search(r"st\((\d)\)", i.op_str)
                        load, pops = m.startswith(("fld", "fild")), 2 if m.endswith("pp") else int(m[-1] == "p" or m.endswith(("pi", "ip")))
                        store = m in ("fstp", "fistp", "fisttp")
                        if own < (0 if load and not q else 1 if store else int(q[1]) + 1 if q else 1 + (pops > 0 or m == "fxch")):
                            got = True
                        own += 1 if load else -pops
                    elif m == "ret":
                        got = self.gives in "fd" and not own                   # it is our function's own result
                    elif m == "jmp" and i.op_str.startswith("0x") and CODE <= int(i.op_str, 16) < CODE + CODE_SIZE - 160:
                        p = int(i.op_str, 16)
                        break
                    elif m in ("call", "jmp"):
                        got = False
                    if got is not None:
                        break
                else:
                    got = False
                if got is not None:
                    break
            self.floats[at] = bool(got)
        return self.floats[at]

    # ---------------------------------------------------------------- comparing values
    def place(self, g, now=()):
        """our address of an address in the game's stack, or None. What this call names comes first, its arguments (now) and what it has read so
        far: the game's locals can overlap, ours do not"""
        near = [a for a in self.pairs if a <= g and g - a < 0x1000 and (a >= SP) == (g >= SP)]     # (from SP on: the function's parameters)
        best = max([a for a in near if a in now or self.when[a] == self.turn] or near, default=None)
        return None if best is None else self.pairs[best] + g - best

    def spots(self, a, which, now=()):
        """our addresses of the bytes (the bits of `which`) of the word at a in the game's stack, None for one that has none"""
        some = [i for i in range(4) if which >> i & 1]
        if a in self.odd:                                                      # (a local begins inside this word)
            return [self.place(a + i, now) if i in some else None for i in range(4)]
        b = self.place(a + some[0], now)
        return [b + i - some[0] if b is not None and i in some else None for i in range(4)]

    def same(self, g, o, width=0, at=0):
        """None: different; else '' or why it does not count. at: where the game has g: (address in memory, how many accesses there had been), or the marks of
        the register: 1 a float that the game's function has calculated itself, 2 it has come out of a float register; and 4: this is one"""
        if width:
            return "" if (g ^ o) & (1 << 8 * width) - 1 == 0 else None
        if g == o:
            return ""
        if self.g.unset(g) or g == RET or g >> 24 == 0x0B and g & 0xFFFFFF == o and g not in self.g.alike:     # (three bytes of it set; RET: where the function returns to)
            return "unset"
        if STACK <= g < STACK + STACK_SIZE:
            other, when = self.whose.get(o, (g, 0))                            # (the latest: a place serves several locals in turn, but in one call one
            if not OSTACK <= o < OSTACK + STACK_SIZE or self.when.get(g) == self.turn and self.pairs[g] != o or when == self.turn and other != g:
                return None                                                    # local is not two, nor two one)
            self.pairs[g], self.when[g], self.whose[o] = o, self.turn, (g, self.turn)
            if g & 3:
                self.odd.add(g & ~3)
            return "stack"
        if OURD + GOT_SIZE <= o < OURD + OURD_SIZE or CODE <= o < CODE + CODE_SIZE:
            if TEXT <= g < DATA_END and self.text(g) == self.text(o):
                return "text"
            return None
        marks = self.game.e.marks_at(*at) if isinstance(at, tuple) else at
        if self.tiny and marks & 4 and 0 < g & 0x7FFFFFFF < 0x800000 and not o & 0x7FFFFFFF:
            return "tiny"                                                      # (an instruction that only picks one of two makes it 0 as well)
        if not marks & 1:                                                      # Only a float that the game's function has calculated itself can be another
            return None                                                        # because of how it was calculated; a whole number or one only moved cannot
        x, y = flt(g), flt(o)
        if x != x:                                                             # the game's own result is not a number: no real input
            return "nan" if y != y or g & 0x7FFFFFFF == 0x7FC00000 else None
        if (g | o) & 0x7FFFFFFF < 0x800000:                                    # 0.0 and -0.0, or a tiny number that the 3DS makes 0
            return "tiny" if (g | o) & 0x7FFFFFFF else "zero"
        if 1e-20 < abs(x) < 1e30 and 1e-20 < abs(y) < 1e30 and abs(x - y) <= 1e-6 * abs(x):
            return "round"
        return "round" if abs(g - o) <= 16 and g & 0x7FFFFFFF < 0x7F000000 else None           # (very small or large ones)

    def alike(self, game, g, o, width=0, at=0):
        """the same for the game's value g, which may be the address of code as the emulator has it"""
        s = self.same(g, o, width, at)
        return self.same(game.real(g, o), o, width) if s is None and g >= ALIAS else s

    def text(self, a):
        """a string constant"""
        try:
            b = bytes(self.uc.mem_read(a, 96))
        except UcError:
            return None
        return b[:b.index(0)] if 0 in b else b

    # ---------------------------------------------------------------- the compiler's helpers
    def helper(self, kind, esp):
        uc = self.uc
        a = struct.unpack("<4I", uc.mem_read(esp + 4, 16))
        eax, edx = a[0], 0
        signed = lambda v, n: (v ^ 1 << n - 1) - (1 << n - 1)
        try:
            if kind in (COPY, CLEAR, FILL_EABI, FILL):
                n, c = (a[1], 0) if kind == CLEAR else (a[1], a[2]) if kind == FILL_EABI else (a[2], a[1])
                places = a[:1 + (kind == COPY)]
                if n > 0x100000 or n and not all(self.reach(p, n) for p in places):
                    if not any(STACK <= p < STACK + STACK_SIZE for p in places):              # (a local of the game's: the address came by a way that is not followed)
                        self.stuck = "ours moves %X bytes%s to %08X" % (n, " from %08X" % c if kind == COPY else "", a[0])
                    return False
                if n:
                    self.put(a[0], bytes(uc.mem_read(c, n)) if kind == COPY else bytes([c & 255]) * n)
            elif kind in (IDIV, UDIV, LDIV, ULDIV):
                bits = 32 if kind in (IDIV, UDIV) else 64
                p, q = (a[0], a[1]) if bits == 32 else (a[0] | a[1] << 32, a[2] | a[3] << 32)
                if kind in (IDIV, LDIV):
                    p, q = signed(p, bits), signed(q, bits)
                d = abs(p) // abs(q) * (1 if (p < 0) == (q < 0) else -1) if q else 0             # (0 for a division by 0, the rest is p: native/core/crt_aeabi.c, as in the game)
                eax, edx = (d & M, p - d * q & M) if bits == 32 else (d & M, d >> 32 & M)
            elif kind == F2L:
                f = flt(a[0])
                f = 0 if f != f else int(max(-1 << 63, min(f, (1 << 63) - 1)))  # (the biggest or smallest one when it has no room, as native/core/crt_aeabi.c)
                eax, edx = f & M, f >> 32 & M
            else:
                x = a[0] | a[1] << 32
                eax = fbits(float(signed(x, 64) if kind == L2F else x))
        except UcError:
            return False
        ret = self.u32(esp)
        self.after.write([eax, edx, 0x0DEB0001, esp + 4])
        self.pc = ret
        if kind in (L2F, UL2F) and self.wants_float(ret):
            self.push(eax, esp)
        return True

    def reach(self, a, n):
        """is there memory for n bytes at a (makes the made-up pages past an object, as `more`)"""
        for p in range(a & ~0xFFF, a + n, PAGE):
            try:
                self.uc.mem_read(p, 1)
            except UcError:
                if not self.more(p, 1):
                    return False
        return True

    def push(self, bits, esp, dbl=False):
        """continues through a stub that leaves a float result in st(0)"""
        self.uc.mem_write(STUBS + 0x100, struct.pack("<Q" if dbl else "<I", bits))
        self.uc.reg_write(UC_X86_REG_ESP, esp)
        self.pc = STUBS + 0x10 if dbl else STUBS

    def put(self, a, data):
        self.uc.mem_write(a, data)
        self.kept.update(range(a, a + len(data)) if self.before is not None else ())
        if not OSTACK <= a < OSTACK + STACK_SIZE:
            self.given.append((a, data, self.e.z.n))
            self.touched.update(range(a & ~0xFFF, a + len(data), PAGE))
            self.dirty.update(range(a & ~3, a + len(data), 4))

    def store(self, a, data):
        """what a call of the game wrote"""
        if self.before is not None and self.reach(a, len(data)):
            self.before.append((a, bytes(self.uc.mem_read(a, len(data)))))
        if not OSTACK <= a < OSTACK + STACK_SIZE:
            self.touched.add(a & ~0xFFF)
            self.given.append((a, data, self.e.z.n))
        try:
            self.uc.mem_write(a, data)
        except UcError:
            if self.more(a, len(data)):
                self.uc.mem_write(a, data)

    def take_back(self):
        """undoes what the last call wrote, one that ours made in place of another (see run), but not where ours has written since"""
        if self.before:
            log, i, j = self.stood
            later = self.kept.union(*(range(a, a + z) for w, a, z, _ in self.e.log(log)))
            for a, data in reversed(self.before):
                for k, v in enumerate(data):
                    if a + k not in later:
                        self.uc.mem_write(a + k, bytes([v]))
            del self.given[i:j]
        self.before = None
        self.steps.pop()

    def behind(self, n):
        """the last call that both have made, for an end whose text says nothing else about where it is"""
        c = self.calls[n - 1] if n else None
        return ", behind call %d %s (EU %X)" % (n - 1, self.g.name(c.target) if c.known else "%08X" % c.target, c.at) if c else ""

    def watch(self, on):
        """from now on (or no more): its own stack goes into the log of what ours writes as well"""
        if self.own_writes:
            self.e.unhook(self.own_writes)
        self.own_writes = self.e.hook(UC_HOOK_MEM_WRITE, "hk_write", OSTACK, OSTACK + STACK_SIZE - 1) if on else None
        self.kept = set()

    # ---------------------------------------------------------------- running
    def run(self, *what):
        """Our function on the inputs of the game's run. -> (why it stopped, calls that matched); self.why: differences, self.soft: what did not count"""
        status, n = self.follow(*what)
        if self.past:                                                          # (nothing counts that ours has done since)
            self.stuck, status = "", self.KNOWN
            self.why.clear()
        return status, n

    def follow(self, entry, sig, game, run, inputs, tiny=False, without=False):
        """tiny: tiny numbers count as 0, as on the 3DS; without: a call of the game's for which ours makes the next one is missing, not late"""
        uc, e = self.uc, self.e
        z = e.z
        regs, floats, stack = inputs
        P, self.gives = run.patches, sig["ret"]
        self.game, self.whose, self.run_ = game, {}, run
        self.touched, self.pairs, self.odd, self.when, self.turn, self.turned, self.mapped, self.tiny = set(), {}, set(), {}, 0, {}, set(self.lazy), tiny
        self.given, self.ghosts, self.before, self.over = [], [], None, False  # [(address, bytes, how many accesses of ours there had been)] that calls have written;
        self.stood, self.kept, self.dropped = (0, 0, 0), set(), []             # see ghost, take_back, go_on; calls that ours is taken to have left out
        self.steps = []                                                        # [(a call that both have made, how many accesses of ours there had been, how many of `given` before it, after it)]
        self.past = self.done = False                                          # ours has made a call more than the game, for a known reason after which nothing counts; it has come to its end
        self.smashed, self.here = 0, False                                     # when a call has written over things of its caller that it knows nothing of; is ours at call n now
        self.why, self.soft, self.notes, self.gdirty, self.glog, self.stuck, self.passed = [], set(), [], None, None, "", []
        val = {}
        for i in range(4):
            val["r%d" % i] = P.get(("r", i), regs[i])
        for i in range(16):
            val["s%d" % i], val["k%d" % i] = P.get(("s", i), floats[i]), P.get(("k", i), stack[i])
        args = [0] * (sig["slots"] // 4)
        if sig["sret"]:
            args[0] = val["r0"]
        for p in sig["p"]:
            for i, l in enumerate(p[6]):
                v = val.get(l, 0)
                if p[2]:
                    v &= (1 << 8 * p[2]) - 1
                args[p[5] // 4 + i] = v
        esp = OSP - 4
        uc.mem_write(OSTACK, OFILL)
        uc.mem_write(THREAD, (bytes(20) + b"\0guard").ljust(0x40, b"\0") + struct.pack("<I", game.world.tls) + bytes(PAGE - 0x44))              # (+0x40: see clib.c)
        uc.mem_write(STUBS + 0x100, bytes(0x18))
        uc.mem_write(STUBS + 0x200, struct.pack("<3I", NOTHING, NOTHING, NOTHING))              # (albw_s012_get() before any call)
        ret = {"f": STUBS + 0x30, "d": STUBS + 0x20}.get(sig["ret"], RET)
        self.got_n = len(args)
        uc.mem_write(esp, struct.pack("<%dI" % (len(args) + 17), ret, *args, *[self.blank(OSP + 4 * i) for i in range(len(args), len(args) + 16)]).ljust(PAGE, b"\0"))
        e.begin()
        for k, v in P.items():
            if k[0] == "m":
                self.patch(k[1], k[2], v)
        self.dirty, noted = set(), 0
        self.first.write([0x0DED0000 | i for i in range(len(GP))] + [esp, 2, 0x9FC0 if tiny else 0x9F80, 0x37F, 0, 0xFFFF])
        self.pc, n, stops, stood = entry, 0, 0, None
        calls = self.calls = list(run.calls)                                   # (in the order in which ours makes them)
        # Every limit lies beyond what a function that does the same can need: run.most is how many instructions the game's own code may have run, and functions whose
        # code ours has inside are one stretch here. So an end that ours comes to by itself says something (`stuck`), if the game's run got further
        limit, room = min(max(self.LIMIT, run.most // 3 * 20), 20 * self.LIMIT), min(max(600, run.most), 60000)
        while True:
            st = e.start(self.pc, limit)
            for _, a, size, _ in e.log(noted):
                self.dirty.update(range(a & ~3, a + size, 4))
            noted = z.n
            if st == 0:
                self.stuck = "ours does not come to an end"
                return "too long", n
            at, esp = self.ends.read()
            self.here = False
            if st in (UC_ERR_READ_UNMAPPED, UC_ERR_WRITE_UNMAPPED):
                if not self.more(z.fault_addr, z.fault_size) and not (n >= len(calls) and run.status != "ok" and self.ghost(z.fault_addr, z.fault_size)):
                    if not any(a <= z.fault_addr < b for a, b in self.THEIRS):
                        self.stuck = "ours uses %08X, where nothing is" % z.fault_addr
                    return "wild pointers", n
                self.pc = at
                continue
            if st not in (UC_ERR_FETCH_PROT, UC_ERR_FETCH_UNMAPPED):
                self.stuck = "ours stops with error %d" % st
                return "stopped: error %d at our %X" % (st, at), n
            if at == RET and not z.full:
                while n < len(calls) and self.g.empty(calls[n].target):
                    n += 1
                self.done = True
                return "ok", n
            stops += 1
            if stops > room or z.full:
                self.stuck = "ours does not come to an end"
                return "too many stops", n
            if at in (FATAL, SYSTEM):
                self.stuck = "ours stops on purpose" + self.behind(n) if at == FATAL else "ours comes to the system call %X, which stops the port" % self.u32(esp + 4)
                return "the port stops on purpose", n
            if at == SMASHED:
                self.why.append(("stack", n, "ours writes past a local" + self.behind(n)))
                return "ok", n
            at, exact = self.exact.get(at, (at, None))
            if at in self.names:
                self.notes.append(("left out", self.names[at]))
                self.after.write([0, 0, NOTHING, esp + 4])
                self.pc = self.u32(esp)
                if self.wants_float(self.pc):
                    self.push(0, esp)
                continue
            to = self.g.canon(at)
            k = self.g.helper.get(to)
            if k is not None:
                if not self.helper(k, esp):
                    return "the helper " + self.g.name(to), n
                continue
            want = (to if TEXT <= at < RO else at) & ~1
            while n < len(calls) and calls[n].target & ~1 != want and self.g.empty(calls[n].target):
                n += 1                                                         # (the game's linker has left out most calls of empty functions)
            if self.g.empty(want) and (n >= len(calls) or calls[n].target & ~1 != want):
                self.after.write([self.u32(esp + 4) if want in self.g.this else NOTHING, NOTHING, NOTHING, esp + 4])
                self.pc = self.u32(esp)
                continue
            if (n >= len(calls) or calls[n].target & ~1 != want) and want not in self.direct:
                own = self.written_in(want)
                if own:                                                        # the game's code has it inside: ours runs as well
                    self.pc = own
                    continue
            if stood is not None and calls[stood].target & ~1 == want and (n >= len(calls) or calls[n].target & ~1 != want):
                n = stood                                                      # (what ours called for a known reason came before this one, not in its place)
                self.take_back()
            stood = None
            if n >= len(calls):
                if run.status != "ok":
                    return "as far as the game's run", n
                if not self.past:
                    self.why.append(("extra call", n, "ours makes one more call: %s%s" % (self.g.name(at), self.hands_over(exact or want, esp))))
                    if not self.go_on(len(self.why) - 1):
                        if not self.over:
                            return "ours makes one more call", n               # (what that does nobody knows: here it ends)
                        self.past = True                                       # (the game does not have such an input. But what it had written before it ended has to come)
                self.after.write([0, 0, NOTHING, esp + 4 + 4 * bool((self.sigs.get(want) or {"sret": False})["sret"])])            # a known one is taken for one that does nothing
                self.pc = self.u32(esp)
                if self.wants_float(self.pc):
                    self.push(0, esp)
                continue
            c, other = calls[n], False
            if c.target & ~1 != want and n + 1 < len(calls) and calls[n + 1].target & ~1 == want and c.at < calls[n + 1].at:
                self.why.append(("order", n, "calls %d and %d the other way round: the game calls %s (EU %X), then %s (EU %X)" % (
                    n, n + 1, self.g.name(c.target), c.at, self.g.name(calls[n + 1].target), calls[n + 1].at)))
                calls[n:n + 2] = [calls[n + 1]] + [c] * (not without)
                self.dropped += [c] * without
                c = calls[n]
                if not self.go_on(len(self.why) - 1) and self.over:
                    return self.KNOWN, n
            if c.target & ~1 != want:
                self.why.append(("other call", n, "call %d (EU %X): game %s, ours %s" % (n, c.at, self.g.name(c.target), self.g.name(at))))
                if not self.go_on(len(self.why) - 1):
                    return self.KNOWN if self.over else "ok", n
                # a known one: ours has left out this call, or calls something in its place, or before it (that shows at its next call)
                left_out = next((i for i in range(n + 1, len(calls)) if not self.g.empty(calls[i].target)), None)
                if left_out is not None and calls[left_out].target & ~1 == want:
                    self.missed(game, c)
                    n = left_out
                    c = calls[n]
                else:
                    other, stood = True, n
            self.here = not other
            if other or self.own_writes:
                self.watch(other)
            ok = self.call(game, run, c, n, esp, exact, (self.sigs.get(want) or {"sret": False}) if other else None)
            if ok is None:
                return "too much memory used by one call", n
            if not ok:
                return self.KNOWN if self.over else "ok", n
            n += 1

    def hands_over(self, a, esp):
        """what our call of the function a hands over, for the report: ' (r0 = 11000110, s0 = 3F800000)'"""
        slots = struct.unpack("<24I", self.uc.mem_read(esp + 4, 96))
        some = ["%s = %08X" % (l, slots[p[5] // 4 + j]) for p in (self.sigs.get(a) or {"p": ()})["p"] for j, l in enumerate(p[6]) if p[5] // 4 + j < 24]
        return " (%s)" % ", ".join(some) if some else ""

    def written_in(self, a):
        """where our own object of the function at the game's address a is, for one that the game's code never calls; None: there is none"""
        if a not in self.own:
            (path, names), refs = self.object_of(a) or ("", ()), self.refs
            self.own[a] = None
            if path:
                try:
                    syms = self.load(path)
                    self.own[a] = next((syms[n] for n in names if n in syms), None)
                except (OSError, ValueError, Missing):
                    pass
                self.refs = refs
        return self.own[a]

    def place_of(self, run, n):
        """the number, among the game's calls, of the one that ours makes as number n"""
        return n if n < len(run.calls) and run.calls[n] is self.calls[n] else next(i for i, c in enumerate(run.calls) if c is self.calls[n])

    def stack_args(self, game, run, n):
        """The words at the end of the game's stack that call n, through a pointer, gets: written since the call before it, where the function has no
        locals (`outgoing`); where a local may share the place, only what nothing read in this run after the call. -> those words, and how many of them are no locals for sure"""
        c = self.calls[n]
        if c.known and not (self.sigs.get(c.target) or {}).get("va"):          # (after two that were made the other way round)
            return [], 0
        n = self.place_of(run, n)
        sp, (sure, end), later = run.calls[n].sp, self.outgoing(run.calls[n].at), None
        if self.glog is None:
            self.glog = game.e.log()
        put, i, j = {}, run.calls[n - 1].log1 if n else 0, run.calls[n].log0
        for (w, a, z, v), at in zip(self.glog[i:j], game.e.places(i, j)):
            if w and z >= 4 and sp <= a < sp + 32 and not game.pushes(at):
                for i in range(0, z, 4):
                    put[a + i] = v >> 8 * i & M
        out = []
        while 4 * len(out) < min(end, 24) and sp + 4 * len(out) in put:
            a = sp + 4 * len(out)
            v = put[a]
            if self.g.unset(v) or v == RET or a in out or RO <= v < IMAGE_END and v & 3 == 0 and self.g.table(v):    # (one of them points here;
                break                                                          # an object with a table of functions is not passed by value)
            if a >= sp + sure:
                if later is None:
                    later, seen = set(run.calls[n].r), set()
                    for w, b, z, _ in self.glog[run.calls[n].log1:]:
                        if sp <= b < sp + 32 and b & ~3 not in seen:
                            seen.add(b & ~3)
                            if not w:
                                later.add(b & ~3)
                if run.status != "ok" or a in later or RO <= v < IMAGE_END:    # (a table's address: an object)
                    break
            out.append(v)
        return out, min(len(out), sure // 4)

    def might_read(self, game, c, reads, now):
        """[(address of a word, its value, 1, which of its bytes)] that the called function may read of the function's locals whose addresses it got, though
        it did not this time: a field that ours lost does not show by chance only"""
        got, out = {a: which for a, _, _, which in reads}, []
        frame = None
        sets = () if c.known else self.site_args(c)
        for i, g in enumerate(c.r):
            if not c.sp <= g < SP or (g not in now if c.known else "r%d" % i not in sets):
                continue
            if c.known:
                may = self.touches(c.target, i)
            else:                                                              # nobody knows: what the function has put there since its last call
                val, known = frame = game.e.frame(c.log0, c.sp, SP)
                m = self.turn - 2
                last = game.e.log(self.run_.calls[m].log1 if m >= 0 else 0, c.log0)
                fresh = {a + k for w, a, z, _ in last if w and g <= a < g + 64 for k in range(z)}
                may = []
                for k in range(min(64, SP - g)):
                    if not known[g + k - c.sp]:
                        break
                    if g + k in fresh:
                        may.append(k)
            if may and frame is None:
                val, known = frame = game.e.frame(c.log0, c.sp, SP)
            words = {}
            for a in (g + k for k in may):
                if c.sp <= a < SP and known[a - c.sp] and not got.get(a & ~3, 0) >> (a & 3) & 1:
                    words[a & ~3] = words.get(a & ~3, 0) | 1 << (a & 3)
            for a, which in sorted(words.items()):
                got[a] = got.get(a, 0) | which
                if a >= c.sp:
                    out.append((a, int.from_bytes(val[a - c.sp:a - c.sp + 4], "little"), 1, which))
        return out

    def blank(self, a):
        """the number that stands at a in our stack until somebody writes there: another one for each place. Behind the arguments of the function (got_n) they begin anew"""
        return 0x0DEC0000 | (a - OSP >> 2) - self.got_n & 0xFFFF if a >= OSP else blank(a)

    def loose(self, game, run, c, n, slots, where, regs, first, mine):
        """compares arguments of which only the game's registers are known that its code sets for this call, and what it puts on the stack: they have
        to be among ours, in the same order, from the slot `first` on, the one of the register's number first. mine: the slots that are arguments"""
        at, core, r0 = {"r": first, "s": first}, sum(l[0] == "r" for l in regs), int(regs[0][1:]) if first and regs else 0
        last = min(self.last, 12)
        for l in regs:
            g, at_ = (c.r[int(l[1:])], c.marks[int(l[1:])]) if l[0] == "r" else (c.s[int(l[1:])], 6 | c.marks[4 + int(l[1:])])
            own = first + int(l[1:]) - r0 if l[0] == "r" else 0
            for j in ([own] if at["r"] <= own < last else []) + list(range(at[l[0]], last)):
                if self.alike(game, g, slots[j], 0, at_) is not None:
                    mine.add(j)
                    at[l[0]] = j + 1
                    break
            else:
                j = next((j for j in range(at[l[0]], last) if upper(g, slots[j])), None)
                if j is None:
                    self.why.append(("argument", n, "%s: %s = %08X is not among ours (%s)" % (where, l, g, " ".join("%08X" % x for x in slots[first:first + 6]))))
                else:                                                          # (what the called function makes of it nobody knows)
                    mine.add(j)
                    at[l[0]] = j + 1
                    self.notes.append(("upper", "%s: %s = %08X, ours %08X" % (where, l, g, slots[j])))
        # the words on the stack: right behind the others (and behind registers that may be handed on without being among those of site_args: what somebody has put there; what the last call has
        # left in r1 may be the other half of its result)
        some = sum("r%d" % k not in regs and not self.g.unset(c.r[k]) and (k == 1 or "r%d" % k not in c.unset) for k in range(first, 4))
        first, (more, sure) = max(first, max(mine, default=-1) + 1), self.stack_args(game, run, n)
        fits = lambda words, gap, end: any(j + len(words) <= end and all(
            self.alike(game, g, slots[j + i], 0, (c.sp + 4 * i, c.log0)) is not None for i, g in enumerate(words)) for j in range(first, first + gap + 1))
        if not fits(more[:sure], some, self.last) or not fits(more, max(some, 4 - core), len(slots)):       # (those that may be locals: anywhere near. They stay as they are)
            self.why.append(("argument", n, "%s: %s on the stack, ours %s" % (where, " ".join("%08X" % x for x in more), " ".join("%08X" % x for x in slots[:8]))))

    def call(self, game, run, c, n, esp, exact=None, another=None):
        """Compares one call, then gives our side what the game's call did. False: the difference ends the run. exact: the name in EXACT that ours calls;
        another: the signature of the function that ours calls in place of this one, for a known reason: then there is nothing to compare"""
        uc = self.uc
        ret, *slots = struct.unpack("<25I", uc.mem_read(esp, 100))
        # where ours hands nothing more over: at the first word that it has not written (since `run` or an earlier call left its number there), or at its own return address. Behind that are its
        # locals, and what it has got itself
        self.last = next((j for j, v in enumerate(slots) if esp + 4 * j == OSP - 8 or v == self.blank(esp + 4 + 4 * j)), len(slots))
        sig = self.sigs.get(exact or c.target) if c.known else None
        where = "call %d %s (EU %X)" % (n, self.g.name(c.target) if c.known else "through a pointer", c.at)
        why, nstack, mine, self.turn, away = len(self.why), 0, set(), n + 1, {}
        takes = self.g.takes.get(c.target) if c.known else None                 # (a register can get the value again that it still has)
        given = {l: x for l, x in zip(("r0", "r1", "r2", "r3"), c.r) if (l in takes if takes is not None else l not in c.unset)}
        now = [x for x in (*given.values(), *c.stack) if STACK <= x < STACK + STACK_SIZE]
        x = self.g.word(c.at) if TEXT <= c.at < RO else 0
        via = "r%d" % (x & 15) if x & 0x0FFFFFD0 == 0x012FFF10 else None       # blx r3, bx r3: that one has the address of the function
        if another:
            pass
        elif sig:
            live = self.g.takes.get(c.target)
            upper_ = []
            if sig["sret"] and self.alike(game, c.r[0], slots[0]) is None:
                self.why.append(("argument", n, "%s place of the result: game %08X ours %08X" % (where, c.r[0], slots[0])))
            for i, p in enumerate(sig["p"]):
                for j, l in enumerate(p[6]):
                    k, q = int(l[1:]), p[5] // 4 + j
                    if l[0] == "k":
                        nstack = max(nstack, k + 1)
                        g = c.stack[k] if k < 16 else None
                    else:
                        g = (c.r[k] if k < 4 else None) if l[0] == "r" else c.s[k] if k < 16 else None
                        if l in c.unset and not self.reads(c.target, l) or live is not None and l not in live or l == via:
                            if l not in c.unset and g is not None and STACK <= g < STACK + STACK_SIZE and q < 24:
                                self.same(g, slots[q])                         # (says where our local is; it may be read from the stack)
                            continue
                    if g is None or q >= 24:
                        continue
                    if arrived(self.g, g) and slots[q] != g and self.reads(c.target, l):                 # handed on as the function got it, to one that makes use of it: a parameter that our text lacks
                        self.why.append(("argument", n, "%s argument %d (%s): game %08X ours %08X (what it has got in %s)" % (where, i + 1, l, g, slots[q], arrived(self.g, g))))
                        continue
                    o, at = slots[q], c.marks[k] if l[0] == "r" else (c.sp + 4 * k, c.log0) if l[0] == "k" else 6 | c.marks[4 + k]
                    s = self.alike(game, g, o, p[2], at)
                    if s == "" and p[2]:                                       # what our function makes of the byte or short is all that it gets
                        o &= (1 << 8 * p[2]) - 1
                        o |= -(o >> 8 * p[2] - 1 << 8 * p[2]) & M if i in sig["signed"] else 0
                        if o != g and not self.g.unset(g):
                            upper_.append((i + 1, l, g, o, q, True))
                            continue
                    if s is None and l[0] == "k" and c.sp + 4 * k < SP and not game.was_set(c.sp + 4 * k, 4, c.log0):
                        s = "unset"
                    returned = s is None and l[0] == "s" and self.hands_back(c, k)
                    if s is None and l[0] == "s" and k < 16 and not self.takes(c.target, k, c.at) and not returned:
                        s = "not taken"
                    if s is None and ((g ^ slots[q]) & 0xFF == 0 or upper(g, slots[q])) and not returned:
                        upper_.append((i + 1, l, g, slots[q], q, False))
                    elif s is None:
                        self.why.append(("argument", n, "%s argument %d (%s): game %08X ours %08X" % (where, i + 1, l, g, slots[q])))
                        if STACK <= g < STACK + STACK_SIZE and valid(slots[q]):
                            away[g] = slots[q]                                 # (known: ours has the result written to its place at once)
                    else:
                        mine.add(q)
                        self.soft.add(s)
            none = self.no_effect(n, {l: o for _, l, _, o, _, _ in upper_}) if upper_ else True     # (all at once: two may matter only together)
            for i, l, g, o, q, as_said in upper_:                              # (as_said: our definition of the function says that it is a byte or a short)
                if none is None and as_said:
                    mine.add(q)
                elif none or none is None and upper(g, o):
                    mine.add(q)
                    self.soft.add("upper bits")
                    self.notes.append(("ignored", "%s argument %d" % (self.g.name(c.target), i)) if none else
                                      ("upper", "%s argument %d (%s) = %08X, ours %08X" % (where, i, l, g, o)))
                else:
                    self.why.append(("argument", n, "%s argument %d (%s): game %08X ours %08X" % (where, i, l, g, o)))
            if sig["va"]:                                                      # and those that have no name
                n0, slot = sum(p[3] for p in sig["p"]), sig["slots"] // 4
                self.loose(game, run, c, n, slots, where, [l for l in self.site_args(c, True) if l[0] == "r" and int(l[1:]) >= n0], slot, mine)
        elif not c.known:
            self.loose(game, run, c, n, slots, where, self.site_args(c), 0, mine)
        else:                                                                  # its parameters are written down nowhere: as through a pointer
            self.loose(game, run, c, n, slots, where, [l for l in self.site_args(c, True) if takes is None or l in takes], 0, mine)
        got = game.e.effects(c.log0, c.log1, STACK, c.sp)
        if got is None:
            return False if self.why else None
        reads, writes = got
        reads, self.before = ([], []) if another else (reads + self.might_read(game, c, reads, now), None)
        if self.gdirty is None:
            self.gdirty = {w for k, a, z, _ in game.e.log() if k and not STACK <= a < STACK + STACK_SIZE for w in range(a & ~3, a + z, 4)}
        for a, v, may, which in reads:
            at = [a, a + 1, a + 2, a + 3]
            if STACK <= a < STACK + STACK_SIZE:
                # its stack arguments; the caller's caller; words nothing has set; saved registers
                if a < c.sp + 4 * nstack or a >= SP or self.g.unset(v) or v == RET:
                    continue
                if which < 15 and a >= c.sp and game.e.frame(c.log0, a, a + 4)[0][2:] == b"\xAD\x0B":        # (or some bytes of such a word)
                    continue
                at = self.spots(a, which, now)
                which = sum(1 << i for i in range(4) if at[i] is not None)
                if not which:
                    continue
            elif not (valid(a) and (a in self.dirty or a in self.gdirty)):
                continue
            first = next(i for i in range(4) if which >> i & 1)
            b = at[first] - first                                              # the word of ours, when all of it lies in one piece
            try:
                if not self.reach(at[first], 1):
                    continue
                if all(at[i] == b + i for i in range(4) if which >> i & 1):
                    o = self.u32(b)
                else:
                    o, b = int.from_bytes(b"".join(bytes(1) if x is None else bytes(self.uc.mem_read(x, 1)) for x in at), "little"), None
            except UcError:
                continue
            other = [i for i in range(4) if which >> i & 1 and (v ^ o) >> 8 * i & 255]
            if not other:
                continue
            s = self.alike(game, v, o, 0, (a, c.log0)) if which == 15 else None
            if s is None and which < 15:
                x, y = self.turned.get(b, (0, 0))
                if y and o == y and not any((x ^ v) >> 8 * i & 255 for i in other):
                    continue                                                   # part of an address in the stack
            if s is None and b != a and not any(game.was_set(a + i, 1, c.log0) for i in other):
                continue                                                       # nothing has set it
            if s is None:
                part = "" if which == 15 else ", bytes %s" % " ".join(str(i) for i in range(4) if which >> i & 1)
                at = " (a local)" if b != a else beside(a, given)
                self.differ(("memory", n, "%s %s %08X%s%s: game %08X ours %08X" % (where, "reads" if not may else "may read", a, at, part, v, o)))
            else:
                self.soft.add(s)
        if not another:                                                        # (after what it reads: that may name another local)
            self.torn(game, c, n, where, now)
        begun = len(self.given)
        mine_too = self.did(game, c, writes, now, nstack, away)
        self.stood = self.e.z.n, begun, len(self.given)
        self.steps.append((c, *self.stood))
        r0, r1, s0, s1, s2 = c.res
        r0 = game.real(r0)
        for i, s in enumerate((s0, s1, s2)):                                   # albw_s012_get(): a vector that the game returns in s0-s2. (What it leaves alone, and our definition of it does
            if not c.known or self.g.sets(c.target) >> 16 + i & 1 or self.publishes(c.target, i):                      # not say either, is not its result: ours has to have it already)
                uc.mem_write(STUBS + 0x200 + 4 * i, struct.pack("<I", s))
        r0 = mine_too(r0) or r0                                                # an address it was given
        if sig and sig["ret"] == "v" and c.target not in self.g.this:          # ours gives nothing back: a leftover, as in the real program
            left = self.leaves(c.target)
            if left != "call":
                r0 = slots[left] if left is not None else NOTHING
        if sig and sig["ret"] not in "fd" and self.wants_float(ret) and self.leaves(c.target) != "call":
            s0 = 0xFFC00000                                                    # (what an empty x87 stack gives; the last called function's float stays on it)
        up = esp + 4 + (4 if (another or sig or {"sret": False})["sret"] else 0)
        for i in mine:                                                        # the called function owns its arguments
            uc.mem_write(esp + 4 + 4 * i, struct.pack("<I", self.blank(esp + 4 + 4 * i)))
        self.after.write([r0, r1, 0x0DEB0001, up])
        self.pc = ret
        if self.wants_float(ret):
            dbl = bool(sig and sig["ret"] == "d")
            uc.mem_write(up - 4, struct.pack("<I", ret))
            self.push(s0 | s1 << 32 if dbl else s0, up - 4, dbl)
        return self.go_on(why)

    def torn(self, game, c, n, where, now):
        """does the called function read or write in one go, in its caller's stack, what lies in two places in ours"""
        some, i, seen = [a for a in self.pairs if a > c.sp], c.log0, set()     # where locals begin
        while some and (i := game.e.crosses(i, c.log1, c.sp, STACK + STACK_SIZE, some)) >= 0:
            (w, a, z, _), = game.e.log(i, i + 1)
            i += 1
            at = [self.place(a + k, now) for k in range(z)] if (w, a, z) not in seen else [None]
            seen.add((w, a, z))
            if None not in at and at != list(range(at[0], at[0] + z)):
                self.differ(("memory", n, "%s %s %d bytes at once at %08X (a local), which are not together in ours" % (where, "writes" if w else "reads", z, a)))

    def did(self, game, c, writes, now=(), nstack=0, away=()):
        """gives our side what a call of the game's wrote (writes: see Engine.effects). -> what makes an address in the game's stack ours, None for others"""
        mine_too = lambda v: STACK <= v < STACK + STACK_SIZE and any(0 <= v - x < 0x1000 for x in list(c.r) + list(c.stack[:nstack])) and self.place(v)
        for a, v, _, mask in writes:                                           # what the call did
            if v >= ALIAS and mask == 15:
                v = game.real(v)
            b, at = a, ()
            if STACK <= a < STACK + STACK_SIZE:
                x = max((x for x in away if x <= a < x + 64), default=None)
                at = self.spots(a, mask, now) if x is None else [away[x] + a - x + i for i in range(4)]
                if at == [None] * 4 and c.sp + 4 * nstack <= a < SP:           # the caller's own things, whose address nobody has given it: made-up memory
                    self.smashed = self.smashed or c.log0 + 1
                b = at[0] if None not in at and at[3] - at[0] == 3 == at[2] - at[0] + 1 == at[1] - at[0] + 2 else None
                self.dirty.update(q & ~3 for q in at if q is not None and not OSTACK <= q < OSTACK + STACK_SIZE)
            else:
                self.dirty.add(a)
            if mask == 15 and b is not None:
                if mine_too(v):                                                # an address it was given
                    self.turned[b] = v, self.place(v)
                    v = self.place(v)
                self.store(b, struct.pack("<I", v))
                continue
            for i in range(4):
                q = at[i] if at else a + i
                if mask >> i & 1 and q is not None:
                    self.store(q, bytes([v >> 8 * i & 255]))
        return mine_too

    def missed(self, game, c):
        """the same for a call that ours has left out for a known reason"""
        got = game.e.effects(c.log0, c.log1, STACK, c.sp)
        if got:
            self.turn += 1
            self.did(game, c, got[1])

    def ghost(self, addr, size):
        """The game's run has ended at a place where nothing is, and ours comes to one, too: a page of zeros there, so that what ours writes a little later can be compared
        (the two compilers may have put it in another order)."""
        if len(self.ghosts) >= 16:
            return False
        for p in {addr & ~0xFFF, (addr + size - 1) & 0xFFFFF000} - self.mapped:
            try:
                self.uc.mem_map(p, PAGE, UC_PROT_READ | UC_PROT_WRITE)
            except UcError:
                return False
            self.lazy.append(p)
            self.mapped.add(p)
            self.ghosts.append(p)
        return True

    def differ(self, why):
        """one more difference; there is an end to them, which is one itself"""
        if len(self.why) < self.MANY:
            self.why.append(why)
        elif len(self.why) == self.MANY:
            self.why.append(("many", "", "and more than %d differences" % self.MANY))

    def go_on(self, first):
        """Are there no differences from the number `first` on but known ones? Those are put aside: ours has got what the game's call did, and what comes
        after it is compared as well (`over`: not when one of them says that the game does not have such an input)."""
        new = [(w, self.excuse(w)) for w in self.why[first:]]
        if new and all(known for _, known in new):
            self.passed += [(w, why, text) for w, (why, _, text) in new]
            self.over = any(end for _, (_, end, _) in new)
            del self.why[first:]
        return len(self.why) == first and not self.over
