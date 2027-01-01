"""The game's side: runs a function of the game on made-up memory and records what every function it calls gets, reads,
writes and gives back."""
import itertools
import struct
from unicorn import (UC_ARCH_ARM, UC_ERR_FETCH_PROT, UC_ERR_FETCH_UNMAPPED, UC_ERR_READ_UNMAPPED, UC_ERR_WRITE_PROT, UC_ERR_WRITE_UNMAPPED,
                     UC_HOOK_CODE, UC_HOOK_INTR, UC_HOOK_MEM_READ_AFTER, UC_HOOK_MEM_READ_UNMAPPED, UC_HOOK_MEM_WRITE, UC_HOOK_MEM_WRITE_UNMAPPED,
                     UC_MODE_ARM, UC_PROT_EXEC, UC_PROT_READ, UC_PROT_WRITE, Uc, UcError)
from unicorn.arm_const import (UC_ARM_REG_C13_C0_3, UC_ARM_REG_C1_C0_2, UC_ARM_REG_CPSR, UC_ARM_REG_D0, UC_ARM_REG_FPEXC, UC_ARM_REG_FPSCR,
                               UC_ARM_REG_LR, UC_ARM_REG_PC, UC_ARM_REG_R0, UC_ARM_REG_R1, UC_ARM_REG_R10, UC_ARM_REG_R11, UC_ARM_REG_R12,
                               UC_ARM_REG_R2, UC_ARM_REG_R3, UC_ARM_REG_R4, UC_ARM_REG_R5, UC_ARM_REG_R6, UC_ARM_REG_R7, UC_ARM_REG_R8,
                               UC_ARM_REG_R9, UC_ARM_REG_S0, UC_ARM_REG_SP, UC_CPU_ARM_11MPCORE)
from .engine import Engine, Regs
from .program import COPY, DATA, IMAGE_END, L2F, LIBRARY, RO, TEXT, UL2F, is_call
from .reading import constructor
from .world import FRESH, FRESH_SIZE, FUNCS, HEAP, HEAP_SIZE, PAGE, SHARED, SHARED_SIZE, TLS

# our own memory is where made-up addresses and sums of them do not get to
ALIAS = 0xFC000000                              # a copy of the code that may run (called functions); the code itself only stops
DELTA = ALIAS - TEXT
COPIES, COPIES_SIZE = 0xFE800000, 0x00A00000    # copies of the functions under test, their branches out of it turned to the code
# `new`: a made-up heap cannot give memory, and a function that wants some would stop there. So its code is another in ALIAS: the next free
# address (its place: NEXT) of the last quarter of the made-up objects. new(size), new[](size), new(size, heap, align), new[](size, heap, align)
NEW, NEXT, BLOCKS = (0x0010BA78, 0x0010BAB4, 0x0010CEE0, 0x0010CF28), COPIES + COPIES_SIZE, FRESH + FRESH_SIZE * 3 // 4
NEW_CODE = struct.pack("<11I", 0xE59FC020, 0xE59C3000, 0xE280001F, 0xE3C0000F, 0xE3500902, 0x83A00902, 0xE0830000, 0xE58C0000, 0xE1A00003, 0xE12FFF1E, NEXT)
#                              ldr ip, =NEXT; ldr r3, [ip]; add r0, #31; bic r0, #15; cmp r0, #0x8000; movhi r0, #0x8000; add r0, r3; str r0, [ip]; mov r0, r3; bx lr
STACK, STACK_SIZE, SP = 0x7FE00000, 0x40000, 0x7FE30000       # (as floats these are none, so that no result looks like an address in it)
RET, BACK, NEVER = 0x0F000000, 0x0F000800, 0xFFFFFF00
UNSET = 0x0BAD2040                              # what r0 holds when nothing has set it, r1 one more, s0 0x100 more (a stack word: 0, as our locals). (One whose lowest byte is
                                                # cleared for a structure is none of them)
R = [UC_ARM_REG_R0, UC_ARM_REG_R1, UC_ARM_REG_R2, UC_ARM_REG_R3, UC_ARM_REG_R4, UC_ARM_REG_R5, UC_ARM_REG_R6, UC_ARM_REG_R7,
     UC_ARM_REG_R8, UC_ARM_REG_R9, UC_ARM_REG_R10, UC_ARM_REG_R11, UC_ARM_REG_R12, UC_ARM_REG_SP, UC_ARM_REG_LR, UC_ARM_REG_PC]
S = [UC_ARM_REG_S0 + i for i in range(32)]
D = [UC_ARM_REG_D0 + i for i in range(16)]
KINDS = ["", "fcmp", "cmp", "cmn", "adds", "tst", "teq", "rsb", "orr", "bic", "mov", "lsl", "lsr", "asr", "ror", "alu", "cvt"]


REAL = set()                                    # pages of the running game's memory (live.py)
CHUNK = 0x10000                                 # they are brought in by so many bytes, those that are there
SLOT = 0x0010E294                               # the thread's word number [r0], which is no number in made-up memory: always the same word
SLOT_CODE = struct.pack("<3I", 0xEE1D1F70, 0xE5910040, 0xE12FFF1E)                            # mrc p15, #0, r1, c13, c0, #3; ldr r0, [r1, #0x40]; bx lr


LIMITS = "too long", "too many stops"            # go() has had enough: what would have come nobody knows


class Call:
    """one call that the function made. cut: why it was stopped half-way, "" when it came to its end"""
    __slots__ = ("target", "at", "key", "known", "r", "s", "sp", "stack", "tail", "log0", "log1", "res", "unset", "cut", "made", "this", "marks")


class Run:
    __slots__ = ("status", "calls", "r", "s", "own_s", "own_r", "bits", "wild", "patches", "touched", "nan", "nan_calls", "shift", "log", "marks", "astray", "most")


def valid(a):
    """could there be something at this address on the 3DS (big objects reach past the made-up ones)"""
    return (HEAP <= a < FRESH + FRESH_SIZE + 0x100000 or STACK <= a < STACK + STACK_SIZE or TEXT <= a < IMAGE_END or TLS <= a < TLS + PAGE
            or SHARED <= a < SHARED + SHARED_SIZE or a >> 12 in REAL)


class GameCpu:
    CALLEE = 20000                              # instructions a called function may run before it is stopped
    LIMIT = 6000                                # and the function itself, in one stretch
    CALLS = 1000
    plain = turned = False                      # real() leaves everything as it is; it has made an address of something
    own_stack = STACK, SP
    BLANK = 0x4000                              # the stack below the function that is filled before each run
    refs = ()                                   # functions our text calls
    narrow = ()                                 # parameters that are bytes or shorts, registers that are none: no addresses
    inside = ()                                 # functions that ours has inside where the game's code jumps to them or runs on into them
    limits = staticmethod(lambda a: None)       # the lowest and the highest number that the function at a can give back, or None
    result_use = staticmethod(lambda at: None)  # what the code after a call does with r0: 'bool', 'address' or None
    at_call = None                              # called with each call before it runs (live.py)
    may_write = staticmethod(lambda a, i: None)  # the distances of the bytes that the function at a may write of what it gets in r<i>; None: any
    comes_from = staticmethod(lambda at, reg, times=False: ())  # where the value in r<reg> at `at` comes from, see reading.Sites.comes_from

    def __init__(self, g, hk, sigs, blank=bytes(BLANK)):
        """blank: what is in the stack below the function: the same as in our locals"""
        self.g, self.sigs, self.blank = g, sigs, blank
        uc = self.uc = Uc(UC_ARCH_ARM, UC_MODE_ARM)
        uc.ctl_set_cpu_model(UC_CPU_ARM_11MPCORE)
        uc.mem_map(TEXT, DATA - TEXT, UC_PROT_READ)
        uc.mem_write(TEXT, g.code[:DATA - TEXT])
        uc.mem_map(ALIAS, RO - TEXT, UC_PROT_READ | UC_PROT_EXEC)
        uc.mem_write(ALIAS, g.code[:RO - TEXT])
        for w in g.offsets:                                                    # (the addresses are to be those of the program itself)
            uc.mem_write(w + DELTA, struct.pack("<I", g.word(w) - DELTA & 0xFFFFFFFF))
        uc.mem_map(COPIES, COPIES_SIZE, UC_PROT_READ | UC_PROT_EXEC)
        uc.mem_map(NEXT, PAGE, UC_PROT_READ | UC_PROT_WRITE)
        self.instead, self.own = [(a, d) for a, d in (*((a, NEW_CODE) for a in NEW), (SLOT, SLOT_CODE)) if a in g.end and g.end[a] - a >= len(d)], None
        uc.mem_map(SHARED, SHARED_SIZE, UC_PROT_READ)
        for a, n in ((DATA, IMAGE_END - DATA), (HEAP, HEAP_SIZE), (FRESH, FRESH_SIZE), (STACK, STACK_SIZE), (TLS, PAGE)):
            uc.mem_map(a, n, UC_PROT_READ | UC_PROT_WRITE)
        uc.mem_map(RET, PAGE, UC_PROT_READ)
        uc.reg_write(UC_ARM_REG_C1_C0_2, uc.reg_read(UC_ARM_REG_C1_C0_2) | 0xF << 20)
        uc.reg_write(UC_ARM_REG_FPEXC, 0x40000000)
        e = self.e = Engine(uc, hk, COPIES, COPIES_SIZE, 4000, 1 << 20)
        e.z.cpsr = UC_ARM_REG_CPSR
        e.z.r[:], e.z.s[:], e.z.d[:] = R, S, D
        for a, b in ((0, TEXT - 1), (RO, ALIAS - 1)):
            e.hook(UC_HOOK_MEM_READ_AFTER, "hk_read", a, b)
            e.hook(UC_HOOK_MEM_WRITE, "hk_write", a, b)
        e.hook(UC_HOOK_MEM_READ_UNMAPPED | UC_HOOK_MEM_WRITE_UNMAPPED, "hk_unmapped", 1, 0)
        e.hook(UC_HOOK_INTR, "hk_intr", 1, 0)
        e.hook(UC_HOOK_CODE, "hk_code", COPIES, COPIES + COPIES_SIZE - 1)
        self.args = Regs(uc, R[:4] + S[:16] + [UC_ARM_REG_SP, UC_ARM_REG_LR, UC_ARM_REG_CPSR])
        self.keep = Regs(uc, R[1:14] + S)
        self.where = Regs(uc, [UC_ARM_REG_PC, UC_ARM_REG_CPSR])
        self.first = Regs(uc, R[:14] + [UC_ARM_REG_LR] + S + [UC_ARM_REG_FPSCR, UC_ARM_REG_C13_C0_3])
        self.gave = Regs(uc, R[:4] + S[:16])
        self.made = Regs(uc, [R[0], R[1], R[2], R[3], R[12]] + S[:16])
        self.lazy, self.touched, self.used, self.chunks, self.stay = [], set(), 0, [], set()
        self.forget()

    # ---------------------------------------------------------------- code
    def copy(self, f):
        """where a copy of the function runs; its branches out of itself go to the code itself, which stops"""
        if f.start in self.copies:
            return self.copies[f.start][0]
        g, lo, hi, e = self.g, f.start, f.end, self.e
        a, b = max(TEXT, lo - 0x400), min(RO, hi + 0x1000)
        base = self.next_copy
        self.next_copy += b - a + 0xFF & ~0xFF
        if self.next_copy > COPIES + COPIES_SIZE:
            raise MemoryError("no room for more functions")
        d = bytearray(g.code[a - TEXT:b - TEXT])
        for p in f.reach:
            x = g.word(p)
            if x >> 28 != 15 and x & 0x0E000000 == 0x0A000000 or x & 0xFE000000 == 0xFA000000:
                to = p + 8 + (((x & 0xFFFFFF) ^ 0x800000) - 0x800000) * 4
                if not lo <= to < hi or x & 0x01000000 and x >> 28 != 15 or x >> 28 == 15:
                    struct.pack_into("<I", d, p - a, x & 0xFF000000 | (to - (base + p - a + 8)) >> 2 & 0xFFFFFF)
        for w in g.offsets:
            if a <= w < b:
                struct.pack_into("<I", d, w - a, g.word(w) + a - base & 0xFFFFFFFF)
        if hi + 4 <= b:                                                        # running on into the next function
            struct.pack_into("<I", d, hi - a, 0xEA000000 | (hi - (base + hi - a + 8)) >> 2 & 0xFFFFFF)
        self.uc.mem_write(base, bytes(d))
        self.copies[f.start] = (base + lo - a, f)
        self.back.append((base, base + len(d), a - base, f))
        first = (base - a - COPIES) >> 2
        for marks, some in ((e.fload, [(p, 1) for p in f.floads] + [(p, 2) for p in f.fstores]), (e.count, [(p, r + 1) for p, r in f.counts]),
                            (e.writes, f.writes), (e.does, f.does)):
            for p, v in some:
                marks[first + (p >> 2)] = v
        self.marked.append((first + (lo >> 2), first + (hi >> 2)))
        for p, (c, s) in f.special.items():
            i = len(self.specs)
            if i >= len(e.specs):
                break
            self.specs.append((c, s, p))
            q = e.specs[i]
            q.at, q.cond, q.setter = p, c, KINDS.index(s[0]) if s else 0
            for o, x in ((q.a, s[1]), (q.b, s[2])) if s else ():
                o.kind, o.reg, o.shift, o.by_reg, o.v = 0, 0, 0, 0, 0
                if x[0] == "i":
                    o.v = x[1]
                else:
                    o.kind, o.reg = {"r": 1, "s": 2, "d": 3}[x[0]], x[1]
                    if x[0] == "r" and x[2]:
                        t, n = x[2]
                        o.shift, o.by_reg, o.v = (t - 1) % 5 + 1, isinstance(n, tuple), n[1] if isinstance(n, tuple) else n
            slot = (base + p - a - COPIES) >> 2
            e.index[slot] = i + 1
            self.slot.setdefault(p, []).append(slot)                           # (merged code: an instruction in two copies)
        return base + lo - a

    def copy_raw(self, a, size=0x100):
        """a piece of the runtime library (Thumb code) that calls what it is given: a copy, so that those calls stop, too"""
        if a not in self.raw:
            self.raw[a] = self.next_copy
            self.uc.mem_write(self.next_copy, self.g.code[a - TEXT:a - TEXT + size])
            self.back.append((self.next_copy, self.next_copy + size, a - self.next_copy, None))
            self.next_copy += size
        return self.raw[a]

    def forget(self):
        """frees the copies, and wipes them: a jump to nowhere could run into what an earlier function has left there"""
        self.uc.mem_write(COPIES, bytes(getattr(self, "next_copy", COPIES) - COPIES))
        for s in (s for x in getattr(self, "slot", {}).values() for s in x):
            self.e.index[s] = 0
        for a, b in getattr(self, "marked", ()):
            for marks in (self.e.fload, self.e.count, self.e.writes, self.e.does):
                marks[a:b] = [0] * (b - a)
        self.marked = []
        self.next_copy, self.copies, self.back, self.raw, self.specs, self.slot = COPIES, {}, [], {}, [], {}
        self.uc.ctl_flush_tb()

    def place(self, a):
        """where in the game the code at a, in a copy, stands"""
        return next((a + d for lo, hi, d, _ in self.back if lo <= a < hi), a - DELTA if ALIAS <= a < ALIAS + RO - TEXT else a)

    def code(self, i):
        """word i of the copies (-1: a called function's code), 0 if there is none"""
        return struct.unpack("<I", self.uc.mem_read(COPIES + 4 * i, 4))[0] if i >= 0 else 0

    def pushes(self, i):
        """does word i of the copies save registers: push, str r, [sp, #-4]!"""
        x = self.code(i)
        return x & 0x0FFF0000 == 0x092D0000 or x & 0x0FFF0FFF == 0x052D0004

    def signed(self, i):
        """does word i of the copies load a byte with a sign (ldrsb): no yes or no"""
        return self.code(i) & 0x0E1000F0 == 0x001000D0

    def real(self, v, ours=None):
        """an address in a copy as the game has it (other values may look like one: the code has to name the place, or our side has it as well)"""
        if v < ALIAS or self.plain:
            return v
        if v >= COPIES:
            for lo, hi, d, f in self.back:
                if lo <= v < hi and (v + d in self.g.near or v + d in self.g.end or v + d == ours or f is None):
                    self.turned = True
                    return v + d
                if f and f.relative and RO <= v + d & 0xFFFFFFFF < IMAGE_END:
                    self.turned = True
                    return v + d & 0xFFFFFFFF
        elif v < ALIAS + RO - TEXT and (v - DELTA in self.g.near or v - DELTA in self.g.end):
            self.turned = True
            return v - DELTA
        return v

    # ---------------------------------------------------------------- memory
    def seed(self, world):
        self.world, self.indices = world, set()                                # indices: inputs that were made a small number for being one
        for a, n in self.chunks:
            self.uc.mem_unmap(a, n)
        self.chunks, self.stay = [], set()
        REAL.clear()
        REAL.update(world.real)
        self.e.running(world.bits)
        if self.instead and self.own != bool(REAL):                            # (the running game has its heaps and its threads' words)
            self.own = bool(REAL)
            for a, d in self.instead:
                self.uc.mem_write(a + DELTA, self.g.code[a - TEXT:a - TEXT + len(d)] if REAL else d)
            self.uc.ctl_flush_tb()
        for a, n in ((HEAP, HEAP_SIZE), (FRESH, FRESH_SIZE), (DATA, IMAGE_END - DATA), (TLS, PAGE)):
            self.uc.mem_write(a, world.region(a, n))

    def fetch(self, addr, size):
        """brings in what the running game has at the place of an access; was there something that was not here yet"""
        new = {p & -CHUNK for p in (addr & ~0xFFF, (addr + size - 1) & 0xFFFFF000) if p >> 12 in REAL and p not in self.stay}
        for c in new:
            for there, some in itertools.groupby(range(c, c + CHUNK, PAGE), lambda q: q >> 12 in REAL):
                if there:                                                      # (a gap stays one, whichever side has brought the pages beside it in)
                    some = [*some]
                    self.uc.mem_map(some[0], len(some) * PAGE, UC_PROT_READ | UC_PROT_WRITE)
                    self.uc.mem_write(some[0], b"".join(map(self.world.page, some)))
                    self.chunks.append((some[0], len(some) * PAGE))
                    self.stay.update(some)
        return bool(new)

    def more(self, addr, size):
        """Maps the made-up page(s) of an access that had none, where big objects reach past the made-up ones; elsewhere there is nothing, as on
        the 3DS. (Never inside a hook: that crashes the emulator.)"""
        self.fetch(addr, size)
        for p in {addr & ~0xFFF, (addr + size - 1) & 0xFFFFF000}:
            if p in self.mapped or p in self.stay:
                continue
            if len(self.lazy) > 160 or not HEAP <= p < FRESH + FRESH_SIZE + 0x100000:
                return False
            try:
                self.uc.mem_map(p, PAGE, UC_PROT_READ | UC_PROT_WRITE)
            except UcError:
                return False
            self.uc.mem_write(p, self.world.page(p))
            self.lazy.append(p)
            self.mapped.add(p)
        return True

    def restore(self):
        """puts the memory back as the world has it"""
        uc, (low, sp) = self.uc, self.own_stack
        for p in self.lazy:
            uc.mem_unmap(p, PAGE)
        lazy = set(self.lazy)
        for p in (self.touched | self.e.written()) - lazy:
            if DATA <= p < IMAGE_END or HEAP <= p < HEAP + HEAP_SIZE or FRESH <= p < FRESH + FRESH_SIZE or p == TLS or p in self.stay:
                uc.mem_write(p, self.world.page(p))
            elif low <= p < sp - GameCpu.BLANK or sp <= p < low + STACK_SIZE or p == RET:
                uc.mem_write(p, bytes(PAGE))                                   # (what is below the function's sp is filled before each run)
        self.lazy, self.touched = [], set()

    def patch(self, a, size, v):
        if TEXT <= a < DATA or SHARED <= a < SHARED + SHARED_SIZE:
            return
        data = (v & (1 << 8 * size) - 1).to_bytes(size, "little")
        try:
            self.uc.mem_write(a, data)
        except UcError:
            if not self.more(a, size):
                return
            self.uc.mem_write(a, data)
        self.touched |= {a & ~0xFFF, (a + size - 1) & 0xFFFFF000}

    @staticmethod
    def may_change(a):
        """is what stands at the address a an input: not the program's constants, not the stack below the arguments"""
        return not TEXT <= a < DATA and not STACK <= a < SP and valid(a)

    def origin(self, v, far=0x2000):
        """(patch key, distance) of the place a value came from that turned out to be no address: something read, an argument or a call's result,
        the latest first. What a called function read inside comes last."""
        own, inside = [], []
        cut = sorted(((c.log0, c.log1, n, c) for n, c in enumerate(self.calls) if c.log1 > c.log0 or n < len(self.results)), reverse=True, key=lambda t: t[:3])
        i, lo = self.e.z.n, max(0, self.e.z.n - 600)
        log, wrote, copied = self.e.log(lo), set(), set()
        for j, (w, a, z, x) in enumerate(log):                                 # reads of what was written before are no origin
            if w:
                wrote.add(a)
            elif a in wrote:
                copied.add(lo + j)
        k = 0
        result = lambda n: [(("c", self.calls[n].key, "r0"), self.results[n])] if n < len(self.results) and not self.truth(self.calls[n]) and not self.calls[n].this else []
        for w, a, z, x in reversed(log):
            i -= 1
            while k < len(cut) and i < cut[k][0]:
                own += result(cut[k][2])
                k += 1
            if w or z != 4 or STACK <= a < SP or TEXT <= a < DATA or SHARED <= a < SHARED + SHARED_SIZE or i in copied:
                continue
            key = ("k", (a - SP) // 4) if SP <= a < SP + 64 else ("m", a, 4)
            if key in self.narrow:
                continue
            (inside if k < len(cut) and cut[k][0] <= i < cut[k][1] else own).append((key, x))
        for c in cut[k:]:
            own += result(c[2])
        own += [(("r", n), x) for n, x in enumerate(self.entry) if ("r", n) not in self.narrow]
        ok = lambda key: not valid(self.patches.get(key, 0)) and key not in self.indices and self.patches.get(key) != 0       # (a chosen 0 stays 0)
        for where in (own, inside):
            for key, x in where:
                if x == v and ok(key):
                    return key, 0
            for key, x in where:
                if x >= 0x1000 and 0 < v - x <= far and ok(key):
                    return key, v - x
            for key, x in where if far else ():                                # (the link of a list in an object: the object begins before it)
                if x >= 0x1000 and 0 < x - v <= 0x200 and ok(key):
                    return key, v - x
            if (v < 0x100000 or v > 0xFFFFF000) and far:                       # nothing, or a small number, and an offset (less one: again a link)
                for key, x in where:
                    if x < 0x1000 and (x <= v or x - v <= 0x200) and ok(key):
                        return key, v - x if v < 0x100000 else v - x - 0x100000000
        return None

    def places(self, at, reg, times=False, deep=0):
        """[(patch key, its value now, what the code adds to it, how long ago it was read)]: where r<reg> at the instruction `at` comes from, by the code"""
        for kind, x, d in self.comes_from(at, reg, times):
            if kind == "r":
                yield ("r", x), self.entry[x], d, 1 << 30
            elif kind == "call":
                n = next((n for n in range(len(self.results) - 1, -1, -1) if self.calls[n].at == x), None)
                if n is not None and not self.calls[n].this:
                    yield ("c", self.calls[n].key, "r0"), self.results[n], d, self.e.z.n - self.calls[n].log1
            else:
                n = self.e.z.n
                for i, slot in enumerate(reversed(self.e.places(max(0, n - 3000)))):
                    if slot >= 0 and self.place(COPIES + 4 * slot) == x:
                        _, a, z, w = self.e.log(n - 1 - i, n - i)[0]
                        key, some = ("k", (a - SP) // 4) if SP <= a < SP + 64 else ("m", a, 4), ()
                        if STACK <= a < SP or self.was_set(a, 4, n - 1 - i):
                            some = self.kept(a, n - 1 - i) if deep < 3 else None                   # the function had put it there itself
                            some = list(self.places(*some, times, deep + 1)) if some else ()
                            key = self.left_in(a, n - 1 - i)
                        for k, x, e, _ in some:
                            yield k, x, e if times else e + d, i
                        if z == 4 and not some and key and (key[0] == "w" or self.may_change(a)):
                            yield key, w, d, i
                        break

    def kept(self, a, upto):
        """(the instruction, its register) that wrote the word at a last before access number `upto`, when it is one of the function's own"""
        log = self.e.log(0, upto)
        i = next((i for i in range(upto - 1, -1, -1) if log[i][0] and log[i][1] < a + 4 and a < log[i][1] + log[i][2]), -1)
        slots = self.e.places(max(0, i - 15), i + 1) if i >= 0 else [-1]
        if slots[-1] < 0:
            return None
        at = self.place(COPIES + 4 * slots[-1])
        x, k = self.g.word(at), 0
        while k + 1 < len(slots) and slots[-2 - k] == slots[-1]:
            k += 1
        if x >> 25 & 7 == 2:                                                   # str; stm, push
            return at, x >> 12 & 15
        regs = [r for r in range(13) if x >> r & 1]
        return (at, regs[k]) if x >> 25 & 7 == 4 and k < len(regs) else None

    def left_in(self, a, upto):
        """the key of what a call left, or should have left, in a local or an object at a: the last one before access number `upto` that wrote there or got
        its address, if the function itself has not written there since, or anything but a 0 before"""
        far = 256 if STACK <= a < SP else 0x2000
        wrote, was = next(((i, x) for i, (w, q, z, x) in reversed(list(enumerate(self.e.log(0, upto)))) if w and q < a + 4 and a < q + z), (-1, 0))
        for c in reversed(self.calls):
            if c.log0 <= wrote < c.log1:
                return "w", c.key, a
            if wrote >= c.log1 or was:
                break
            live = self.g.takes.get(c.target) if c.known else None
            for n, x in enumerate(c.r if c.log0 <= upto else ()):
                if 0 <= a - x < far and ("r%d" % n in live if live is not None else "r%d" % n not in c.unset):
                    some = self.may_write(c.target, n) if c.known else None
                    if some is None or any(a - x + k in some for k in range(4)):
                        return "w", c.key, a
        return None

    def traced(self, at, reg, v):
        """the same for the number v in r<reg> at `at`, by the code: a 0 is in many places"""
        for key, x, d, _ in self.places(self.place(at), reg):
            if x + d & 0xFFFFFFFF == v and key not in self.narrow:
                if self.patches.get(key) == 0:
                    self.denied = key                                          # (a chosen 0 stays 0 in this run)
                elif not valid(self.patches.get(key, 0)):
                    return key, d
        return None

    def repair(self, at, thumb):
        """The instruction at `at` used something as an address that is none: the place it came from gets a made-up object."""
        if thumb or not self.mend or self.fresh >= (BLOCKS - FRESH) // PAGE:
            return False
        uc = self.uc
        x = struct.unpack("<I", uc.mem_read(at, 4))[0]
        n, m = x >> 16 & 15, x & 15 if x & 0x0E000010 == 0x06000000 else 15    # [n], or [n, m, lsl #..]
        if n > 12:
            return False
        v = uc.reg_read(R[n])
        counts = m < 13 and x & 0xF80 and valid(v) and uc.reg_read(R[m]) > 0xFFFF             # [object, number, lsl #n]: the number is the wild one,
        found = None
        if not counts and (m > 12 or valid(v) == valid(uc.reg_read(R[m]))):    # even if it looks like an address
            found = self.traced(at, n, v) if v + 0x1000 & 0xFFFFFFFF < 0x2000 else None
            found = found or self.origin(v) or self.traced(at, n, v)
        if not found:
            return self.index(x, v, R[n]) or self.times(at, n) or self.missing()
        self.mended += 1
        key, d = found
        new = FRESH + self.fresh * PAGE + 0x110
        self.fresh += 1
        self.patches[key], self.changed = new, True
        if key[0] == "m":
            self.patch(key[1], 4, new)
        uc.reg_write(R[n], new + d & 0xFFFFFFFF)
        return True

    def times(self, at, reg):
        """The address is an object's and an index times the size of a thing, one that is not usual, or an object's and the place of something in it: the
        number becomes a small one, from the next run on. Of two addresses the one read last is the number."""
        parts = [q for q in self.places(self.place(at), reg, True) if 0x400 <= q[1] < 0xFFFFFC00]
        some = [q for q in parts if q[0] not in self.indices and (q[0] not in self.patches or valid(self.patches[q[0]]) and q[3] < 1 << 30) and q[0] not in self.narrow]
        for key, x, d, _ in sorted(some, key=lambda q: (q[2] == "part", valid(q[1]), q[3]))[:1]:
            if not d or not valid(x) or len(parts) > 1:
                self.indices.add(key)
                self.patches[key], self.changed = (x >> 3) % 3 * (4 if d else 1), True
        return False

    def there(self, a):
        """is memory at a that the run may write to (an object, a local, the program's data)"""
        return (HEAP <= a < HEAP + HEAP_SIZE or FRESH <= a < FRESH + FRESH_SIZE or STACK <= a < SP or DATA <= a < IMAGE_END or a & ~0xFFF in self.mapped
                or a & ~0xFFF in self.stay)

    def index(self, x, v, reg):
        """The address is an object's plus a wild index: the index gets a small one."""
        uc, tries, i = self.uc, [], self.uc.reg_read(R[x & 15]) if x & 0x0E000010 == 0x06000000 and x & 15 < 13 else None
        plain = i is not None and (valid(v) != valid(i) or x & 0xF80 and valid(v) and i > 0xFFFF)
        if plain:                                                              # [base, index, lsl #n], or the other way round
            tries = [(i, i, 1, R[x & 15])] if valid(v) else [(v, v, 1, reg)]
        else:
            seen = set()
            for k, a, z, w in reversed(self.e.log(max(0, self.e.z.n - 60))):
                if k == 0 and w > 0xFF and (a, z) not in seen and not STACK <= a < SP:
                    seen.add((a, z))
                    for s in (4, 8, 1, 2, -1, 12, 16, 20, 24, 28, 32, 36, 48, 64):              # (-1: where in an object the link of a list is)
                        if valid(v - w * s & 0xFFFFFFFF) and v - w * s & 0xFFFFFFFF >= DATA:
                            tries.append((v, w, s, reg))
                            break
        if not tries and not plain:                                            # one word less another one, both no use: the second is the place of a link
            seen = [w for k, _, z, w in self.e.log(max(0, self.e.z.n - 40)) if not k and z == 4]
            tries = [(v, w, -1, reg) for w in dict.fromkeys(reversed(seen)) if w > 0xFF and v + w & 0xFFFFFFFF in seen][:1]
        for v, w, s, reg in tries[:3]:
            found = self.origin(w, 0) if plain or s < 0 or 1 < s <= 8 or not HEAP <= w < FRESH + FRESH_SIZE else None    # (16 times an address wraps round)
            if found:
                self.mended += 1
                self.indices.add(found[0])
                self.patches[found[0]] = small = (w >> 3) % 3 * (4 if s < 0 else 1)
                self.changed = True
                if found[0][0] == "m":
                    self.patch(found[0][1], 4, small)
                uc.reg_write(reg, v - (w - small) * s & 0xFFFFFFFF)
                return True
        return False

    def missing(self):
        """The address may be made of a call's result that says there is no such thing (-1, as a short too), or of a count that has just gone up by
        one (another thing at the end of an array): next time that is a small number."""
        log = self.e.log(max(0, self.e.z.n - 24))
        for i, (w, a, z, x) in enumerate(log):
            key = ("m", a, 4)
            if w and z == 4 and x > 0x1000 and self.may_change(a) and key not in self.indices and (0, a, 4, x - 1) in [(int(p[0]), *p[1:]) for p in log[:i]] and (
                    not self.was_set(a, 4, self.e.z.n - len(log) + i)):
                self.indices.add(key)
                self.patches[key], self.changed = len(self.patches) % 3, True
                return False
        none = [c for c, x in zip(self.calls, self.results) if x in (0xFFFFFFFF, 0xFFFF) and ("c", c.key, "r0") not in self.patches and not c.this]
        for c in none:
            if c.target == none[-1].target:                                    # (one is asked for several names in a row)
                self.indices.add(("c", c.key, "r0"))
                self.patches["c", c.key, "r0"], self.changed = len(self.patches) % 3, self.changed or "none"
        return False

    def function(self, v):
        """The code calls v, which is no function's address: the place it came from gets the address of a made-up function."""
        if not self.mend or self.nfuncs >= 200:
            return None
        found = self.origin(v, 0)
        if not found:
            return None
        new = FUNCS + 16 * self.nfuncs
        self.nfuncs += 1
        self.patches[found[0]], self.changed = new, True
        if found[0][0] == "m":
            self.patch(found[0][1], 4, new)
        return new

    def number(self):
        """The run compared words as floats that are no usual ones (small integers, -1): the places they came from get floats."""
        z = self.e.z
        for i in range(z.nodd):
            v, pos = z.odd[2 * i], z.odd[2 * i + 1]
            for k, a, n, w in reversed(self.e.log(max(0, pos - 200), pos)):
                if k == 0 and n == 4 and w == v and not STACK <= a < SP and not TEXT <= a < DATA:
                    key = ("k", (a - SP) // 4) if SP <= a < SP + 64 else ("m", a, 4)
                    if key not in self.patches:
                        self.patches[key], self.changed = self.world.number(a), True
                    break
            else:
                for j, w in enumerate(self.floats):
                    if w == v and ("s", j) not in self.patches:
                        self.patches["s", j], self.changed = self.world.number(j), True

    def align(self, n):
        """Access n was one of a word between two words: a small number read before it (where in an object the link of a list is) becomes four times that"""
        *log, (_, a, z, _) = self.e.log(max(0, n - 60), n + 1)
        if z >= 4 and a & 3 and valid(a & ~3):
            for w, b, z, x in reversed(log):
                if not w and z == 4 and x < 0x400 and x & 3 and (a - x & 3 == 0 or a + x & 3 == 0) and self.may_change(b) and not STACK <= b < SP:
                    key = ("k", (b - SP) // 4) if SP <= b < SP + 64 else ("m", b, 4)
                    if key not in self.narrow:
                        self.patches[key], self.changed = 4 * x, True
                        break

    # ---------------------------------------------------------------- running
    def go(self, pc, until, limit, inner):
        """'ok', ('call', address), or why it stopped"""
        e, z, stops, self.mended = self.e, self.e.z, 0, 0
        z.stop_at, z.inner = z.n + (300000 if REAL else 30000) if inner else 0, inner
        while True:
            st = e.start(pc, limit)
            if st == 0:
                if z.svc:
                    z.svc = 0
                    return "bad instruction"
                return "too long"
            if st in (UC_ERR_WRITE_UNMAPPED, UC_ERR_WRITE_PROT) and z.n:
                q = e.entries[z.n - 1]                                         # the hook may have seen a write that the memory did not
                if q.info & 0x100 and (q.addr <= z.fault_addr < q.addr + (q.info & 15) if st == UC_ERR_WRITE_UNMAPPED else TEXT <= q.addr < DATA):
                    z.n -= 1
                    z.wild = 0 if z.wild > z.n else z.wild
            at, flags = self.where.read()
            t = flags >> 5 & 1
            if st in (UC_ERR_READ_UNMAPPED, UC_ERR_WRITE_UNMAPPED) and self.fetch(z.fault_addr, z.fault_size):
                pc = at | t                                                    # (that does not count: the next run has it from the beginning)
                continue
            stops += 1
            self.stops += 1
            if stops > (60 if inner else 700) or self.stops > 2500 or z.full:
                return "too many stops"
            if st in (UC_ERR_READ_UNMAPPED, UC_ERR_WRITE_UNMAPPED) and valid(z.fault_addr) and self.more(z.fault_addr, z.fault_size):
                pc = at | t                                                    # (far inside a big object)
                continue
            if st in (UC_ERR_READ_UNMAPPED, UC_ERR_WRITE_UNMAPPED, UC_ERR_WRITE_PROT):
                if inner and (self.mended >= 16 or self.fresh > 400) or not self.repair(at, t):     # (the function itself is to have some left)
                    if not inner:
                        self.wild, self.wild_at = self.wild + 1, self.wild_at or z.n + 1
                    if self.wild > 40 or not self.more(z.fault_addr, z.fault_size):
                        return "wild pointers"
                pc = at | t
                continue
            if st in (UC_ERR_FETCH_PROT, UC_ERR_FETCH_UNMAPPED):
                if at == until:
                    return "ok"
                if not inner:
                    f = next((f for lo, hi, _, f in self.back if f and lo <= z.here < hi), self.now)
                    if f.start < at < f.end:                                   # a jump table's address inside the function
                        pc = self.copies[f.start][0] + at - f.start
                        continue
                    return ("call", at)
                if TEXT <= at < RO:
                    pc = at + DELTA | t
                    continue
                self.unknown()
                pc = self.uc.reg_read(UC_ARM_REG_LR)
                if pc == until:
                    return "ok"
                continue
            return "error %d" % st

    def bool(self, a):
        s = self.sigs.get(a)
        return bool(s) and s["ret"] == "i" and s.get("bool", False)

    def truth(self, c):
        """is the result of this call a yes or no"""
        return c.known and self.bool(c.target) or self.result_use(c.at) == "bool"

    def gives(self, c):
        """[('r0' or 's0', the value)] that call c gave back and the code after it can make use of"""
        s = self.sigs.get(c.target) if c.known else None
        if c.this or s and s["ret"] in "vd":
            return ()
        return (("s0", c.res[2]),) if s and s["ret"] == "f" else (("r0", c.res[0]),)

    def small(self, a):
        """does our definition of the function at a give back a byte (a bool)"""
        s = self.sigs.get(a)
        return bool(s) and s["ret"] == "i" and s["rw"] == 1

    def fit(self, a, v):
        """the made-up result v of the function at a: a number that it can give"""
        lim, s = self.limits(a), (v ^ 0x80000000) - 0x80000000
        return v if lim is None or lim[0] <= s <= lim[1] else lim[0] + v % (lim[1] - lim[0] + 1) & 0xFFFFFFFF

    def unknown(self):
        """a call of something made up: made-up results, nothing left in the registers a call may change"""
        n = self.n_made = self.n_made + 1
        w = self.world
        self.made.write([w.result(n, "r0"), w.result(n, "r1"), UNSET | 2, UNSET | 3, UNSET | 12, w.result(n, "s0")] + [UNSET | 0x100 | i for i in range(1, 16)])

    def run(self, *what):
        """One run, see once(). Each page of the running game that has to be brought in stops the code and gives it a new count of instructions: then once more, with all pages there"""
        while True:
            had = len(self.chunks)
            r = self.once(*what)
            if len(self.chunks) == had or self.changed or self.at_call:        # (changed: whoever wants the run mended makes it again)
                return r
            self.restore()

    def once(self, f, inputs, patches, expand=(), mend=True, other=None):
        """One run of function f. patches: {('m', address, size) | ('r'|'s'|'k', i) | ('c', (place, how manieth), 'r0'|'s0') | ('w', the same, address):
        value}, the last two what a call gives back and what it leaves in a local or an object; grows by the repairs.
        expand: functions whose code our text has inside this one. other: (n, {'r2' | 's0' | 'k1': value}): call n gets these values instead, and the
        run ends after it."""
        uc, e, g = self.uc, self.e, self.g
        z = e.z
        regs, floats, stack = inputs
        self.patches, self.mend, self.changed = patches, mend, False
        self.calls, self.results, self.wild, self.wild_at, self.stops, self.now, self.denied = [], [], 0, 0, 0, f, None
        self.mapped, self.n_made = set(self.lazy), 0
        self.fresh = sum(1 for v in patches.values() if FRESH <= v < FRESH + FRESH_SIZE and v & 0xFFF == 0x110)
        self.nfuncs = sum(1 for v in patches.values() if FUNCS <= v < FUNCS + 0x10000)
        entry = self.copy(f)
        for a in (*expand, *self.inside):
            self.copy(g.fn(a))
        e.begin(self.used)
        regs = [patches.get(("r", i), v) for i, v in enumerate(regs)]
        floats = [patches.get(("s", i), v) for i, v in enumerate(floats)]
        stack = [patches.get(("k", i), v) for i, v in enumerate(stack)]
        self.entry, self.floats = regs, floats
        uc.mem_write(SP - len(self.blank), self.blank + struct.pack("<16I", *stack))
        uc.mem_write(NEXT, struct.pack("<I", BLOCKS))
        own, called = self.LIMIT * (10 if REAL else 1), self.CALLEE * (5000 if self.at_call else 50 if REAL else 1)
        for k, v in list(patches.items()):
            if k[0] == "m":
                self.patch(k[1], k[2], v)
        uc.reg_write(UC_ARM_REG_CPSR, 0x10)                                     # first: every mode has its own sp and lr
        self.first.write(regs + [UNSET | i for i in range(4, 13)] + [SP, RET] + floats + [UNSET | 0x100 | i for i in range(16, 32)] + [0x03000000, self.world.tls])
        left, pc, status, often, put, legs = {}, entry, None, {}, {}, 1
        for k, v in patches.items():
            if k[0] == "w":
                put.setdefault(k[1], []).append((k[2], v))
        while True:
            s = self.go(pc, RET, own, False)
            if not isinstance(s, tuple):
                status = s
                break
            at = s[1]
            v = self.args.read()
            sp, lr, t = v[20], v[21], v[22] >> 5 & 1
            to = g.canon(at)
            if to in expand or to in self.inside and not is_call(g.word(self.place(z.here))):
                pc, legs = self.copies[to][0], legs + 1
                continue
            known = TEXT <= at < RO
            helper = known and to in g.helper
            if known and at < LIBRARY and to not in self.refs and not helper:
                if at == to and not t:
                    helper = True                                              # ARM code of the library: runs, is no call of the source
                else:
                    pc = self.copy_raw(to) | 1
                    continue
            if not known and not FUNCS <= at < FUNCS + 0x10000:
                new = self.function(at | t)
                if new:
                    at, to, t = new, new, 0
                elif at < 0x1000 or at & 3 or t:
                    status = "calls no function"
                    break
            c = None
            if not helper:
                if len(self.calls) >= self.CALLS:
                    status = "too many calls"
                    break
                c = Call()
                c.target, c.at, c.known, c.r, c.s, c.sp, c.tail = to if known else at, self.place(z.here), known, v[:4], v[4:20], sp, lr == RET
                try:
                    c.stack = struct.unpack("<16I", uc.mem_read(sp, 64))
                except UcError:                                                # (its own sp has gone astray)
                    status = "wild pointers"
                    break
                c.unset = {k for k, x in left.items() if (c.r if k[0] == "r" else c.s)[int(k[1:])] == x and not z.set >> (int(k[1:]) + 16 * (k[0] == "s")) & 1}
                c.log0, c.log1, c.cut, c.marks = z.n, z.n, "", e.marks()
                c.key = c.at, often.get(c.at, 0)
                often[c.at] = c.key[1] + 1
                self.calls.append(c)
                z.calls = len(self.calls)
                if known and g.stops(to):                                      # (a check that failed: what the code after it does never happens)
                    c.res, c.made, c.this, status = (0,) * 5, False, False, "the game stops itself"
                    break
            if c and self.at_call:
                self.at_call(c)
            made, this = self.n_made, bool(c) and (to in g.this or known and constructor(g, c.at))
            if c and other and len(self.calls) - 1 == other[0]:
                for l, x in other[1].items():
                    i = int(l[1:])
                    uc.mem_write(sp + 4 * i, struct.pack("<I", x)) if l[0] == "k" else uc.reg_write((R if l[0] == "r" else S)[i], x)
            from_, marks = z.n, e.marks()
            if known:
                keep = self.keep.read()
                uc.reg_write(UC_ARM_REG_LR, BACK)
                s = self.go(at + DELTA | t, BACK, 60000 if helper else called, True)
                if s == "ok" and not helper and self.keep.read()[3:11] != keep[3:11]:
                    s = "its frame"                                            # it comes back with other r4 to r11: something wrote over what it had put aside
                if s != "ok":
                    if helper:
                        status = "the helper " + g.name(at)
                        break
                    self.keep.write(keep)                                      # (all registers: the game's compiler knows which ones a call leaves alone)
                    c.cut = s
                    this = this or g.constructs(to)
                    self.n_made += 1
                    r0 = self.world.result(self.n_made, "r0")
                    uc.reg_write(R[0], c.r[0] if this else r0 & 1 if self.small(to) else r0)
                uc.reg_write(UC_ARM_REG_CPSR, uc.reg_read(UC_ARM_REG_CPSR) & ~0x20)
                if helper:                                                     # (what a helper gives is as if the function had calculated it)
                    z.set |= 0x10003
                    if g.helper.get(to) == COPY:
                        e.copied(from_, *v[:3])
                e.called(g.helper.get(to) in (L2F, UL2F))
            else:
                self.unknown()
                e.called()
            if any(marks):                                                     # (what the called function leaves alone is still the function's own)
                for i, (x, y) in enumerate(zip(v, self.gave.read())):
                    if marks[i] and x == y and known and not g.sets(to) >> (i if i < 4 else i + 12) & 1:
                        (z.rt if i < 4 else z.st)[i if i < 4 else i - 4] = marks[i]
            if c:
                if known and self.bool(to):
                    uc.reg_write(R[0], int(uc.reg_read(R[0]) & 255 != 0))
                elif not known or c.cut and not this:                          # a made-up result: of the kind the code after the call makes use of
                    use = self.result_use(c.at)
                    if use == "bool":
                        uc.reg_write(R[0], self.world.result(self.n_made, "bool"))
                    elif use == "address" and uc.reg_read(R[0]) == 1:
                        uc.reg_write(R[0], self.world.result(self.n_made, "address"))
                s = self.sigs.get(c.target) if known else None
                if 0 < uc.reg_read(S[0]) & 0x7FFFFFFF < 0x800000 and not (s and s["ret"] == "d"):
                    uc.reg_write(S[0], 0)                                      # a small integer as a float: the emulated x87 makes it 0
                for reg, key in ((R[0], ("c", c.key, "r0")), (S[0], ("c", c.key, "s0"))):
                    if key in patches and not (this and key[2] == "r0") and not (to in NEW and patches[key] and key[2] == "r0"):
                        uc.reg_write(reg, patches[key])
                if known and (c.cut or ("c", c.key, "r0") in patches) and not this:
                    uc.reg_write(R[0], self.fit(to, uc.reg_read(R[0])))
                for a, x in put.get(c.key, ()):                                # what it was to leave in a local or an object
                    if z.n < z.cap - 1 and self.there(a):
                        uc.mem_write(a, struct.pack("<I", x))
                        self.touched |= {a & ~0xFFF, a + 3 & ~0xFFF}
                        q = e.entries[z.n]
                        q.addr, q.lo, q.hi, q.info = a, x, 0, 0x104
                        z.n += 1
                q = self.gave.read()
                for i in range(3):
                    if q[4 + i] == 0x7FC00000 != v[4 + i]:                     # (no number: ours has another one when it does by itself what that function does)
                        z.st[i] = 1
                c.this = this
                c.res, c.log1, c.made = (q[0], q[1], q[4], q[5], q[6]), z.n, self.n_made > made or bool(c.cut)
                if other and len(self.calls) - 1 == other[0]:
                    status = "the other call"
                    break
                self.results.append(q[0])
                left, z.set = {"r%d" % i: q[i] for i in (1, 2, 3)}, z.set & ~g.sets(to) if known else 0         # (what the function had set, and this one leaves alone, is still its own)
                left.update({"s%d" % i: q[4 + i] for i in range(1, 16)})
                if s and s["ret"] not in "fd":
                    left["s0"] = q[4]
            if lr == RET:
                status = "ok"
                break
            pc = lr
        self.used = (self.next_copy - COPIES) >> 2
        if z.full and status == "ok":                                          # (the list of accesses has an end: what came after it is not in it)
            status = "too many accesses"
        r = Run()
        r.status, r.calls, r.patches, r.log, r.astray = status, self.calls, patches, e.log, None
        r.most = own * legs                                                    # instructions that its own code may have run
        r.nan, r.nan_calls, r.shift, r.wild = z.nan, z.nan_calls, z.shift, min((x for x in (self.wild_at, z.wild) if x), default=0)      # (0 or when it was, as in hooks.c)
        v = self.gave.read()
        r.r, r.s = [self.real(x) for x in v[:2]], v[4:7]
        last = self.sigs.get(self.calls[-1].target) if self.calls and self.calls[-1].known else None
        r.own_s = [bool(z.set >> 16 + i & 1 or i == 0 and last and last["ret"] == "f") for i in range(3)]      # has it set s0, s1, s2 itself, or the
        r.own_r, r.marks = (bool(z.set & 1), bool(z.set & 2)), e.marks()                                         # function that it called last
        r.bits = int.from_bytes(bytes(memoryview(e.seen)[:self.used]), "little")
        if mend and z.nodd:
            self.number()
        if mend and z.wild:
            self.align(z.wild - 1)
        r.touched = {p for p in self.touched | e.written() if not TEXT <= p < DATA and not STACK <= p < STACK + STACK_SIZE}
        return r

    def astray(self, run):
        """When did this run, the last one, begin to do what cannot be: the function uses an address that is not there on the 3DS, or not a word's (the game would have
        crashed), or a place on the stack above its own arguments (an index far beyond a local array). 0, or the number of the access, from 1"""
        if run.astray is None:
            run.astray, i = 0, 0
            for a, b in [(c.log0, c.log1) for c in run.calls] + [(self.e.z.n, 0)]:
                run.astray = run.astray or self.e.odd(i, a, SP + 64, STACK + STACK_SIZE)
                i = max(i, b)
            run.astray = min((x for x in (run.wild, run.astray) if x), default=0)
        return run.astray

    def was_set(self, a, size, upto):
        """has anything been written there in the first `upto` accesses"""
        return self.e.last(a, size, upto) >= 0
