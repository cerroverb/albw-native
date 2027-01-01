"""A thin, fast way to Unicorn: C functions as hooks (hooks.c), registers in blocks, stops as numbers instead of exceptions."""
from unicorn.unicorn_py3 import unicorn as binding
import ctypes as C
import hashlib
import os
import struct
import subprocess
import sys
from unicorn import UC_HOOK_BLOCK, UcError

lib = binding.uclib
ENT, EV = struct.Struct("<4I"), struct.Struct("<8I")


class Ent(C.Structure):
    _fields_ = [("addr", C.c_uint32), ("lo", C.c_uint32), ("hi", C.c_uint32), ("info", C.c_uint32)]


class Op(C.Structure):
    _fields_ = [("kind", C.c_uint8), ("reg", C.c_uint8), ("shift", C.c_uint8), ("by_reg", C.c_uint8), ("v", C.c_uint32)]


class Spec(C.Structure):
    _fields_ = [("at", C.c_uint32), ("cond", C.c_uint8), ("setter", C.c_uint8), ("pad", C.c_uint8 * 2), ("a", Op), ("b", Op)]


class Event(C.Structure):
    _fields_ = [(n, C.c_uint32) for n in ("at", "out", "spec", "last", "a", "b", "log", "calls")]


class State(C.Structure):
    _fields_ = [(n, C.c_uint32) for n in ("n", "cap", "fault_addr", "fault_size", "nan", "last", "last_a", "last_b", "last_log", "last_calls",
                                          "calls", "nev", "evcap", "here", "npages", "pagecap", "svc", "full", "nodd", "stop_at", "inner", "wild", "shift", "nan_calls",
                                          "set", "act", "pos", "nmem", "gen", "nval")] + [("odd", C.c_uint32 * 64)] + [
        ("log", C.POINTER(Ent)), ("ev", C.POINTER(Event)), ("spec", C.POINTER(Spec)), ("index", C.POINTER(C.c_uint32)), ("fload", C.POINTER(C.c_uint8)), ("count", C.POINTER(C.c_uint8)),
        ("writes", C.POINTER(C.c_uint32)), ("does", C.POINTER(C.c_uint32)), ("val", C.POINTER(C.c_uint32)), ("tag", C.POINTER(C.c_uint32)), ("mkey", C.POINTER(C.c_uint32)),
        ("mtag", C.POINTER(C.c_uint32)), ("rt", C.c_uint8 * 16), ("st", C.c_uint8 * 32), ("seen", C.POINTER(C.c_uint8)),
        ("pagemap", C.POINTER(C.c_uint8)), ("pages", C.POINTER(C.c_uint32)), ("base", C.c_uint32), ("size", C.c_uint32),
        ("reg_read", C.c_void_p), ("reg_write", C.c_void_p), ("stop", C.c_void_p), ("cpsr", C.c_int), ("r", C.c_int * 16), ("s", C.c_int * 32), ("d", C.c_int * 16),
        ("quiet", C.c_uint32), ("real", C.c_void_p), ("ran", C.c_void_p), ("blocks", C.POINTER(C.c_uint32)), ("nblocks", C.c_uint32), ("blockcap", C.c_uint32), ("ran_at", C.c_uint32)]


def built(where, name, flags):
    """the path of a compiled C file of this folder, in the folder `where`, under a name that says which text it is of"""
    src = os.path.join(os.path.dirname(os.path.abspath(__file__)), name)
    with open(src, "rb") as f:
        out = os.path.join(where, "%s-%s.o" % (name[:-2], hashlib.sha1(f.read() + " ".join(flags).encode()).hexdigest()[:12]))
    if not os.path.exists(out):
        tmp = out + ".%d" % os.getpid()
        subprocess.run(["clang", *flags, "-w", "-o", tmp, src], check=True)
        os.replace(tmp, out)
    return out


def load(where):
    """the compiled hooks"""
    return C.CDLL(built(where, "hooks.c", ["-O2", "-shared", "-fPIC"]))


def no_dumps():
    """The emulator crashes now and then, which the checker notices: no file with this process's memory for it (2 GB each time under WSL)"""
    if sys.platform == "linux":
        C.CDLL(None).prctl(4, 0, 0, 0, 0)                                      # PR_SET_DUMPABLE


def clib(where):
    """the C library's functions for the emulated PC"""
    return built(where, "clib.c", ["--target=i686-linux-gnu", "-msse2", "-mfpmath=sse", "-O1", "-fno-pic", "-ffreestanding", "-fno-builtin", "-fno-stack-protector", "-c"])


class Regs:
    """a fixed list of 32-bit registers, read and written together"""

    def __init__(self, uc, ids):
        n = self.n = len(ids)
        self.uch, self.ids = uc._uch, (C.c_int * n)(*ids)
        self.buf = (C.c_uint64 * n)()
        self.ptr = (C.c_void_p * n)(*[C.addressof(self.buf) + 8 * i for i in range(n)])

    def read(self):
        lib.uc_reg_read_batch(self.uch, self.ids, self.ptr, self.n)
        return [v & 0xFFFFFFFF for v in self.buf]

    def write(self, values):
        self.buf[:] = values
        lib.uc_reg_write_batch(self.uch, self.ids, self.ptr, self.n)


class Engine:
    """one emulated processor with its hooks' notes"""

    def __init__(self, uc, hk, copies=0, size=0, events=0, entries=1 << 18):
        self.uc, self.hk, self.uch, self.ran = uc, hk, uc._uch, None
        z = self.z = State()
        self.entries, self.evs = (Ent * entries)(), (Event * max(1, events))()
        self.index, self.seen, self.fload = (C.c_uint32 * (size // 4 + 1))(), (C.c_uint8 * (size // 4 + 1))(), (C.c_uint8 * (size // 4 + 1))()
        self.specs, self.pagemap, self.pages = (Spec * 60000)(), (C.c_uint8 * (1 << 17))(), (C.c_uint32 * (1 << 20))()          # (room for every page there is)
        z.cap, z.log, z.evcap, z.ev = entries, self.entries, events, self.evs
        self.count, self.writes, self.does = (C.c_uint8 * (size // 4 + 1))(), (C.c_uint32 * (size // 4 + 1))(), (C.c_uint32 * (size // 4 + 1))()
        self.tables = [(C.c_uint32 * 65536)() for _ in range(4)]
        z.fload, z.count, z.writes, z.does, (z.val, z.tag, z.mkey, z.mtag) = self.fload, self.count, self.writes, self.does, self.tables
        z.index, z.seen, z.spec, z.pagemap, z.pages, z.pagecap = self.index, self.seen, self.specs, self.pagemap, self.pages, 1 << 20
        z.base, z.size = copies, size
        z.reg_read, z.reg_write, z.stop = (C.cast(f, C.c_void_p).value for f in (lib.uc_reg_read, lib.uc_reg_write, lib.uc_emu_stop))
        self.nspec, self.logv = 0, memoryview(self.entries).cast("B")
        self.evv = memoryview(self.evs).cast("B")
        self.args = [C.c_uint64(0xFFFFFF00), C.c_uint64(0)]
        self.zr, self.zw = (Ent * 60000)(), (Ent * 60000)()
        self.zrv, self.zwv = memoryview(self.zr).cast("B"), memoryview(self.zw).cast("B")
        self.nr, self.nw = C.c_uint32(), C.c_uint32()

    def hook(self, kind, name, begin, end):
        """-> its number, for unhook"""
        h = C.c_size_t()
        st = lib.uc_hook_add(self.uch, C.byref(h), kind, C.cast(getattr(self.hk, name), C.c_void_p), C.byref(self.z), C.c_uint64(begin), C.c_uint64(end))
        if st:
            raise UcError(st)
        return h

    def unhook(self, h):
        lib.uc_hook_del(self.uch, h)

    def running(self, bits):
        """the pages of the running game's memory, one bit for each, or None"""
        self.bits = (C.c_uint8 * len(bits)).from_buffer_copy(bits) if bits else None
        self.z.real = C.addressof(self.bits) if bits else None

    def watch_blocks(self, at=0, size=0, first=0):
        """from now on: which blocks of the code at `at` run, that of the program from `first` on; without a size: no more"""
        if size and not self.ran:
            self.ran, self.blocked = (C.c_uint8 * (size // 4))(), (C.c_uint32 * 200000)()
            self.z.blocks, self.z.blockcap, self.z.ran_at = self.blocked, len(self.blocked), at
            self.hook(UC_HOOK_BLOCK, "hk_block", at, at + size - 1)
        self.first = first
        self.blocks()
        self.z.ran = C.addressof(self.ran) if size else None

    def blocks(self):
        """the addresses in the program of the blocks that have run since this was asked last"""
        some = self.blocked[:self.z.nblocks] if self.ran else []
        for i in some:
            self.ran[i] = 0
        self.z.nblocks = 0
        return [self.first + 4 * i for i in some]

    def begin(self, slots=0):
        self.hk.begin(C.byref(self.z), C.c_uint32(slots))

    def start(self, pc, count):
        """runs; -> Unicorn's error number (0: the count ran out or something stopped it)"""
        return lib.uc_emu_start(self.uch, C.c_uint64(pc), self.args[0], self.args[1], C.c_size_t(count))

    def log(self, i=0, j=None):
        """[(written, address, size, value)] of the accesses i..j"""
        j = self.z.n if j is None else min(j, self.z.n)
        return [(w >> 8 & 1, a, w & 15, lo | hi << 32) for a, lo, hi, w in ENT.iter_unpack(self.logv[16 * i:16 * j])]

    def places(self, i=0, j=None):
        """[word of the copies that did it, -1 for a called function's] of the accesses i..j"""
        j = self.z.n if j is None else min(j, self.z.n)
        return [(w >> 9) - 1 for _, _, _, w in ENT.iter_unpack(self.logv[16 * i:16 * j])]

    def loads(self):
        """[(word of the copies, address, size, value)] of what the function's own code read that the run had not written before"""
        out, wrote = [], set()
        for a, lo, hi, w in ENT.iter_unpack(self.logv[:16 * self.z.n]):
            if w >> 8 & 1:
                wrote.add(a & ~3)
            elif w >> 9 and a & ~3 not in wrote:
                out.append(((w >> 9) - 1, a, w & 15, lo | hi << 32))
        return out

    def noted(self, v):
        """has the function moved this word from a float register to another one"""
        return self.hk.noted(C.byref(self.z), C.c_uint32(v))

    def marks(self):
        """for r0 to r3 and s0 to s15: 1 if they hold a float that the function under test has calculated, 2 something that has come out of a float register"""
        return [*self.z.rt[:4], *self.z.st[:16]]

    def called(self, floats=False):
        """a call has come back, of a function of the game or a helper (floats: one that makes a float)"""
        self.hk.called(C.byref(self.z), C.c_uint32(3 if floats else 0))

    def copied(self, i, to, at, n):
        """a helper has copied n bytes, in the accesses from number i on: what is known of the words goes with them"""
        self.hk.copied(C.byref(self.z), C.c_uint32(i), C.c_uint32(to), C.c_uint32(at), C.c_uint32(n))

    def last(self, a, n, j):
        """which of the first j accesses was the last one that wrote one of the n bytes at address a; -1: none"""
        return self.hk.last(C.byref(self.z), C.c_uint32(a), C.c_uint32(n), C.c_uint32(j))

    def odd(self, i, j, lo, hi):
        """the first of the accesses i..j, counted from 1, to a place that is none or none of a word, or between the addresses lo and hi; 0: there is none"""
        return self.hk.strange(C.byref(self.z), C.c_uint32(i), C.c_uint32(j), C.c_uint32(lo), C.c_uint32(hi))

    def crosses(self, i, j, lo, hi, places):
        """the first of the accesses i..j between the addresses lo and hi that begins before one of these places and ends behind it; -1: there is none"""
        return self.hk.crosses(C.byref(self.z), C.c_uint32(i), C.c_uint32(j), C.c_uint32(lo), C.c_uint32(hi), (C.c_uint32 * len(places))(*places), C.c_uint32(len(places)))

    def marks_at(self, a, j):
        """the same for the word at address a, as it stands there after the first j accesses"""
        return self.hk.marks_at(C.byref(self.z), C.c_uint32(a), C.c_uint32(j))

    def events(self):
        return list(EV.iter_unpack(self.evv[:32 * self.z.nev]))

    def written(self):
        return set(self.pages[:self.z.npages])

    def frame(self, j, lo, hi):
        """(the bytes in the stack from lo to hi after the first j accesses, 1 for each that has been written)"""
        val, known = C.create_string_buffer(hi - lo), C.create_string_buffer(hi - lo)
        self.hk.frame(C.byref(self.z), C.c_uint32(j), C.c_uint32(lo), C.c_uint32(hi), val, known)
        return val.raw, known.raw

    def effects(self, i, j, lo, sp):
        """([(address of a word, its value, 0, which of its bytes)] that a called function read, what it wrote); None: too much"""
        if not self.hk.effects(C.byref(self.z), C.c_uint32(i), C.c_uint32(j), C.c_uint32(lo), C.c_uint32(sp), self.zr, self.zw, C.c_uint32(60000), C.byref(self.nr), C.byref(self.nw)):
            return None
        return (list(ENT.iter_unpack(self.zrv[:16 * self.nr.value])), list(ENT.iter_unpack(self.zwv[:16 * self.nw.value])))
