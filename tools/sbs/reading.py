"""What the game's code says without running it: which registers a function takes, which results its callers use, which
arguments a call through a pointer gets."""
import bisect
import collections
import re
import sys
from . import elf32
from .program import CLEAR, COPY, FILL, FILL_EABI, LIBRARY, NOP, RO, TEXT, holds, is_call, written


LENGTHS = {0x1007A2: (0, 4), 0x1007C0: (0, 4)}  # library functions (Thumb code) that give the length of a character
WIDTHS = {"ldrb": (0, 0xFF), "ldrh": (0, 0xFFFF), "ldrsb": (-0x80, 0x7F), "ldrsh": (-0x8000, 0x7FFF), "uxtb": (0, 0xFF), "uxth": (0, 0xFFFF),
          "sxtb": (-0x80, 0x7F), "sxth": (-0x8000, 0x7FFF), "clz": (0, 32)}


class Dis:
    """the disassembly as tools/indirect_args_scan.py wants it, one function at a time"""

    def __init__(self, g):
        self.g, self.ins, self.word = g, {}, {}

    def range(self, start, end):
        g = self.g
        for a in range(start, end, 4):
            if a not in self.ins:
                self.word[a] = g.word(a)
                self.ins[a] = (".word", "")
                for i in g.md.disasm(g.code[a - TEXT:a - TEXT + 4], a):
                    op = i.op_str
                    for x, y in (("sb", "r9"), ("sl", "r10"), ("fp", "r11"), ("ip", "r12")):
                        op = re.sub(r"\b%s\b" % x, y, op)
                    self.ins[a] = (i.mnemonic, op if i.mnemonic[0] != "b" else op.lstrip("#"))
        return list(range(start, end, 4))


def fregs(g, i):
    """(read, written) single registers s0..s31 of a decoded instruction, as sets of numbers"""
    def nums(q):
        out = set()
        for r in q:
            n = i.reg_name(r)
            if n and n[0] == "s" and n[1:].isdigit():
                out.add(int(n[1:]))
            elif n and n[0] == "d" and n[1:].isdigit() and int(n[1:]) < 16:
                out |= {2 * int(n[1:]), 2 * int(n[1:]) + 1}
        return out
    x = int.from_bytes(i.bytes, "little")
    if x & 0x0E000E00 == 0x0C000A00 and x & 0x01200000 != 0x01000000 and x & 0x0FE00000 != 0x0C400000:      # vldm, vstm (capstone leaves the list out)
        n = x >> 12 & 15
        first = n << 1 | x >> 22 & 1 if not x & 0x100 else n << 1
        some = set(range(first, first + (x & 0xFF)))
        return (set(), some) if x & 0x00100000 else (some, set())
    rd, wr = i.regs_access()
    return nums(rd), nums(wr)


def successors(f, p):
    g = f.g
    x = g.word(p)
    c = x >> 28
    if c != 15 and x & 0x0F000000 == 0x0A000000:
        to = p + 8 + (((x & 0xFFFFFF) ^ 0x800000) - 0x800000) * 4
        out = [to] if f.start <= to < f.end else []
        return out if c == 14 else out + [p + 4]
    if f.leaves(x):
        return []
    return [p + 4]


def set_before(f, p, n, entered):
    """whether s<n>, which the conditional instruction at p reads, was set shortly before under the same condition (vldreq s1 ... vcmpeq s0, s1).
    entered: where branches lead"""
    g, c = f.g, f.g.word(p) >> 28
    while p > f.start and p not in entered:
        p -= 4
        x = g.word(p)
        i = next(g.md.disasm(g.code[p - TEXT:p - TEXT + 4], p), None)
        if not i or x & 0x0E000000 == 0x0A000000 or is_call(x) or x & 0x0FFFFFFF == 0x0EF1FA10 or i.update_flags:
            return False                                                       # (another condition from here on)
        if x >> 28 in (c, 14) and x & 0x0C000000 == 0x0C000000 and n in fregs(g, i)[1]:
            return True
    return False


def float_inputs(f, deep=0, inside=frozenset()):
    """numbers of the s registers (0..15) that the code reads as it got them; deep: also through this many functions that it calls or jumps to
    (None among them: through a pointer, or deeper); inside: and through these, whose code ours has inside"""
    g, state, got, todo = f.g, {}, set(), [(f.start, frozenset(range(16)))]
    entered = {q for p in f.reach for q in successors(f, p) if q != p + 4}

    def passed(to, s):
        """what the function at `to` takes of s"""
        to = g.canon(to)
        if to in g.helper:
            return set()
        if to in inside:
            return {n for n in float_inputs(g.fn(to), deep, inside - {to}) if n is None or n in s}
        if not deep or to not in g.end or to in g.thumb or to < LIBRARY:
            return {None} if deep else set()
        return {n for n in float_inputs(g.fn(to), deep - 1) if n is None or n in s}
    reach = set(f.reach)
    while todo:
        p, s = todo.pop()
        if p not in reach:
            continue
        old = state.get(p)
        if old is not None and s <= old:
            continue
        s = state[p] = frozenset(s | (old or frozenset()))
        if not s:
            continue
        x = g.word(p)
        if is_call(x):                                                         # what it passes on is the called function's matter
            to = g.canon(p + 8 + (((x & 0xFFFFFF) ^ 0x800000) - 0x800000) * 4) if x >> 28 != 15 and x & 0x0E000000 == 0x0A000000 else 0
            if deep or to in inside:
                got |= passed(to, s) if to else {None}
            if x >> 28 == 14:                                                  # (what it leaves alone the code may still read; else the call may not be made)
                s = frozenset(n for n in s if to and not g.sets(to) >> 16 + n & 1)
            todo += [(q, s) for q in successors(f, p)] if x >> 28 < 15 else []
            continue
        if (deep or inside) and x >> 28 != 15 and x & 0x0F000000 == 0x0A000000:
            to = p + 8 + (((x & 0xFFFFFF) ^ 0x800000) - 0x800000) * 4
            if not f.start <= to < f.end:
                got |= passed(to, s)
        elif deep and x & 0x0FFFFFF0 == 0x012FFF10 and x & 15 != 14:
            got.add(None)
        if x & 0x0C000000 == 0x0C000000 and x & 0x0F000000 != 0x0F000000:      # coprocessor: VFP
            for i in g.md.disasm(g.code[p - TEXT:p - TEXT + 4], p):
                rd, wr = fregs(g, i)
                got |= {n for n in rd & s if x >> 28 == 14 or not set_before(f, p, n, entered)}
                if x >> 28 == 14:
                    s = s - wr
        for q in successors(f, p):
            todo.append((q, s))
        if x & 0x0FFFFFF0 in (0x008FF100, 0x079FF100):
            for q in f.reach:
                if q not in state:
                    todo.append((q, s))
    return got


def imm(x):
    """the number in an instruction that calculates with one"""
    return ((x & 0xFF) >> (x >> 7 & 30) | (x & 0xFF) << 32 - (x >> 7 & 30)) & 0xFFFFFFFF


def read_back(f):
    """numbers of the registers r0 to r3 that the code puts on the stack as it got them and reads from there later. Not where it has written there before, or has used the
    address of that place or of one before it that it has pushed, too: a push may only make room for a local"""
    g, got, seen, reach = f.g, set(), {}, set(f.reach)
    if not any(x & 0x0FFF0000 == 0x092D0000 and x & 15 for x in map(g.word, f.reach[:16])):                          # (push {r0} alone is a str: that counts as reading anyway)
        return got
    todo = [(f.start, 0, frozenset((r, None, 0) for r in range(4)))]           # where; sp; {(register, the place of what it held, which byte of it; None: still in the register)}
    while todo:
        p, sp, has = todo.pop()
        old = seen.get(p, frozenset())
        if p not in reach or has <= old:
            continue
        has = seen[p] = has | old
        x = g.word(p)
        c, op, n, load, up, k = x >> 28, x >> 25 & 7, x >> 16 & 15, x & 0x00100000, 1 if x & 0x00800000 else -1, bin(x & 0xFFFF).count("1")
        before, at, size = x & 0x01000000, None, 4                             # (what it loads or stores lies at sp + n, not at sp)
        if c == 15 or n != 13 and x & 0x0FE00FFF != 0x01A0000D:
            pass
        elif x & 0x0FFF0000 == 0x092D0000:                                     # push
            sp -= 4 * k
            has |= {(r, sp + 4 * bin(x & (1 << r) - 1).count("1"), b) for r, a, _ in has if a is None and x >> r & 1 for b in range(4)}
        elif c < 14 and (x & 0x0FFF0000 == 0x08BD0000 or x & 0x0E200E00 == 0x0C200A00 or x & 0x0FFFF000 == 0x028DD000):
            pass                                                               # (on the way out, when a condition holds: where the code goes on sp is as it was)
        elif x & 0x0FFF0000 == 0x08BD0000:                                     # pop
            sp += 4 * k
        elif x & 0x0E200E00 == 0x0C200A00:                                     # vpush, vpop
            sp += 4 * (x & 0xFF) * up
        elif x & 0x0FFFF000 in (0x024DD000, 0x028DD000):                       # sub, add sp, sp, #n
            sp += imm(x) * up
        elif x & 0x0FE00FFF == 0x01A0000D or op == 1 and x >> 21 & 15 == 4:    # mov r, sp; add r, sp, #n
            a = sp + (imm(x) if op else 0)
            if any(a == q for _, q, _ in has):
                has = frozenset(w for w in has if w[1] is None or w[1] < a)
        elif op == 2 or op == 0 and x & 0x00400090 == 0x00400090 and x & 0x60:  # ldr, str, ldrb, strb; ldrh, strh, ldrsb, ldrsh, ldrd, strd
            two = op == 0 and not load and x & 0x40
            far = (x & 0xFFF if op == 2 else x >> 4 & 0xF0 | x & 15) * up
            at, size = sp + far * bool(before), 8 if two else (1 if x & 0x00400000 else 4) if op == 2 else 1 if load and not x & 0x20 else 2
            load = load or two and not x & 0x20
            if x & 0x00200000 or not before:                                   # ([sp, #n]! and [sp], #n. Not pop: what one that is no return brings back is discarded, or the table knows of it)
                sp += far
        elif x & 0x0F200E00 == 0x0D000A00:                                     # vldr, vstr
            at, size = sp + (x & 0xFF) * 4 * up, 8 if x & 0x100 else 4
        elif op in (4, 6) and up > 0 and not x & 0x00200000:                   # ldm, stm, vldm, vstm
            at, size = sp + 4 * bool(before), 4 * (k if op == 4 else x & 0xFF)
        if at is not None:
            hit = {(r, q, b) for r, q, b in has if q is not None and at <= q + b < at + size}
            if load:
                got |= {r for r, *_ in hit}
            elif c == 14:
                has -= hit
        if c == 14:
            w = 15 if is_call(x) else 0 if x & 0x0E000000 == 0x0A000000 else written(x)
            has = frozenset(q for q in has if q[1] is not None or not w >> q[0] & 1)
        todo += [(q, sp, has) for q in successors(f, p)]
    return got


def stack_inputs(f):
    """numbers of the words that the code reads from the stack as it got it: its fifth parameter and on (from the size of the frame that its first
    instructions make)"""
    g, deep, got = f.g, 0, set()
    for p in f.reach:
        x = g.word(p)
        if x >> 28 != 14 or x & 0x0E000000 == 0x0A000000:
            break
        if x >> 16 & 0xFFF == 0x92D:                                           # push
            deep += 4 * bin(x & 0xFFFF).count("1")
        elif x & 0x0FFFF000 == 0x024DD000:                                     # sub sp, sp, #n
            deep += imm(x)
        elif x & 0x0FBF0E00 == 0x0D2D0A00:                                     # vpush
            deep += 4 * (x & 0xFF)
    for p in f.reach:
        x = g.word(p)
        n = x & 0xFFF if x & 0x0F7F0000 == 0x051D0000 else (x & 0xFF) * 4 if x & 0x0F3F0E00 == 0x0D1D0A00 else imm(x) if x & 0x0FFF0000 == 0x028D0000 else -1
        if n >= deep:                                                          # ldr, vldr [sp, #n]; add r, sp, #n
            got.add((n - deep) // 4)
    return got


def touches(g, a, n, deep, got):
    """(the bytes that the function at a, with what it calls, may read of what the address in r<n> points to before it writes them, those that it surely
    writes), as distances from that address. Followed are copies of the address, sums with a number, and calls that get it, `deep` levels down."""
    a = g.canon(a)
    key = a, n, deep
    if key in got:
        return got[key]
    got[key] = none = frozenset(), frozenset()                                 # (one that calls itself)
    if a not in g.end or a in g.thumb or a < LIBRARY or deep < 0:
        return none
    f = g.fn(a)
    reach, state, reads, wrote = set(f.reach), {}, set(), None
    todo = [(a, {n: ("at", 0)}, frozenset())] if len(reach) < 3000 else []
    imm = lambda x: ((x & 0xFF) >> (x >> 7 & 30) | (x & 0xFF) << 32 - (x >> 7 & 30)) & 0xFFFFFFFF
    while todo:
        p, regs, done = todo.pop()
        if p in state:                                                         # what is known on one of the ways, and nothing where they disagree
            was, before = state[p]
            regs = {r: v if was.get(r, v) == v else None for r, v in {**was, **regs}.items()}
            done &= before
            if regs == was and done == before:
                continue
        state[p] = regs, done
        x, regs = g.word(p), dict(regs)
        op, load, rn, rd, sure = x >> 25 & 7, x & 0x00100000, x >> 16 & 15, x >> 12 & 15, x >> 28 == 14
        at = regs.get(rn)
        back = x >> 28 != 15 and x & 0x0F000000 == 0x0A000000 and not f.start <= p + 8 + (((x & 0xFFFFFF) ^ 0x800000) - 0x800000) * 4 < f.end
        if x >> 28 == 15:
            pass
        elif back or is_call(x):
            to = g.canon(p + 8 + (((x & 0xFFFFFF) ^ 0x800000) - 0x800000) * 4) if op == 5 else 0
            given = {r: v[1] for r, v in regs.items() if r < 4 and v and v[0] == "at"}
            size = regs.get({CLEAR: 1, FILL_EABI: 1}.get(g.helper.get(to), 2))
            for r, off in given.items():
                if to in g.helper:
                    some = range(size[1] if size and size[0] == "is" and size[1] <= 0x400 else 0)
                    rd_, wr_ = (some, ()) if r == 1 and g.helper[to] == COPY else ((), some) if r == 0 and g.helper[to] in (COPY, CLEAR, FILL, FILL_EABI) else ((), ())
                else:
                    rd_, wr_ = touches(g, to, r, deep - 1, got)
                reads |= {off + k for k in rd_} - done
                done |= {off + k for k in wr_} if sure else set()
            for r in (0, 1, 2, 3, 12):
                if not (r == 0 and to in g.this):
                    regs.pop(r, None)
        elif at and at[0] == "at" and (op == 2 or op == 4 or op == 6 and x >> 9 & 7 == 5 and x & 0x0FE00000 != 0x0C400000 or op == 0 and x & 0x90 == 0x90 and x & 0x60):
            up, before, many = x & 0x00800000, x & 0x01000000, 0
            if op == 2:
                move, many = x & 0xFFF, 1 if x & 0x00400000 else 4
            elif op == 0:
                move, many = (x >> 4 & 0xF0 | x & 15 if x & 0x00400000 else None), {1: 2, 2: 1 if load else 8, 3: 2 if load else 8}[x >> 5 & 3]
                load = load or x & 0xF0 == 0xD0
            elif op == 4:
                many = 4 * bin(x & 0xFFFF).count("1")
                move = many
            else:
                one = before and not x & 0x00200000
                move, many = 4 * (x & 0xFF), 4 + 4 * (x >> 8 & 1) if one else 4 * (x & 0xFF)
            if move is not None:
                off = at[1] + (move if up else -move)
                if op == 4:
                    first = at[1] + (4 if before else 0) if up else off + (0 if before else 4)
                else:
                    first = off if before and (op != 6 or one) else at[1] if up or op != 6 else off
                some = {first + k for k in range(many)}
                if load:
                    reads |= some - done
                elif sure:
                    done |= some
                if not before and op in (0, 2) or x & 0x00200000:
                    regs[rn] = ("at", off) if sure else None
            for r in range(15):
                if load and op != 6 and written(x) >> r & 1 and (r != rn or op == 4 and x >> r & 1):
                    regs[r] = None
        elif x & 0x0FF00FF0 == 0x01A00000 and sure:                            # mov
            regs[rd] = regs.get(x & 15)
        elif x & 0x0FF00000 == 0x03A00000 and sure:
            regs[rd] = "is", imm(x)
        elif x & 0x0FF00000 in (0x02800000, 0x02400000) and sure and at and at[0] == "at":           # add, sub
            regs[rd] = "at", at[1] + (imm(x) if x & 0x00800000 else -imm(x))
        else:
            for r in range(15):
                if written(x) >> r & 1:
                    regs[r] = None
        if back and sure or f.leaves(x):
            wrote = done if wrote is None else wrote & done
            continue
        after = successors(f, p)
        if x & 0x0FFFFFF0 in (0x008FF100, 0x079FF100):                         # a switch: anywhere
            after = [q for q in f.reach if q not in state]
        for q in after:
            if q in reach:
                todo.append((q, regs, done))
            elif q == f.end:                                                   # running on into the next function
                wrote = frozenset()
    got[key] = frozenset(k for k in reads if -0x40 <= k < 0x400), frozenset(k for k in wrote or () if -0x40 <= k < 0x400)
    return got[key]


def may_write(g, a, n, deep, got):
    """The bytes that the function at a, with what it calls, may write of what the address in r<n> points to, as distances from it; None: anywhere, or
    nobody knows (the address is put somewhere, or something is added to it that is no number)."""
    a = g.canon(a)
    key = a, n, deep
    if key in got:
        return got[key]
    got[key] = None                                                            # (one that calls itself)
    if a not in g.end or a in g.thumb or a < LIBRARY or deep < 0:
        return None
    f, out, seen, todo = g.fn(a), set(), set(), [(a, ((n, 0),))]
    reach = set(f.reach)
    imm = lambda x: ((x & 0xFF) >> (x >> 7 & 30) | (x & 0xFF) << 32 - (x >> 7 & 30)) & 0xFFFFFFFF
    while todo:
        p, has = todo.pop()
        if (p, has) in seen or not has:
            continue
        seen.add((p, has))
        if len(seen) > 6000:
            return None
        x, regs = g.word(p), dict(has)
        op, load, rn, rd, rm = x >> 25 & 7, x & 0x00100000, x >> 16 & 15, x >> 12 & 15, x & 15
        call = is_call(x) or op == 5 and x >> 28 != 15 and not f.start <= p + 8 + (((x & 0xFFFFFF) ^ 0x800000) - 0x800000) * 4 < f.end
        if x >> 28 == 15 and not call:
            pass
        elif call:
            to, given = g.canon(p + 8 + (((x & 0xFFFFFF) ^ 0x800000) - 0x800000) * 4) if op == 5 else 0, [(r, k) for r, k in regs.items() if r < 4]
            for r, k in given:
                some = (None if r == 0 else ()) if to in g.helper else may_write(g, to, r, deep - 1, got)
                if some is None:
                    return None
                out |= {k + q for q in some}
            regs = {r: k for r, k in regs.items() if 3 < r < 12 or r == 0 and to in g.this}
        elif op in (2, 3, 4) or op == 6 or op == 0 and x & 0x90 == 0x90 and x & 0x60:                            # loads and stores
            store = not load and not (op == 0 and x & 0xF0 == 0xD0)
            kept = [r for r in regs if op == 4 and x >> r & 1 or op in (0, 2, 3) and r == rd or op == 0 and x & 0x40 and r == rd + 1] if store else []
            index = op == 3 and rm in regs or op == 0 and not x & 0x00400000 and rm in regs
            if kept or index or op == 6 and x & 0x0FE00000 == 0x0C400000 and (rn in regs or rd in regs):
                return None
            if rn in regs:
                up, before = x & 0x00800000, x & 0x01000000
                move = x & 0xFFF if op == 2 else (x >> 4 & 0xF0 | x & 15) if op == 0 and x & 0x00400000 else 4 * bin(x & 0xFFFF).count("1") if op == 4 else 4 * (x & 0xFF) if op == 6 else None
                if move is None:
                    return None
                one = op == 6 and before and not x & 0x00200000
                many = move if op == 4 or op == 6 and not one else 4 + 4 * (x >> 8 & 1) if op == 6 else (1 if x & 0x00400000 else 4) if op == 2 else 8 if x >> 5 & 3 == 3 else 2
                off = regs[rn] + (move if up else -move)
                first = (regs[rn] + (4 if before else 0) if up else off + (0 if before else 4)) if op == 4 else off if before and (op != 6 or one) else regs[rn] if up or op != 6 else off
                if store:
                    out |= {first + k for k in range(many)}
                if not before and op in (0, 2) or x & 0x00200000:
                    regs[rn] = off
            if load:
                regs = {r: k for r, k in regs.items() if not (written(x) >> r & 1 and (r != rn or op == 4 and x >> r & 1))}
        elif x & 0x0FF00FF0 == 0x01A00000 and rm in regs:                      # mov
            regs[rd] = regs[rm]
        elif x & 0x0FF00000 in (0x02800000, 0x02400000) and rn in regs:        # add, sub
            regs[rd] = regs[rn] + (imm(x) if x & 0x00800000 else -imm(x))
        elif op < 2 and x >> 23 & 3 == 2:                                      # cmp and the others
            pass
        elif op > 5 and (rd in regs or rn in regs) and x & 16 or op < 2 and (rn in regs and x >> 21 & 15 not in (13, 15) or op == 0 and (rm in regs or x & 16 and x >> 8 & 15 in regs)):
            return None
        else:
            regs = {r: k for r, k in regs.items() if not written(x) >> r & 1}
        if len(out) > 0x4000:
            return None
        if f.leaves(x) or call and x >> 28 == 14 and op == 5 and not is_call(x):
            continue
        after = f.reach if x & 0x0FFFFFF0 in (0x008FF100, 0x079FF100) else successors(f, p)
        if any(q == f.end for q in after):                                     # running on into the next function
            return None
        now = tuple(sorted(regs.items()))
        todo += [(q, h) for q in after if q in reach for h in ((now, has) if x >> 28 < 14 else (now,))]       # (one that need not happen: both)
    got[key] = frozenset(out)
    return got[key]


class Sites:
    """what the code does around its calls: the argument registers that it sets for one, what it gives back"""

    def __init__(self, g, tools):
        if tools not in sys.path:
            sys.path.insert(0, tools)
        import indirect_args_scan as ias
        self.g, self.ias, self.dis, self.cfg, self.got = g, ias, Dis(g), {}, {}

    def args(self, f, at, named=False):
        """the argument registers that the code in f sets for the call at `at`, one through a pointer (named: of a function)"""
        key = "args", at, f.start, f.end, named
        if key in self.got:
            return self.got[key]
        out = ["r0"]
        try:
            if self.graph(f).ops[self.graph(f).pos[at]][1] == "r0":            # blx r0: no arguments
                out = []
            else:
                out += self.core(f, at, named)
            out += self.floats(f, at)
        except (KeyError, IndexError, RecursionError):
            pass
        self.got[key] = out
        return out

    def core(self, f, at, named=False):
        ias = self.ias
        cfg = self.graph(f)
        i = cfg.pos.get(at)
        if i is None:
            return []
        op, args = cfg.ops[i]
        if not named and not ias.is_indirect(op, args) or not cfg.feasible(i):
            return []
        chain, live, held = () if named else cfg.chain(i, args), [], () if named else self.held(cfg, i, args)
        for r in ("r1", "r2", "r3"):
            if r == args:
                break                                                          # the callee has fewer arguments than the register that holds its address
            defs = cfg.reaching(i, r)
            if r in held:
                live.append(r)
                continue
            if not defs or None in defs:
                continue
            if any(d in chain or ias.flag_only(*cfg.ops[d]) and cfg.flags_read(d) or cfg.other_consumer(d, r, i) for d in defs) or not named and self.helps(cfg, i, r, defs):
                continue
            live.append(r)
        return live

    def hands_on(self, f):
        """the registers that the code in f may hand on as it got them where it calls something through a pointer (see held)"""
        out, some = set(), [p for p in f.reach if self.g.word(p) & 0x0FFFFFD0 == 0x012FFF10 and self.g.word(p) >> 28 != 15 and self.g.word(p) & 15 in (2, 3, 12)]
        for p in some:
            try:
                cfg = self.graph(f)
                i = cfg.pos[p]
                out |= {r for r in (self.held(cfg, i, cfg.ops[i][1]) if cfg.feasible(i) else ()) if None in cfg.reaching(i, r)}
            except (KeyError, IndexError, RecursionError):
                pass
        return out

    def held(self, cfg, i, to):
        """Registers before `to`, which has the address of the function called at i, that were not free when it got that: the game's compiler takes the first one that is. So they are
        arguments, also when the code has only got them itself, or has used them before. Not one that the straight code up to the call reads, but to keep it for later (push; mov r4, r1), or
        writes after that: then it was not free for that reason (the compiler puts the instructions there in another order). Nor one that a call may have left: nobody has put anything there."""
        ias, n = self.ias, {"r2": 1, "r3": 2, "r12": 3}.get(to, 0)
        defs = cfg.reaching(i, to) if n else ()
        d = min(defs) if len(defs) == 1 and None not in defs else i
        if not max(i - 16, 0) <= d < i or not cfg.ops[d][0].startswith("ldr") or any(len(cfg.out[k]) != 1 or cfg.ops[k][0][0] == "b" for k in range(d, i)):
            return []                                                          # (it gets that somewhere else, or there is more than one way from there)
        first = d
        while first and all(k == first - 1 for k, _ in cfg.preds[first]) and all(list(to_) == [first] for _, to_ in cfg.out[first - 1]) and not (
                ias.is_call(*cfg.ops[first - 1]) or ias.is_indirect(*cfg.ops[first - 1])):
            first -= 1
        keeps = lambda op, a, r: ias.split_op(op)[0] == "push" or ias.split_op(op)[0] == "mov" and re.fullmatch(r"r([4-9]|1[01]), *" + r, a)
        some = [r for r in ("r1", "r2", "r3")[:n] if not any(ias.writes(*cfg.ops[k], r) for k in range(d, i)) and not any(
            ias.reads(*cfg.ops[k], r) and not keeps(*cfg.ops[k], r) for k in range(first, i))]
        for r in [r for r in some if None in cfg.reaching(d, r)]:              # (on some way there nothing in the code has written it: from its start, or from a call?)
            seen, todo = {d}, [d]
            while todo:
                for j, runs in cfg.preds[todo.pop()]:
                    if ias.is_call(*cfg.ops[j]):
                        some.remove(r)
                        todo = []
                        break
                    if j not in seen and not (runs and ias.writes(*cfg.ops[j], r)):
                        seen.add(j)
                        todo.append(j)
        return some

    def helps(self, cfg, i, r, defs):
        """Does r, written at defs, only hold another argument of the call at i until its place is free: mov r3, r0; ldr r0, [r0, #8]; mov r2, r1; ldr r1, [r0]; ... mov r1, r3. It is a copy
        of a register that is written after that, and the one that gets the copy of it is in use until then. (Else one copy would have done, and both are arguments. Like this they still may
        be: only the function called could tell.)"""
        def copied(j):
            """the register of which the instruction j makes a copy"""
            m = re.fullmatch(r"r\d+, *(r\d+)", cfg.ops[j][1]) if self.ias.split_op(cfg.ops[j][0])[0] in ("mov", "movs") else None
            return m and m[1]
        d = min(defs)
        source = copied(d) if len(defs) == 1 else None
        for q in {"r0", "r1", "r2", "r3"} - {r} if source else ():
            there = cfg.reaching(i, q)
            j = min(there) if len(there) == 1 and None not in there else -1
            if j > d and copied(j) == r and cfg.reaching(j, r) == defs and not cfg.reaching(j, source) & cfg.reaching(d, source) and any(
                    f(*cfg.ops[k], q) for k in range(d + 1, j) if cfg.feasible(k) for f in (self.ias.reads, self.ias.writes)):
                return True
        return False

    def comes_from(self, f, at, reg, times=False):
        """Where the value comes from that r<reg> has at the instruction at `at`, followed through copies and sums with constants: [('r', number of the
        parameter, what is added)], [('load' or 'call', address of that instruction, what is added)]. times: the numbers in it that something was
        multiplied by (the index of an array: 0) and those that two registers were added of ('part')"""
        key = "from", f.start, f.end, at, reg, times
        if key not in self.got:
            out = self.got[key] = []
            try:
                cfg, seen = self.graph(f), set()
                todo = [(cfg.pos[at], "r%d" % reg, "sum" if times else 0)]
            except (KeyError, IndexError):
                return out
            while todo and len(seen) < 24:
                i, r, d = todo.pop()
                if (i, r) in seen:
                    continue
                seen.add((i, r))
                for j in cfg.reaching(i, r):
                    if j is None:
                        out += [("r", int(r[1:]), d)] if r in ("r0", "r1", "r2", "r3") else []
                        continue
                    op, a = cfg.ops[j][0], [x.strip() for x in cfg.ops[j][1].split(",")]
                    if times and op[:3] in ("add", "sub", "mul", "mla", "lsl", "rsb"):
                        near = [x for x in a[1:3] if re.fullmatch(r"r\d+", x)]
                        if op[:3] in ("mul", "mla", "lsl") or d == 0 or len(a) > 3:       # (of rn + rm, lsl #n the second one)
                            many = near[1:] if len(a) > 3 and op[:3] != "mla" else near
                            rest = [x for x in near if x not in many] + (a[3:] if op[:3] == "mla" else [])
                            todo += [(j, x, 0) for x in many] + [(j, x, "part") for x in rest]
                        else:
                            todo += [(j, x, "part" if len(near) > 1 else d) for x in near]
                    elif self.ias.is_call(*cfg.ops[j]):
                        out.append(("call", cfg.addrs[j], d))
                    elif op[:3] == "mov" and re.fullmatch(r"r\d+", a[-1]):
                        todo.append((j, a[-1], d))
                    elif op[:3] in ("add", "sub") and len(a) == 3 and re.fullmatch(r"r\d+", a[1]) and a[2][:1] == "#":
                        todo.append((j, a[1], d + int(a[2][1:], 0) * (1 if op[:3] == "add" else -1)))
                    elif op[:3] == "ldr" and op[3:4] not in ("b", "h", "s", "d"):
                        out.append(("load", cfg.addrs[j], d))
            if times:
                out[:] = [q for q in out if q[2] != "sum"]
        return self.got[key]

    def floats(self, f, at):
        """s registers written before the call, in the straight line before it, and read by nothing in between"""
        g, out, read, done = self.g, set(), set(), set()
        reach = set(f.reach)
        p = at - 4
        for _ in range(60):
            if p not in reach:
                break
            x = g.word(p)
            if is_call(x) or x & 0x0E000000 == 0x0A000000 or f.leaves(x):
                break
            if x & 0x0C000000 == 0x0C000000 and x & 0x0F000000 != 0x0F000000:
                for i in g.md.disasm(g.code[p - TEXT:p - TEXT + 4], p):
                    rd, wr = fregs(g, i)
                    out |= {n for n in wr if n < 8 and n not in read and n not in done}
                    if x >> 28 == 14:
                        done |= wr
                    read |= {n for n in rd if n not in done or n in wr}
            p -= 4
        n = 0
        while n in out:
            n += 1
        return ["s%d" % k for k in range(n)]

    def outgoing(self, f):
        """(n, m): how many bytes at the end of the frame of f can be arguments for the functions it calls: n that it neither reads itself nor takes
        the address of, up to m that it does not read (a local whose address it takes may share the place)"""
        key = "outgoing", f.start, f.end
        if key not in self.got:
            read = taken = 64
            for p in f.reach:
                x = self.g.word(p)
                if x >> 28 == 15:
                    continue
                n, op, load = x >> 16 & 15, x >> 25 & 7, x & 0x00100000
                if n == 13 and op == 1 and x >> 21 & 15 == 4 and x >> 12 & 15 != 13:                    # add r, sp, #n
                    m, r = x & 0xFF, (x >> 8 & 15) * 2
                    taken = min(taken, (m >> r | m << 32 - r) & 0xFFFFFFFF)
                elif x & 0x0FE00FFF == 0x01A0000D or n == 13 and op == 3 and not x & 16:                # mov r, sp; str r, [sp, r, lsl #2]
                    taken = 0
                elif n == 13 and load and x & 0x01000000 and (op == 2 or op == 6 and x & 0x00800000):   # ldr, vldr [sp, #n]
                    read = min(read, x & 0xFFF if op == 2 else (x & 0xFF) * 4)
                elif n == 13 and op == 0 and x & 0x90 == 0x90 and (load or x & 0xF0 == 0xD0):           # ldrh, ldrsb, ldrd ... [sp, #n]
                    read = min(read, (x >> 4 & 0xF0) | x & 15)
                elif n == 13 and op == 4 and load and not x & 0x00200000:                               # ldm sp, {...}
                    read = 0
            self.got[key] = min(read, taken), read
        return self.got[key]

    def result(self, f, reg="r0"):
        """Is r0 (or r1: the high half) the function's result? Yes when a way out has a value in it that nothing in the function reads, and no way out has
        one that was there for something else (an address, a number that was calculated with)."""
        key = "result", f.start, f.end, reg
        if key in self.got:
            return self.got[key]
        ias, purpose, leftover = self.ias, False, False
        try:
            cfg = self.graph(f)
            for i, (op, args) in enumerate(cfg.ops):
                if not returns(op, args) or not cfg.feasible(i):
                    continue
                for d in cfg.reaching(i, reg):
                    if d is None or cfg.ops[d] == ("mov", "r0, r0") or ias.is_call(*cfg.ops[d]) or ias.sets_flags(*cfg.ops[d]) and cfg.flags_read(d):
                        continue                                               # the argument itself, a call's result, a test
                    readers = self.readers(cfg, d, reg)
                    purpose = purpose or not readers
                    leftover = leftover or bool(readers - {"cmp", "cmn", "tst", "teq"})
        except (KeyError, IndexError, RecursionError):
            pass
        self.got[key] = purpose and not leftover
        return self.got[key]

    def gives(self, f, deep=4):
        """(lowest, highest) number that the function can give back in r0, as signed numbers; None: any"""
        key, ias = ("gives", f.start, f.end, deep), self.ias                    # (at the end of its depth it knows less)
        if key not in self.got:
            self.got[key] = None                                               # (one that calls itself)
            out = [None] if f.over or len(f.reach) > 1500 else []
            try:
                cfg = self.graph(f)
                for i, (op, args) in enumerate(cfg.ops):
                    b = ias.split_op(op)[0]
                    if None in out or not (b == "bx" or ias.jumps_away(op, args) or b == "b" and ias.branch_target(op, args) not in cfg.pos) or not cfg.feasible(i):
                        continue
                    if returns(op, args):
                        out.append(self.number(cfg, i, "r0", deep, 0))
                    elif b == "b":
                        to = ias.branch_target(op, args)
                        if to not in cfg.pos:
                            out.append(self.given(to, deep))
                    else:
                        out.append(None)
            except (KeyError, IndexError, RecursionError):
                out = [None]
            self.got[key] = None if None in out or not out else (min(x for x, _ in out), max(y for _, y in out))
        return self.got[key]

    def extended(self, a, reg, size):
        """how the callers of the function at a give it a byte or a short in this register: 'z' without a sign (128 and on), 's' with one (below 0),
        'w' a number that is too big for one, several of them, or nothing that can be told"""
        out, top = set(), (1 << 8 * size - 1) - 1
        for at in self.g.callers().get(a, ())[:60]:
            try:
                cfg = self.graph(self.g.fn(self.g.within(at)))
                x = self.number(cfg, cfg.pos[at], reg, 3, 0)
            except (KeyError, IndexError, RecursionError):
                continue
            out |= {k for k, yes in (("z", x and x[1] > top), ("s", x and x[0] < 0), ("w", x and (x[1] > 2 * top + 1 or x[0] < -top - 1))) if yes}
        return out

    def taken(self, a, reg, deep=4):
        """(lowest, highest) number that the function at a can get in this register, as signed numbers, when all who call it are known; None: any"""
        key = "taken", a, reg, deep
        if key not in self.got:
            self.got[key] = None                                               # (one that calls itself)
            sites, out = [at for at in self.g.callers().get(a, ()) if self.g.canon(at) == at] if a not in self.g.pointed() else (), []
            for at in sites[:200]:
                try:
                    f = self.g.fn(self.g.within(at))
                    cfg = self.graph(f)
                    i = cfg.pos[at]
                    if cfg.feasible(i):                                        # (one that hands on what it has got itself: what its own callers give)
                        out.append(self.number(cfg, i, reg, 3, 0, lambda r: self.taken(f.start, r, deep - 1) if deep else None))
                except (KeyError, IndexError, RecursionError):
                    out.append(None)
                if None in out[-1:]:
                    break
            self.got[key] = None if None in out or not out or len(sites) > 200 else (min(x for x, _ in out), max(y for _, y in out))
        return self.got[key]

    def untouched(self, cfg, i):
        """can no call have run before instruction i: then what is there from before is what the function has got"""
        seen, todo = set(), [i]
        while todo:
            for j, ran in cfg.preds[todo.pop()]:
                if ran and self.ias.is_call(*cfg.ops[j]):
                    return False
                if j not in seen:
                    seen.add(j)
                    todo.append(j)
        return True

    def given(self, to, deep):
        to = self.g.canon(to)
        if to in LENGTHS:
            return LENGTHS[to]
        return self.gives(self.g.fn(to), deep - 1) if deep and to in self.g.end and to not in self.g.thumb and to >= LIBRARY else None

    def number(self, cfg, i, reg, deep, n, own=lambda reg: None):
        """the bounds of what is in a register at instruction i, or None. own: those of what the function has got in a register"""
        ias, out, defs = self.ias, [], cfg.reaching(i, reg)
        k = next((k for k in defs - {None, 0} if cfg.ops[k - 1] == ("cmp", reg + ", #0") and ias.cond_of(cfg.ops[k][0]) == "ne" and {j for j, _ in cfg.preds[k]} == {k - 1}), None)
        round_it = self.reaching(cfg, i, reg, k) if k else ()
        for d in defs:
            if n > 6:
                return None
            if k and d != k and d not in round_it:
                out.append((0, 0))                                             # cmp r0, #0; movne r0, #1 on every way: else it is 0
                continue
            if d is None:
                x = own(reg) if reg in ("r0", "r1", "r2", "r3") and self.untouched(cfg, i) else None
                if x is None:
                    return None
                out.append(x)
                continue
            op, args = cfg.ops[d]
            b, a = ias.split_op(op)[0], ias.operands(args)
            m = int(a[-1][1:], 0) if a and re.fullmatch(r"#-?(0x[0-9a-f]+|\d+)", a[-1]) else None
            if b == "bl":
                x = self.given(int(args, 16), deep)
            elif b in WIDTHS and a[0] == reg:
                x = WIDTHS[b]
            elif b.rstrip("s") in ("mov", "mvn") and m is not None and len(a) == 2:
                v = ias.s32(m if b[:3] == "mov" else ~m)
                x = v, v
            elif b in ("mov", "movs") and len(a) == 2 and re.fullmatch(r"r\d+", a[1]):
                x = self.number(cfg, d, a[1], deep, n + 1, own)
            elif b in ("and", "ands") and m is not None and m >= 0 and len(a) == 3:
                x = 0, m
            elif b in ("lsr", "lsrs") and m and len(a) == 3:
                x = 0, (1 << 32 - m) - 1
            else:
                x = None
            if x is None:
                return None
            out.append(x)
        return (min(x for x, _ in out), max(y for _, y in out)) if out else None

    def reaching(self, cfg, i, reg, k):
        """as cfg.reaching(i, reg), on the ways that do not go through instruction k"""
        ias, out, seen = self.ias, set(), set()
        todo = [(i, cfg.fin[i] & ias.cmask(ias.cond_of(cfg.ops[i][0])))]
        while todo:
            at, need = todo.pop()
            if at == 0:
                out.add(None)
            for j, ran in cfg.preds[at]:
                states = cfg.before(j, need, ran)
                if j == k or not states or (j, states) in seen:
                    continue
                call = ran and ias.is_call(*cfg.ops[j])
                if call or ran and ias.writes(*cfg.ops[j], reg):
                    out.add(None if call and reg != "r0" else j)
                    continue
                seen.add((j, states))
                todo.append((j, states))
        return out

    def passes(self, f):
        """does every way out leave in r0 what the last called function gave back (running on into the next function is a call, too), or the 0
        for which it calls none"""
        ias, own = self.ias, self.g.end[f.start]
        try:
            cfg = self.graph(f)
            for i in [i for a, i in cfg.pos.items() if a < own]:
                op, args = cfg.ops[i]
                if returns(op, args) and cfg.feasible(i):
                    for d in cfg.reaching(i, "r0"):
                        if d is None or not ias.is_call(*cfg.ops[d]) and not self.nothing(cfg, d, i):
                            return False
                elif ias.jumps_away(op, args) and ias.split_op(op)[0] not in ("b", "bx") and i not in cfg.tables and cfg.feasible(i):
                    return False                                               # (nobody knows where that goes)
        except (KeyError, IndexError, RecursionError):
            return False
        return True

    def nothing(self, cfg, d, i):
        """is what instruction d puts in r0 always 0 when it is still there at the way out i: every way between them on which it is another number has been left by then"""
        ias, seen = self.ias, set()
        zero = ias.cmask("eq")
        # (instruction, the flags' states before it, do they say whether r0 is 0)
        todo = [(k, cfg.after(d, cfg.fin[d], True), ias.sets_flags(*cfg.ops[d])) for ran, after in cfg.out[d] if ran for k in after]
        while todo:
            k, states, says = todo.pop()
            states &= ~zero if says else ~0                                    # (from here on: that it is another number)
            if not states or (k, states, says) in seen:
                continue
            seen.add((k, states, says))
            op, args = cfg.ops[k]
            if k == i and cfg.after(k, states, True):
                return False
            for ran, after in cfg.out[k]:
                now = cfg.after(k, states, ran)
                if not now or ran and (ias.writes(op, args, "r0") or ias.is_call(op, args)):
                    continue
                asks = (op, args) in (("cmp", "r0, #0"), ("cmn", "r0, #0"), ("teq", "r0, #0"), ("tst", "r0, r0"))
                todo += [(q, now, asks if ran and ias.sets_flags(op, args) else says) for q in after]
        return True

    def readers(self, cfg, d, reg="r0"):
        """the kinds of instructions that read r0 (or this register) as instruction d leaves it"""
        ias, out, seen = self.ias, set(), set()
        todo = [k for ran, after in cfg.out[d] if ran for k in after]
        while todo:
            k = todo.pop()
            if k in seen:
                continue
            seen.add(k)
            op, args = cfg.ops[k]
            if ias.is_call(op, args):
                out.add("call")
                continue
            if ias.reads(op, args, reg):
                out.add(ias.split_op(op)[0])
            if not ias.writes(op, args, reg) or ias.cond_of(op) is not None:
                todo += [x for _, after in cfg.out[k] for x in after]
        return out

    def graph(self, f):
        """(its end counts as well: code that runs on into the next function is taken with that or without)"""
        key = f.start, f.end
        if key not in self.cfg:
            self.cfg[key] = self.ias.Cfg(self.dis, *key)
        return self.cfg[key]


WAY_OUT = re.compile(r"bx\w* lr|(pop|ldm)\w* .*\bpc\b.*|mov\w* pc, lr|ldr\w* pc, \[sp.*")


def returns(op, args):
    """does the function come back there: bx lr, pop {.., pc}, mov pc, lr, ldr pc, [sp], #4"""
    return bool(WAY_OUT.fullmatch(op + " " + args))


def leftover(md, path, names):
    """What an i386 function without a result leaves in eax: 'call' (what the function it called last gave back), the number of the stack slot
    that it read last, or None (something else)."""
    e = elf32.Elf(path)
    y = next((y for y in e.syms if y[0] in names and y[5]), None)
    if y is None:
        return None
    moved = {o - y[1] for o, _, _ in e.rels(y[5])}
    size = max(q[2] for q in e.syms if (q[5], q[1]) == (y[5], y[1]))           # (func_X may be a second name without a size)
    ins, got = list(md.disasm(e.data(y[5])[y[1]:y[1] + size], 0)), set()
    far, place, before = lambda x: x.address + 1 in moved or not x.op_str.startswith("0x"), {x.address: i for i, x in enumerate(ins)}, collections.defaultdict(set)
    for i, x in enumerate(ins):                                                # which instructions one can come from
        if x.mnemonic[0] == "j" and not far(x) and int(x.op_str, 16) in place:
            before[place[int(x.op_str, 16)]].add(i)
        if x.mnemonic not in ("jmp", "ret") and i + 1 < len(ins):
            before[i + 1].add(i)
    push = any(p.mnemonic == "push" or p.op_str.startswith("esp,") for p in ins)
    for end, x in enumerate(ins):
        if x.mnemonic == "jmp" and far(x):
            got.add("call")
        if x.mnemonic != "ret":
            continue
        todo, seen = [end], set()
        while todo:                                                            # back on every way to the last instruction that writes eax
            i = todo.pop()
            if not i:
                got.add(None)                                                  # (there is none)
            for k in before[i] - seen:
                seen.add(k)
                q = ins[k]
                if q.mnemonic == "call" or k and (ins[k - 1].mnemonic, ins[k - 1].op_str, q.mnemonic) == ("test", "eax, eax", "jne" if i == k + 1 else "je"):
                    got.add("call")                                            # (or the 0 for which it calls none, see Sites.passes)
                elif any(md.reg_name(r) in ("eax", "ax", "al", "ah") for r in q.regs_access()[1]):
                    m = re.fullmatch(r"eax, dword ptr \[esp \+ (\w+)\]", q.op_str)
                    got.add(int(m[1], 0) // 4 - 1 if q.mnemonic == "mov" and m and not push else None)
                else:
                    todo.append(k)
    return got.pop() if len(got) == 1 else None


def vector_stores(md, path, names):
    """which numbers of the three behind albw_s012_get() an i386 function of ours writes: what it stores through the address that this call gives"""
    e = elf32.Elf(path)
    y = next((y for y in e.syms if y[0] in names and y[5]), None)
    if y is None:
        return frozenset()
    called = {o - y[1]: e.syms[i][0] for o, _, i in e.rels(y[5])}
    size, out, holds_it, regs = max(q[2] for q in e.syms if (q[5], q[1]) == (y[5], y[1])), set(), set(), ("eax", "ecx", "edx", "ebx", "esi", "edi", "ebp")
    for x in md.disasm(e.data(y[5])[y[1]:y[1] + size], 0):
        to, _, rest = x.op_str.partition(", ")
        m = re.match(r"(\w+) ptr \[(e\w\w)(?: \+ (\w+))?\]", to)
        if m and m[2] in holds_it and rest and x.mnemonic not in ("cmp", "test", "ucomiss", "comiss"):
            n = int(m[3] or "0", 0) // 4
            out |= set(range(n, min(3, n + {"xmmword": 4, "qword": 2}.get(m[1], 1))))
        if x.mnemonic == "call":
            holds_it = holds_it - {"eax", "ecx", "edx"} | ({"eax"} if called.get(x.address + 1) == "albw_s012_get" else set())
        elif x.mnemonic == "mov" and to in regs and rest in holds_it:
            holds_it.add(to)
        else:
            holds_it -= {md.reg_name(r) for r in x.regs_access()[1]}
    return frozenset(out)


UNKNOWN = 2                                     # see effect


def effect(x, n=0, m=0):
    """(reads, writes, stop) of r0 and s0 (or r<n>, s<m>, under those names) for the common ARM instructions; jumps and unknown ones (UNKNOWN: it may read what has the number of
    one of its registers) stop a scan"""
    rd, wr = set(), set()
    unknown = {"r0"} if n in (x >> 16 & 15, x >> 12 & 15, x >> 8 & 15, x & 15) else set(), set(), UNKNOWN
    cond, op = x >> 28, x >> 25 & 7
    f16, f12, f8, f0 = x >> 16 & 15, x >> 12 & 15, x >> 8 & 15, x & 15
    load = x & 0x00100000
    if cond == 15:
        return rd, wr, True
    if op == 0 and x & 0x90 == 0x90:
        if x & 0x60:                                                           # ldrh, strh, ldrsb, ldrsh, ldrd, strd
            two = not load and x & 0x40
            own = f12 == n or two and f12 == n - 1
            if f16 == n or not x & 0x00400000 and f0 == n or own and not (load or two and not x & 0x20):
                rd.add("r0")
            if own and (load or two and not x & 0x20):
                wr.add("r0")
        elif x & 0x0F000000:                                                   # ldrex, strex (of a pair as well); swp
            load, two = x & 0x00900000 == 0x00900000, x & 0x00E00000 == 0x00A00000
            if f16 == n or not load and n in (f0, f0 + two):
                rd.add("r0")
            if n in (f12, f12 + (two and load)):
                wr.add("r0")
        else:                                                                  # mul, mla, umull ...
            more = x & 0x00F00000 == 0x00400000                                # umaal
            if f0 == n or f8 == n or f12 == n and (x & 0x00200000 or more) or f16 == n and (x & 0x00A00000 == 0x00A00000 or more):
                rd.add("r0")
            if f16 == n or f12 == n and (x & 0x00800000 or more):
                wr.add("r0")
    elif op in (0, 1):
        if x & 0x0FFFFFD0 == 0x012FFF10:                                       # bx, blx
            return {"r0"} if f0 == n else rd, wr, True
        o = x >> 21 & 15
        if 8 <= o <= 11 and not load:                                          # msr, movw, clz ...
            if op == 1 and o in (8, 10):
                if f12 == n:
                    (rd if o == 10 else wr).add("r0")
            elif x & 0x0FFF0FF0 == 0x016F0F10:
                if f0 == n:
                    rd.add("r0")
                if f12 == n:
                    wr.add("r0")
            elif op == 0 and x & 0x90 == 0x80:                                 # smlabb, smulwt, smlalbb ...
                if f0 == n or f8 == n or f12 == n and (o in (8, 10) or o == 9 and not x & 0x20) or f16 == n and o == 10:
                    rd.add("r0")
                if f16 == n or f12 == n and o == 10:
                    wr.add("r0")
            elif op == 0 and x & 0xF0 == 0x50:                                 # qadd ...
                if f0 == n or f16 == n:
                    rd.add("r0")
                if f12 == n:
                    wr.add("r0")
            elif x & 0x0FFFFF00 != 0x0320F000:                                 # (nop and its like)
                return unknown
        else:
            if o not in (13, 15) and f16 == n or op == 0 and (f0 == n or x & 0x10 and f8 == n):
                rd.add("r0")
            if not 8 <= o <= 11 and f12 == n:
                wr.add("r0")
            if f12 == 15 and not 8 <= o <= 11:
                return rd, wr, True
    elif op in (2, 3):
        if op == 3 and x & 0x10:                                               # uxtb, rev, ssat, uadd8 ...: Rd, Rm (Rn); smlad, smmul, usad8: Rd, Rm, Rs (Rn)
            if x & 0x0F000000 == 0x06000000:
                if f0 == n or f16 == n and x & 0x0F8000F0 != 0x06800030 and x & 0x0FA00030 != 0x06A00010:            # (else a number, or 15)
                    rd.add("r0")
                if f12 == n:
                    wr.add("r0")
            elif x & 0x0F800000 == 0x07000000 or x & 0x0FF000F0 == 0x07800010:
                more = x & 0x00F00000 == 0x00400000                            # smlald
                if f0 == n or f8 == n or f12 == n or f16 == n and more:
                    rd.add("r0")
                if f16 == n or f12 == n and more:
                    wr.add("r0")
            else:
                return unknown
        else:
            if f16 == n or op == 3 and f0 == n or f12 == n and not load:
                rd.add("r0")
            if f12 == n and load:
                wr.add("r0")
            if f12 == 15 and load:
                return rd, wr, True
    elif op == 4:
        if f16 == n or x >> n & 1 and not load:
            rd.add("r0")
        if x >> n & 1 and load:
            wr.add("r0")
        if x & 0x8000 and load:
            return rd, wr, True
    elif op == 5:
        return rd, wr, True
    elif op == 6:                                                              # vldr, vstr, vldm, vstm; vmov of two registers
        if x & 0x0FE00000 == 0x0C400000:
            for f in (f12, f16):
                if f == n:
                    (wr if load else rd).add("r0")
            one = (f0 << 1 | x >> 5 & 1) if f8 == 10 else (x >> 5 & 1) << 5 | f0 << 1
            if one <= m < one + 2:
                (rd if load else wr).add("s0")
        elif f16 == n:
            rd.add("r0")
        first = (f12 << 1 | x >> 22 & 1) if f8 == 10 else (x >> 22 & 1) << 5 | f12 << 1
        many = f8 - 9 if x & 0x01200000 == 0x01000000 else x & 0xFF            # (vldr, vstr; the others say how many)
        if f8 in (10, 11) and first <= m < first + many and x & 0x0FE00000 != 0x0C400000:
            (wr if load else rd).add("s0")
    elif x & 0x01000000:
        return rd, wr, True                                                    # svc
    elif f8 in (10, 11) and not x & 0x10:                                      # VFP arithmetic
        o1 = x >> 20 & 11
        dbl, turn = f8 == 11, f16 if o1 == 11 else 0                           # (vcvt: a double of a float or a whole number, or one of those of a double)
        has = lambda f, b, two: m >> 1 == b << 4 | f if two else m == f << 1 | b
        sd, sm = has(f12, x >> 22 & 1, dbl != (turn == 7) and turn not in (12, 13)), has(f0, x >> 5 & 1, dbl and turn != 8)
        if o1 == 11:                                                           # one operand; compare; convert
            if sm and f16 != 5 and x & 0x40:
                rd.add("s0")
            if sd:
                (rd if f16 in (4, 5) else wr).add("s0")
        else:
            if has(f16, x >> 7 & 1, dbl) or sm or o1 in (0, 1) and sd:
                rd.add("s0")
            if sd:
                wr.add("s0")
    elif f8 == 10 and x & 0x7F == 0x10:                                        # vmov of one register, vmrs
        if x & 0x00E00000 == 0:
            sn = f16 << 1 | x >> 7 & 1
            if sn == m:
                (rd if load else wr).add("s0")
            if f12 == n:
                (wr if load else rd).add("r0")
        elif f12 == n:
            (wr if load else rd).add("r0")
    elif x & 0x0F000010 == 0x0E000010:                                         # mrc, mcr
        if f12 == n:
            (wr if load else rd).add("r0")
    else:
        return unknown
    if cond != 14:                                                             # (a conditional write may not happen)
        wr = set()
    return rd, wr, False


def low_byte(x):
    """does the ARM instruction x, which reads r0, only look at its lowest byte: strb, uxtb, sxtb (not of a turned one), and or tst with up to FF, lsl #24"""
    return (x & 0x0C50F000 == 0x04400000 and x >> 16 & 15 and not (x & 0x02000000 and not x & 15) or x & 0x0FFF0FFF in (0x06EF0070, 0x06AF0070)
            or x & 0x0FEF0F00 in (0x02000000, 0x03000000) or x & 0x0FE00FFF == 0x01A00C00)


STATES = [sum(1 << f for f in range(16) if holds(cc, f)) for cc in range(15)] + [0xFFFF]      # {condition: the states of the flags in which it holds, as bits}
ZERO = sum(1 << f for f in range(16) if f & 12 != 12)                          # (a 0 is not below 0; and two equal numbers differ by nothing, without an overflow)
EQUAL = sum(1 << f for f in range(16) if f & 12 != 12 and f & 5 != 5)
WATCHED = "r0", "r1", "s0", "s1", "s2", "r2", "r3"


def uses(x, had={}):
    """What the instruction x does, if it runs, to WATCHED: (those it reads, those it writes, whether it only asks if r0 is 0, only looks at its lowest byte, the states of the flags
    that it can lead to, 0: it does not set them, is it one after which nothing is known)"""
    got = had.get(x & 0x0FFFFFFF)
    if got is None:
        y, rd, wr = x & 0x0FFFFFFF | 0xE0000000, [], []
        for i, q in enumerate(WATCHED):
            l, (r, w, stop) = q[0] + "0", effect(y, *((int(q[1]), 0) if q[0] == "r" else (0, int(q[1]))))
            rd += [i] * (l in r)
            wr += [i] * (l in w)
        flags = x & 0x0C100000 == 0x00100000 and x & 0x02000090 != 0x90 or x & 0x0FE000F0 in (0x00100090, 0x00300090) or x & 0x0FFFFFFF == 0x0EF1FA10
        flags = 0 if not flags else EQUAL if x & 0x0FFFFFFF == 0x0EF1FA10 or x & 0x0C000000 == 0 and x >> 21 & 15 in (2, 3, 10) and x & 0x02000090 != 0x90 else ZERO
        got = had[x & 0x0FFFFFFF] = rd, wr, x & 0x0FDF0FFF in (0x03500000, 0x03100000), low_byte(y), flags, stop
    return got


def filled(w, k):
    """Does word k of the program keep one part of a word for a structure of which only the other part is set: lsr r, x, #16 with lsl r, r, #16 soon after it, orr or bic r, x, #255.
    Mostly nobody has set the first part, and it is what the last call has left there: whether it means something cannot be told"""
    return w[k] & 0x0FF00FFF in (0x038000FF, 0x03C000FF) or w[k] & 0x0FFF0FF0 == 0x01A00820 and any(y & 0x0FFFFFFF == 0x01A00800 | (w[k] >> 12 & 15) * 0x1001 for y in w[k + 1:k + 8])


def pushes(x):
    """push, vpush"""
    return x & 0x0FFF0000 == 0x092D0000 or x & 0x0FBF0E00 == 0x0D2D0A00


# Two functions of the game (0068FDFC, 0069021C) use a register that they have not set when a track of an animation says that it has no number (EU 690040, 6900A4, 690440, 69049C): they
# store it, or take it for the number of a picture. What is left there from before is no result of the function that has left it.
NOT_SET = {0x690044: 3, 0x6900A8: 2, 0x690444: 3, 0x6904A0: 3}                 # {the branch (EU) that is taken then: the number in WATCHED of the register that would have been set}


class After:
    """what the code does from some place on with what is in WATCHED there, on every way it can go, for a while"""
    MORE, WHOLE, PART, PART1 = 7, 8, 9, 10                                     # r0 for more than the question whether it is 0; more of it than its lowest byte; a part of r0, of r1: see filled

    def __init__(self, g, known=None):
        """known: {address: what takes() has found}, for all functions"""
        self.given, self.lost, self.guess, self.asked, self.back, self.sites = {}, False, {}, set(), {}, None
        self.g, self.got = g, known if known is not None else {g.addr(0x00590DEC): [2, 3]}                     # (fmodf: two floats. The library's code behind it hands on more, in ways of its own)
        if known is not None:
            return

    def target(self, k):
        """word k of the program is a branch: the number of the word that it leads to"""
        return k + 2 + (((self.g.words[k] & 0xFFFFFF) ^ 0x800000) - 0x800000)

    def takes(self, t):
        """those that the function at t reads as it gets them, also through those that it calls (which may call it: they are all asked until no answer changes)"""
        if t in self.got:
            return self.got[t]
        self.asked.add(t)
        if self.guess:                                                         # asked on the way: what is known of it so far
            return self.guess.get(t, ())
        g, lost, by, todo = self.g, self.lost, collections.defaultdict(set), collections.deque([t])            # by: {function: those whose answer rests on its own}
        self.guess = {t: ()}
        while todo:
            u, self.asked = todo.pop(), set()
            looks = u in g.known and u not in g.thumb and u >= LIBRARY and u not in g.helper and u != g.panic
            if looks and u not in self.back:
                self.back[u] = {WATCHED.index("r%d" % r) for r in read_back(g.fn(u))} | {WATCHED.index(r) for r in (self.sites.hands_on(g.fn(u)) if self.sites else ())}
            now = sorted(self.back[u] | {q for q in self.look(u - TEXT >> 2, entry=True)[0] if q < len(WATCHED)}) if looks else []
            for v in self.asked:
                by[v].add(u)
                if v not in self.guess:
                    self.guess[v] = ()
                    todo.append(v)
            if now != list(self.guess[u]):
                self.guess[u] = now
                todo.extendleft(v for v in by[u] if v not in todo)             # (after those that nobody has looked at yet)
        self.got.update((u, list(now)) for u, now in self.guess.items())
        self.guess, self.lost = {}, lost
        return self.got[t]

    def gives(self, a, q, deep=5):
        """Does the function at a leave something in register q (its number in WATCHED) on purpose: on every way out what nothing in it reads, set by itself or by a function that it
        calls. Also through the functions that it jumps to. (No when it cannot be told.)"""
        a = self.g.canon(a)
        if (a, q, deep) not in self.given:
            self.given[a, q, deep] = False
            if deep and a in self.g.known and a not in self.g.thumb and a >= LIBRARY:
                f, words, some = self.g.fn(a), self.g.words, set()
                sets = [k for k in (p - TEXT >> 2 for p in f.reach) if words[k] >> 28 != 15 and (
                    self.gives(TEXT + 4 * self.target(k), q, deep - 1) if words[k] & 0x0F000000 == 0x0B000000 else not is_call(words[k]) and q in uses(words[k])[1])]
                tails = bool(f.tails) and all(self.gives(to, q, deep - 1) for _, to in f.tails)
                self.lost = False
                as_it_was = q in self.look(a - TEXT >> 2, 400, True)[1]
                for k in sets if not as_it_was else ():
                    read, back = self.look(k + 1, 400)
                    some |= {q in read} if q in back else set()
                self.given[a, q, deep] = not as_it_was and not self.lost and (some == {False} or not some and tails)
        return self.given[a, q, deep]

    def look(self, start, left=128, entry=False):
        """(those that are read, those that are still there when the function ends) from word `start` of the program on: numbers in WATCHED, MORE, WHOLE, PART. entry: there a
        function begins, which pushes more registers than it has got something in"""
        g, w, home = self.g, self.g.words, self.g.within(TEXT + 4 * start)
        some = range(len(WATCHED))
        read, back, seen, todo = set(), set(), {}, collections.deque([(start, [0xFFFF for _ in some])])           # for each: the flags' states in which it is still what it was
        while todo and left:
            k, has = todo.popleft()                                            # (all ways in turn: a long one leaves the others their share)
            old = seen.get(k, [0 for _ in some])
            has = [a & ~b for a, b in zip(has, old)]
            if not any(has) or not 0 <= k < RO - TEXT >> 2:
                continue
            seen[k], left = tuple(a | b for a, b in zip(has, old)), left - 1
            x = w[k]
            if x in (0xE1A00000, NOP):                                         # (mov r0, r0: nothing)
                todo.append((k + 1, has))
                continue
            runs = STATES[x >> 28]
            now, rest = [a & runs for a in has], [a & ~runs for a in has]      # when it runs, when not
            if x >> 28 == 15 or is_call(x) or x & 0x0F000000 == 0x0A000000:
                to = g.canon(TEXT + 4 * self.target(k)) if x & 0x0E000000 == 0x0A000000 and x >> 28 != 15 else 0
                if x & 0x0F000000 == 0x0A000000 and x >> 28 != 15 and to not in g.begins:                          # (code that several share goes on as this one's)
                    todo.append((self.target(k), [0 if q == NOT_SET.get(TEXT + 4 * k) else a for q, a in enumerate(now)]))
                else:                                                          # handed to the next function as it is: one that takes it makes use of it
                    q = (0, 1, 5, 6)[x & 15] if x & 0x0FFFFFD0 == 0x012FFF10 and x & 15 < 4 else None
                    if q is not None and now[q]:                               # (blx r0: it is that function)
                        read |= {q} | ({self.MORE, self.WHOLE} if q == 0 else set())
                    read.update(*({q} | ({self.MORE, self.WHOLE} if q == 0 else set()) for q in self.takes(to) if now[q]))
                stay = ~g.sets(to) if to and is_call(x) else 0                 # (and what that one leaves alone is still there behind it)
                todo.append((k + 1, [b | (a if stay >> bit & 1 else 0) for a, b, bit in zip(now, rest, (0, 1, 16, 17, 18, 2, 3))]))
                continue
            rd, wr, asks, low, flags, stop = uses(x)
            if filled(w, k):
                read |= {part for q, part in ((0, self.PART), (1, self.PART1)) if q in rd and now[q]}
                rd = ()
            for q in rd if not (pushes(x) and (entry or g.within(TEXT + 4 * k) != home)) else ():                      # (so does the next one, into which the code runs on)
                if now[q]:
                    read |= {q} | ({self.MORE} if q == 0 and not asks else set()) | ({self.WHOLE} if q == 0 and not low else set())
            if x & 0x0FFFFFFF in (0x012FFF1E, 0x01A0F00E) or x & 0x0E108000 == 0x08108000 or x & 0x0FFFF000 == 0x049DF000:          # bx lr, mov pc, lr; pop {.., pc}; ldr pc, [sp], #n
                back |= {q for q in some if now[q]} | ({self.MORE, self.WHOLE} if now[0] else set())
            elif stop:                                                         # (a jump that is not followed)
                self.lost = True
            if stop:
                now = [0 for _ in some]
            now = [0 if q in wr or not a else flags or a for q, a in enumerate(now)]
            todo.append((k + 1, [a | b for a, b in zip(now, rest)]))
        self.lost = self.lost or bool(todo)
        return read, back


def results_used(g, after=None):
    """{EU address: [calls after which r0 is read, ... s0, calls, ... r1, ... r0 for more than a test for 0, ... more of r0 than its lowest byte, ... s1,
    ... s2, ... r0 by the caller itself, ... a part of r0 that may mean nothing (filled), ... of r1]}. One that hands the result on, as its own, counts when its callers read
    that, but not for the last three numbers."""
    out, on = collections.defaultdict(lambda: [0] * 11), {q: collections.defaultdict(set) for q in (0, 1, 3, 4, 5, 6, 7)}
    owner, after = lambda i: g.starts[bisect.bisect_right(g.starts, TEXT + 4 * i) - 1], after or After(g)
    place = {0: 0, 1: 3, 2: 1, 3: 6, 4: 7, After.MORE: 4, After.WHOLE: 5}      # {number here: that in the list}
    for i, x in enumerate(g.words):
        if x >> 28 == 15 or x & 0x0E000000 != 0x0A000000:
            continue
        t = g.canon(TEXT + 4 * after.target(i))
        if t not in g.end or t == g.panic:                                     # (nothing comes after that one)
            continue
        if not x & 0x01000000:                                                 # a jump to another function: its result is this one's
            for q in on.values():
                if owner(i) != t:
                    q[t].add(owner(i))
            continue
        read, back = after.look(i + 1)
        u = out[t]
        u[2] += 1
        u[8] += 0 in read
        u[9] += After.PART in read
        u[10] += After.PART1 in read
        for q in read & place.keys():
            u[place[q]] += 1
        for q in back & place.keys() - read:
            on[place[q]][t].add(owner(i))
    for q, handed in on.items():
        new = True
        while new:
            new = False
            for t, by in handed.items():
                more = [c for c in by if c in out and out[c][q]]
                if more and not out[t][q]:
                    out[t][q], new = len(more), True
    return {k: list(v) for k, v in out.items()}


def result_use(g, at):
    """what the code after the call at `at` does with r0: 'bool' (compares it with 0 or 1, stores a byte, turns it round), 'address', or None"""
    regs = {0}
    for a in range(at + 4, min(at + 4 + 4 * 40, RO), 4):
        x = g.word(a)
        c, op, rn, rd, rm = x >> 28, x >> 25 & 7, x >> 16 & 15, x >> 12 & 15, x & 15
        if x in (0xE1A00000, 0xE320F000):
            continue
        if is_call(x):
            regs -= {0, 1, 2, 3, 12}                                           # (it may be kept for later)
        elif c == 15 or x & 0x0E000000 == 0x0A000000 or x & 0x0FFFFFD0 == 0x012FFF10:
            return None
        elif x & 0x0FF00FF0 == 0x01A00000 and rm in regs:                      # mov
            regs.add(rd)
        elif x & 0x0FF00000 == 0x03500000 and rn in regs:                      # cmp r, #n
            b = a + 4 + 4 * (g.word(a + 4) == NOP)
            if x & 0xFFF == 0 and g.word(b) >> 24 == 0x1B and kept(g, b + 4):
                return "address"                                               # new and a constructor: cmp r0, #0; blne f; str r0, [...] or mov r, r0
            return "bool" if x & 0xFFF in (0, 1) and not address(g, a + 4, regs) else None
        elif x & 0x0FE00FFF in (0x02200001, 0x02000001) and rn in regs:        # eor, and with #1
            return "bool"
        elif op in (2, 3) and not (op == 3 and x & 16):
            if rn in regs:
                return "address"
            if rd in regs and x & 0x00500000 == 0x00400000:                    # strb
                return "bool"
            if x & 0x00100000:
                regs.discard(rd)
        elif op == 0 and x & 0x90 == 0x90 and x & 0x60 and rn in regs or op in (4, 6) and rn in regs:
            return "address"
        elif op == 4 and x & 0x00100000:
            regs -= {i for i in range(16) if x >> i & 1}
        elif op in (0, 1) and x & 0x01800000 != 0x01000000:
            if rn in regs and x >> 21 & 15 != 13:
                return None
            regs.discard(rd)
        if not regs:
            return None
    return None


def constructor(g, at):
    """is the call at `at` that of a constructor right after new: cmp r0, #0; blne"""
    return g.word(at) >> 24 == 0x1B and 0xE3500000 in (g.word(at - 4), g.word(at - 8) if g.word(at - 4) == NOP else 0)


def kept(g, a):
    """is r0 stored or copied in the next instructions"""
    for a in range(a, min(a + 4 * 6, RO), 4):
        x = g.word(a)
        if x & 0x0C50F000 == 0x04000000 and x & 0x02000010 != 0x02000010 or x & 0x0FF00FFF == 0x01A00000 and x >> 12 & 15:
            return True
        rd, wr, stop = effect(x)
        if stop or "r0" in wr:
            return False
    return False


def address(g, a, regs):
    """is one of the registers used as an address in the next instructions (in a straight line, conditional ones included), or kept as a word, for which
    it may be used later"""
    for a in range(a, min(a + 4 * 12, RO), 4):
        x = g.word(a)
        op, rn, rd, rm = x >> 25 & 7, x >> 16 & 15, x >> 12 & 15, x & 15
        if x >> 28 != 15 and rn in regs and (op in (2, 4, 6) or op == 3 and not x & 16 or op == 0 and x & 0x90 == 0x90 and x & 0x60):
            return True
        if x >> 28 != 15 and op == 2 and not x & 0x00500000 and rd in regs:    # str
            return True
        if x & 0x0FF00FF0 == 0x01A00000 and rm in regs or x & 0x0FE00000 in (0x02800000, 0x02400000) and rn in regs:     # mov, add #n, sub #n
            regs = regs | {rd}
        else:
            regs = {r for r in regs if not written(x) >> r & 1}
        if x & 0x0F000000 == 0x0B000000 or x >> 28 == 14 and x & 0x0F000000 == 0x0A000000:
            return False
    return False
