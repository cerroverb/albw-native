"""The parts of an ELF32 little-endian object that the checker needs: sections, symbols, REL relocations."""
import struct


class Elf:
    def __init__(self, path):
        with open(path, "rb") as f:
            d = self.d = f.read()
        if d[:6] != b"\x7fELF\x01\x01":
            raise ValueError(path + ": no 32-bit little-endian ELF file")
        self.machine = struct.unpack_from("<H", d, 18)[0]
        shoff = struct.unpack_from("<I", d, 32)[0]
        size, n, strndx = struct.unpack_from("<HHH", d, 46)
        self.sec = []                       # (name, type, flags, address, offset, size, link, info, align, entsize)
        for i in range(n):
            self.sec.append(struct.unpack_from("<10I", d, shoff + i * size))
        s = self.sec[strndx]
        self.names = [self.text(s[4] + x[0]) for x in self.sec]
        self.syms = []                      # (name, value, size, type, binding, section index)
        for x in self.sec:
            if x[1] == 2:
                strs = self.sec[x[6]][4]
                for o in range(x[4], x[4] + x[5], 16):
                    a, v, z, info, _, sh = struct.unpack_from("<IIIBBH", d, o)
                    self.syms.append((self.text(strs + a), v, z, info & 15, info >> 4, sh))

    def text(self, o):
        return self.d[o:self.d.index(b"\0", o)].decode("latin-1")

    def data(self, i):
        x = self.sec[i]
        return bytes(x[5]) if x[1] == 8 else self.d[x[4]:x[4] + x[5]]

    def rels(self, i):
        """[(offset, type, symbol index)] for section i"""
        out = []
        for x in self.sec:
            if x[1] == 9 and x[7] == i:
                for o in range(x[4], x[4] + x[5], 8):
                    a, info = struct.unpack_from("<II", self.d, o)
                    out.append((a, info & 255, info >> 8))
        return out
