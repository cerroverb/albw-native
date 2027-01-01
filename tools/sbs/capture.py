#!/usr/bin/env python3
"""Takes the memory of the running game for tools/side_by_side.py --live, each time one of these functions is called:

  python3 tools/sbs/capture.py PID FOLDER 001EA96C[:EVERY[:MOST]] ...    EVERY: every how manieth call (1); MOST: at most how many (20)

PID is the game, the 32-bit Linux build (build/albw), started by hand or by tools/route_gate.py; needs gdb and the right to debug it (the same user with
kernel.yama.ptrace_scope 0, or root). It stops for about half a second each time and goes on when all are taken. A FOLDER that is there already grows.
What is in it is the game's memory: it stays on this computer, like build/."""
import array
import hashlib
import json
import os
import re
import struct
import sys

ZERO = bytes(4096)


def names(program):
    """{the name of a function of the game or of a constant in its code: its address in this program}, for live.py"""
    sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
    import elf32
    return {n: at for n, at, *_ in elf32.Elf(program).syms if at and re.fullmatch(r"func_[0-9A-F]{8}(__\w+)?|\w*_[0-9a-f]{8}", n)}


class Taker:
    def __init__(self, pid, folder):
        os.makedirs(folder, exist_ok=True)
        self.pid, self.folder, self.mem = pid, folder, open("/proc/%d/mem" % pid, "rb", 0)
        self.index, self.shots, now = {}, [], names("/proc/%d/exe" % pid)      # {md5 of a page: its number}
        if os.path.exists(folder + "/shots.json"):
            with open(folder + "/index.json") as f, open(folder + "/shots.json") as h, open(folder + "/names.json") as k:
                self.index, self.shots, old = json.load(f), json.load(h), json.load(k)
            if old != now:
                sys.exit("capture: the moments in %s are of another build of the game" % folder)
        self.keep("names", now)
        self.pages = open(folder + "/pages.bin", "ab")
        # (one that was stopped half-way has left pages that no moment knows of: the next ones would get their numbers)
        if self.pages.seek(0, 2) < 4096 * len(self.index):
            sys.exit("capture: %s/pages.bin is shorter than its index says" % folder)
        self.pages.truncate(4096 * len(self.index))

    def read(self, a, n):
        self.mem.seek(a)
        d = b""
        while len(d) < n:
            more = self.mem.read(n - len(d))
            if not more:
                break
            d += more
        return d

    def spaces(self):
        """the port's constants and data, and what the game's memory points to (native/SAVESTATES.md); not the video memory, not the host's libraries"""
        with open("/proc/%d/maps" % self.pid) as f:
            for l in f:
                where, may = l.split()[:2]
                a, b = (int(x, 16) for x in where.split("-"))
                if may[0] == "r" and may[2] != "x" and 0x08048000 <= a < 0x60000000 and not 0x1F000000 <= a < 0x20000000:
                    yield a, b

    def take(self, func, hit, esp, tls):
        pages = array.array("I")
        for a, b in self.spaces():
            d = self.read(a, b - a)
            for i in range(0, len(d), 4096):
                q, k = d[i:i + 4096], 0xFFFFFFFF
                if q != ZERO:
                    h = hashlib.md5(q).hexdigest()
                    k = self.index.get(h)
                    if k is None:
                        k = self.index[h] = len(self.index)
                        self.pages.write(q)
                pages.extend((a + i, k))
        name = "%s_%d.map" % (func, len(self.shots))
        with open(self.folder + "/" + name, "wb") as f:
            f.write(pages.tobytes())
        self.shots.append({"func": func, "hit": hit, "stack": struct.unpack("<64I", self.read(esp, 256)), "tls": tls, "map": name})

    def keep(self, name, what):
        with open("%s/%s.tmp" % (self.folder, name), "w") as f:
            json.dump(what, f)
        os.replace(f.name, "%s/%s.json" % (self.folder, name))

    def close(self):
        """(in this order: whatever has been written by then goes together)"""
        self.pages.close()
        self.keep("index", self.index)
        self.keep("shots", self.shots)


def inside(gdb, folder, funcs):
    """what runs in gdb"""
    t, number = Taker(gdb.selected_inferior().pid, folder), lambda x: int(gdb.parse_and_eval("(unsigned)" + x)) & 0xFFFFFFFF
    points = []

    class Point(gdb.Breakpoint):
        def __init__(self, func, every=1, most=20):
            super().__init__("*0x%x" % number("&func_" + func))
            self.silent, self.func, self.every, self.left, self.calls = True, func, int(every), int(most), 0

        def stop(self):
            self.calls += 1
            if self.left and self.calls % self.every == 0:
                self.left -= 1
                t.take(self.func, self.calls, number("$esp"), number("tls_slot"))
            return not any(p.left for p in points)

    for c in "set pagination off", "set confirm off", *("handle %s nostop noprint pass" % s for s in ("SIGUSR1", "SIGUSR2", "SIGPIPE", "SIG32", "SIG33", "SIG34")):
        gdb.execute(c, to_string=True)
    points += [Point(*f.split(":")) for f in funcs]
    try:
        gdb.execute("continue", to_string=True)
        gdb.execute("detach", to_string=True)
    except gdb.error as e:
        print("the game ended: %s" % e)
    t.close()
    print("%d moments, %d MB: %s" % (len(t.shots), len(t.index) // 256, ", ".join("%s %d times in %d calls" % (p.func, sum(s["func"] == p.func for s in t.shots), p.calls)
                                                                                    for p in points)))


if __name__ == "__main__":
    try:
        import gdb
    except ImportError:
        if len(sys.argv) < 4 or not sys.argv[1].isdigit():
            sys.exit(__doc__)
        os.execvp("gdb", ["gdb", "-batch", "-nx", "-p", sys.argv[1], "-ex", "python import sys; sys.argv = %r" % sys.argv, "-x", os.path.abspath(__file__)])
    inside(gdb, sys.argv[2], sys.argv[3:])
