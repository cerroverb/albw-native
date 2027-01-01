"""Signatures of the game functions' definitions, from clang's own intermediate code: for every parameter its place on the
PC's stack (i386 cdecl) and in the game (ARM registers: param_N and fparam_K name them; otherwise the calling convention)."""
import concurrent.futures as cf
import functools
import glob
import hashlib
import json
import os
import re
import subprocess
import tempfile

DEFINE = re.compile(r"^define\s+(?P<head>[^@]+?)\s+@(?P<name>\"[^\"]+\"|[\w.$]+)\(", re.M)
TYPEDEF = re.compile(r"^(%[\w.\"$:<>, *&-]+?) = type (.*)$", re.M)
BASE = ["clang", "--target=i686-linux-gnu", "-S", "-emit-llvm", "-O0", "-g0", "-w", "-fno-common", "-fno-exceptions",
        "-fno-discard-value-names", "-Xclang", "-disable-O0-optnone", "-ferror-limit=3", "-o", "-"]
C_FLAGS = ["-std=gnu11", "-Wno-error=implicit-function-declaration", "-Wno-error=int-conversion", "-Wno-error=incompatible-pointer-types",
           "-Wno-error=incompatible-function-pointer-types", "-Wno-error=return-type"]


def split_top(s):
    out, d, cur = [], 0, ""
    for ch in s:
        d += (ch in "([{<") - (ch in ")]}>")
        if ch == "," and d == 0:
            out.append(cur.strip())
            cur = ""
        else:
            cur += ch
    return out + ([cur.strip()] if cur.strip() else [])


class Types:
    """sizes of LLVM types on i386"""

    def __init__(self, text):
        self.named = {m[1]: m[2] for m in TYPEDEF.finditer(text)}

    def size(self, t, depth=0):
        """(size, alignment, [leaf types])"""
        t = t.strip()
        if depth > 12:
            return 0, 1, []
        for k, v in (("i1", 1), ("i8", 1), ("i16", 2), ("i32", 4), ("float", 4), ("ptr", 4), ("i64", 8), ("double", 8), ("x86_fp80", 12)):
            if t == k:
                return v, min(v, 4), [t]
        if t.endswith("*"):
            return 4, 4, ["ptr"]
        m = re.match(r"\[(\d+) x (.*)\]$", t)
        if m:
            s, a, l = self.size(m[2], depth + 1)
            return s * int(m[1]), a, l * min(int(m[1]), 8)
        if t in self.named:
            return self.size(self.named[t], depth + 1)
        packed = t.startswith("<{")
        if packed or t.startswith("{"):
            off, al, leaves = 0, 1, []
            for x in split_top(t[2:-2] if packed else t[1:-1]):
                s, a, l = self.size(x, depth + 1)
                a = 1 if packed else a
                off = (off + a - 1) & -a
                off, al, leaves = off + s, max(al, a), leaves + l
            return (off + al - 1) & -al, al, leaves
        return 0, 1, []


def params_text(text, at):
    d = 0
    for k in range(at, len(text)):
        d += (text[k] == "(") - (text[k] == ")")
        if d == 0:
            return text[at + 1:k]
    return ""


NARROW = {"i1": 1, "i8": 1, "i16": 2}


def asks(text):
    """the definitions that load a _Bool (other bytes are made an int first) or call a function that gives one, themselves or in another definition of this text
    that they call"""
    out, calls = set(), {}
    for m in DEFINE.finditer(text):
        body, n = text[m.end():text.find("\n}", m.end())], m["name"]
        calls[n] = set(re.findall(r"\bcall [^@\n]*@(\"[^\"]+\"|[\w.$]+)\(", body))
        if re.search(r"= (icmp ne i8 \S+, 0|trunc (nuw )?i8 \S+ to i1|(tail )?call [^@\n]*\bi1 @)", body):
            out.add(n)
    while True:
        more = {n for n, to in calls.items() if n not in out and to & out}
        if not more:
            return out
        out |= more


def parse(text):
    """{definition's name: signature}"""
    types, out, yes = Types(text), {}, asks(text)
    for m in DEFINE.finditer(text):
        ps, va, sret, bools, signed = [], False, False, [], []
        for p in split_top(params_text(text, m.end() - 1)):
            if p == "...":
                va = True
                continue
            nm = re.search(r"%([\w.$]+)$", p)
            nm = nm[1] if nm else ""
            if " sret(" in p:                                                  # (the 3DS gives one word in r0 and up to four floats in s0 and on)
                n, _, leaves = types.size(re.search(r" sret\((.*?)\)(?: |$)", p)[1])
                sret = "registers" if n <= 4 or len(leaves) <= 4 and set(leaves) == {"float"} else True
                continue
            b = re.search(r"\bbyval\((.*?)\)(?: |$)", p)
            if b:
                s, _, leaves = types.size(b[1])
                hfa = bool(leaves) and set(leaves) == {"float"} and len(leaves) <= 4 and not b[1].startswith(("%union.", '%"union.'))
                ps.append(["b", nm, 0, (s + 3) // 4, hfa])
                continue
            t = p.split()[0]
            k = {"float": "f", "double": "d", "i64": "l", "x86_fp80": "x"}.get(t, "i")
            bools += [len(ps)] if t == "i1" else []
            signed += [len(ps)] if " signext" in p else []
            ps.append([k, nm, NARROW.get(t, 0), {"l": 2, "d": 2, "x": 3}.get(k, 1), False])
        r = m["head"].split()[-1]
        rk = "v" if r == "void" else {"float": "f", "double": "d", "i64": "l"}.get(r, "i")
        if r.endswith("}") or r.startswith("{"):
            rk = "l"
        out[m["name"].strip('"')] = place({"ret": rk, "rw": NARROW.get(r, 0), "rs": "signext" in m["head"], "bool": r == "i1", "yes": m["name"] in yes, "va": va, "sret": sret, "bools": bools, "signed": signed, "p": ps})
    return out


def place(sig):
    """adds to every parameter its i386 slot (bytes) and its words' places in the game"""
    slot = 4 if sig["sret"] else 0
    named = all(re.fullmatch(r"f?param_\d+", p[1]) and p[3] == 1 for p in sig["p"])
    nr, sp, free, full = 1 if sig["sret"] else 0, 0, set(range(16)), False
    for p in sig["p"]:
        k, nm, _, words, hfa = p[:5]
        if named:
            n = int(re.search(r"\d+", nm)[0])
            loc = ["s%d" % n] if nm[0] == "f" else ["r%d" % (n - 1)] if n <= 4 else ["k%d" % (n - 5)]
        elif k in "fd" or hfa:
            need = 2 if k == "d" else words
            got = None
            if not full:
                for a in range(0, 17 - need, 2 if k == "d" else 1):
                    if all(a + i in free for i in range(need)):
                        got = a
                        break
            if got is None:
                full = True
                sp += sp & 1 if k == "d" else 0
                loc = ["k%d" % (sp + i) for i in range(need)]
                sp += need
            else:
                free -= set(range(got, got + need))
                loc = ["s%d" % (got + i) for i in range(need)]
        else:
            if k == "l":
                nr += nr & 1
                if nr > 2:
                    nr = 4
                    sp += sp & 1
            loc = []
            for _ in range(words):
                if nr < 4:
                    loc.append("r%d" % nr)
                    nr += 1
                else:
                    loc.append("k%d" % sp)
                    sp += 1
        p += [slot, loc]
        slot += 4 * words
    sig["slots"] = slot
    return sig


def one(job):
    """(key, signatures or None, the headers it includes, what the compiler complains of)"""
    key, cmd, src = job
    with tempfile.TemporaryDirectory(prefix="sbs_sig.") as tmp:
        r = subprocess.run(cmd + ["-MD", "-MT", "x", "-MF", tmp + "/d", src], capture_output=True, text=True, errors="replace")
        heads = []
        if r.returncode == 0:
            with open(tmp + "/d") as f:
                heads = f.read().replace("\\\n", " ").split()[1:]
    return key, parse(r.stdout) if r.returncode == 0 else None, [os.path.normpath(p) for p in heads if p != src], r.stderr[:300]


def commands(tree):
    """[(source path, clang command)] of every game function's source, as the PC build compiles it"""
    dec = tree + "/build/decomp"
    inc = ["-include", tree + "/native/albw_native.h", "-I", dec + "/shared/include"]
    out = []
    for o in json.load(open(dec + "/report.json"))["objects"]:
        rel = o.split("/build/decomp/obj/", 1)[1][:-len(".final.o")]
        src = dec + "/" + rel
        cpp = rel.endswith((".cpp", ".cc", ".cxx"))
        out.append((src, BASE + inc + ["-I", os.path.dirname(src), "-DALBW_V4"]
                    + (["-x", "c++", "-std=gnu++11", "-fno-threadsafe-statics"] if cpp else C_FLAGS)))
    sdl = ["-I" + p for p in sorted(glob.glob(tree + "/build/deps/*/include")) if os.path.isdir(p + "/SDL3")][:1]
    for d in ("game", "robust", "gameplay", "compilefix", "framework", "core", "hot", "route", "sdk", "runtime"):
        p = tree + "/native/" + d
        ex = ["-DALBW_LINK_GAME_003E6AA8", "-DALBW_V4"] + ["-I%s/native/%s" % (tree, x) for x in ("route", "robust", "gameplay", "compilefix", "framework", "core", "hot")] + inc
        for f in sorted(os.listdir(p)):
            if f.endswith(".c"):
                out.append((p + "/" + f, BASE + ["-I" + tree + "/native/include"] + (ex if d not in ("sdk", "runtime") else sdl) + C_FLAGS))
    return out


def flags(tree):
    inc = ["-I%s/native/%s" % (tree, x) for x in ("include", "route", "robust", "gameplay", "compilefix", "framework", "core", "hot")]
    return ["-DALBW_LINK_GAME_003E6AA8", "-DALBW_V4", *inc, "-include", tree + "/native/albw_native.h", "-I", tree + "/build/decomp/shared/include", *C_FLAGS]


def compile_c(tree, src, out, unset="zero", keep=False):
    """compiles a C file of the game's functions as tools/link.sh does. unset: what locals start with that nobody sets (pattern: FF bytes); keep: not when `out` has
    been made of the same text, headers included, by the same compiler"""
    cmd = ["clang", "--target=i686-linux-gnu", "-O2", "-w", "-fno-strict-aliasing", "-msse2", "-mfpmath=sse", "-ffp-contract=off",
           "-fstack-protector-strong", "-fwrapv", "-ftrivial-auto-var-init=" + unset, *flags(tree)]
    key = None
    if keep:
        text = subprocess.run(cmd + ["-E", src], capture_output=True, check=True).stdout
        key = hashlib.sha1(text + " ".join([version(), *cmd]).encode()).hexdigest()
        if os.path.exists(out) and os.path.exists(out + ".key"):
            with open(out + ".key") as f:
                if f.read() == key:
                    return
            os.remove(out + ".key")
    subprocess.run(cmd + ["-c", src, "-o", out], check=True)
    if key:
        with open(out + ".key", "w") as f:
            f.write(key)


@functools.lru_cache(None)
def version():
    return subprocess.run(["clang", "--version"], capture_output=True, text=True, check=True).stdout


def build(tree, src, out, unset="zero"):
    """compiles a corrected text that is not part of a build yet -> {name: signature}"""
    compile_c(tree, src, out, unset)
    r = subprocess.run(BASE + flags(tree) + [src], capture_output=True, text=True, errors="replace", check=True)
    return parse(r.stdout)


def digest(path):
    with open(path, "rb") as f:
        return hashlib.sha1(f.read()).hexdigest()


def load(tree, cache, jobs=6, only=None, log=lambda *a: None):
    """{source path: {name: signature}}; only sources that changed, or a header of which did, are compiled again (all of them when this file has changed).
    What could not be compiled is tried again every time."""
    own, old, known = digest(__file__), {}, {}
    if os.path.exists(cache):
        with open(cache) as f:
            d = json.load(f)
        if d.get("own") == own:
            old = d["sources"]

    def head(p):
        if p not in known:
            known[p] = digest(p) if os.path.exists(p) else ""
        return known[p]

    want, todo = {}, []
    for src, cmd in commands(tree):
        if only and src not in only:
            continue
        rel = os.path.relpath(src, tree)
        h, was = digest(src), old.get(rel)
        if was and was[0] == h and all(head(p) == x for p, x in was[1].items()):
            want[rel] = was
        else:
            todo.append(((rel, h), cmd, src))
    if todo:
        log("signatures: %d sources to read" % len(todo))
        bad = []
        with cf.ThreadPoolExecutor(jobs) as ex:
            for (rel, h), sig, heads, said in ex.map(one, todo, chunksize=8):
                if sig is None:
                    bad.append((rel, said))
                    old.pop(rel, None)
                else:
                    want[rel] = [h, {p: head(p) for p in heads}, sig]
        for x in bad[:3]:
            log("signatures: could not compile %s: %s" % x)
        if len(bad) < len(todo):
            tmp = cache + ".%d" % os.getpid()
            with open(tmp, "w") as f:
                json.dump({"own": own, "sources": {**old, **want}}, f)
            os.replace(tmp, cache)
    return {k: v[2] for k, v in want.items()}
