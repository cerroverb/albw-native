"""Made-up memory. The contents of a page depend on the seed and its address only, so every run and both sides see the same."""
import glob
import hashlib
import multiprocessing
import os
import random
import struct
import zlib
from .program import DATA, DATA_END, IMAGE_END, TEXT

HEAP, HEAP_SIZE = 0x10000000, 0x200000          # objects, one to a page
FRESH, FRESH_SIZE = 0x11000000, 0x400000         # objects for values that turn out to be used as addresses
FUNCS = 0x13000000                              # addresses of made-up functions
TLS, PAGE = 0x0F100000, 0x1000
SHARED, SHARED_SIZE = 0x1FF80000, 0x2000        # what the 3DS shows all programs (the 3D slider at 1FF81080): zeros, and only on the game's side
FLOATS = (0.5, 1.0, 2.0, -1.0, 0.25, 10.0, 0.1, 3.0, -2.5, 100.0)


def worlds(seeds, image, regions, cache):
    """the worlds 0..seeds-1 with these regions made (4 s each, side by side), kept in the folder `cache`"""
    out, own = [World(i, image) for i in range(seeds)], hashlib.sha1(open(__file__, "rb").read() + bytes(image)).hexdigest()[:12]
    path, size = lambda w: "%s/world%d-%s.bin" % (cache, w.seed, own), sum(n for _, n in regions)
    todo = [multiprocessing.get_context("fork").Process(target=w.keep, args=(regions, path(w))) for w in out
            if not os.path.exists(path(w)) or os.path.getsize(path(w)) != size]
    for q in todo:
        q.start()
    for q in todo:
        q.join()
    for w in out:
        with open(path(w), "rb") as f:
            for a, n in regions:
                w.regions[a, n] = f.read(n)
    return out


def fbits(x):
    return struct.unpack("<I", struct.pack("<f", x))[0]


def flt(w):
    return struct.unpack("<f", struct.pack("<I", w & 0xFFFFFFFF))[0]


class World:
    real, bits, tls = frozenset(), None, TLS                                   # the running game's memory: its pages, one bit for each, the thread's block (live.py)
    MOODS = ((45, 20, 27, 5, 24, 4), (30, 35, 25, 5, 28, 4), (15, 25, 30, 15, 26, 4), (20, 10, 25, 5, 47, 3))

    def __init__(self, seed, image):
        self.seed, self.image, self.pages, self.regions = seed, image, {}, {}
        self.mood = self.MOODS[seed % 4]

    def keep(self, regions, path):
        """makes these regions and writes them to a file, in place of the one of an older image"""
        d = b"".join(self.region(a, n) for a, n in regions)
        for old in glob.glob(path.rsplit("-", 1)[0] + "-*.bin"):
            os.remove(old)
        with open(path + ".%d" % os.getpid(), "wb") as f:
            f.write(d)
        os.replace(path + ".%d" % os.getpid(), path)

    def region(self, a, n):
        got = self.regions.get((a, n))
        if got is None:
            got = b"".join(self.page(p) for p in range(a, a + n, PAGE))
            self.regions[a, n] = got
        return got

    def page(self, p):
        got = self.pages.get(p)
        if got is None:
            for (a, n), whole in self.regions.items():
                if a <= p < a + n:
                    got = self.pages[p] = whole[p - a:p - a + PAGE]
                    return got
            if not (DATA <= p < IMAGE_END or HEAP <= p < FRESH + FRESH_SIZE or p == TLS):
                p = 0xE0000000 | (p >> 12) * 2654435761 >> 7 & 0x3F000         # one of 64 pages: where nothing should be
                got = self.pages.get(p)
            if got is None:
                got = self.pages[p] = self.make(p)
        return got

    def make(self, p):
        if DATA <= p < IMAGE_END and p < DATA_END:
            raw = self.image[p - TEXT:p - TEXT + PAGE]
            n = max(0, min(PAGE, DATA_END - p))
            if n == PAGE:
                return raw
        else:
            raw, n = b"", 0
        r = random.Random(self.seed << 32 | p)
        ptr, zero, small, byte, real, minus = self.mood
        kinds = r.choices("pzsbfm", self.mood, k=PAGE // 4)
        out = []
        for k in kinds:
            if k == "z":
                out.append(0)
            elif k == "p":
                out.append(HEAP + r.randrange(HEAP_SIZE // PAGE) * PAGE + r.randrange(16) * 16)
            elif k == "s":
                out.append(r.choice((0, 1, 1, 2, 3, 5)))
            elif k == "b":
                out.append(r.randrange(256))
            elif k == "f":
                out.append(fbits(r.choice(FLOATS) if r.random() < 0.4 else round(r.uniform(-40, 40), 3)))
            else:
                out.append(0xFFFFFFFF)
        return raw[:n] + struct.pack("<1024I", *out)[n:]

    def number(self, key):
        """a usual float"""
        r = random.Random(self.seed << 40 | key)
        return fbits(r.choice(FLOATS) if r.random() < 0.4 else round(r.uniform(-40, 40), 3))

    def result(self, n, which):
        """what a call that cannot run gives back"""
        h = zlib.crc32(b"%d %d %s" % (self.seed, n, which.encode()))
        if which == "s0":
            return fbits((0.0, 1.0, 0.5, -1.0, 2.5, 7.25, -3.5, 12.0)[h % 8])
        k = h % 100
        if which == "bool":
            return k & 1
        if which == "address":
            k = k % 50
        return HEAP + (h >> 7) % (HEAP_SIZE // PAGE) * PAGE + 0x10 if k < 45 else k & 1

    def entry(self, usa, sig):
        """registers r0-r3, s0-s15 and stack words for a call of the function"""
        r = random.Random(self.seed << 32 | usa)
        kind, bools = {}, set()
        for i, p in enumerate(sig["p"] if sig else ()):
            for l in p[6]:
                kind[l] = p
                if i in sig.get("bools", ()):
                    bools.add(l)
        def word(l, i):
            p = kind.get(l)
            ptr = HEAP + r.randrange(HEAP_SIZE // PAGE) * PAGE
            k = r.randrange(100)
            if p and p[0] == "f":
                return fbits(r.choice(FLOATS) if k < 40 else round(r.uniform(-20, 20), 2))
            if p and p[2]:
                return k % 2 if k < 70 or l in bools else k % 7
            if l == "r0":
                return ptr if k < 95 else k % 5
            return ptr if k < 50 else k % 2 if k < 75 else k % 12 if k < 92 else fbits(round(r.uniform(-20, 20), 2))
        regs = [word("r%d" % i, i) for i in range(4)]
        fl = [fbits(r.choice(FLOATS) if r.random() < 0.3 else round(r.uniform(-20, 20), 2)) for i in range(16)]
        return regs, fl, [word("k%d" % i, i) for i in range(16)]
