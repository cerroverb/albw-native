#!/usr/bin/env python3
"""A number written into a call for a parameter that is a word of bits (no ROM, no build; BOOT_LOG 249).

Ghidra names the parameters that arrive in float registers fparam_N and the others, core registers
and stack, param_N. A `float param_N` is therefore a word that some function only moves or compares
as a float, and its callers hand over the bits. A caller that writes a number there

    extern int func_001E8440(int param_1,float *param_2,float param_3);
    func_001E8440(camera,point,1);              /* mov r2, #1: the callee now gets 0x3F800000 */

has it converted by C. Meant is the word: func_001E8440(camera,point,ALBW_AS_F32(1)). (0 is the same
word either way and is left alone.) Integer variables and expressions are converted, too, but are not looked for.

Looked at: the converted texts of decomp/jobs.json that no native file replaces, and the native files
that hold game code (compilefix, game, gameplay, robust, route, hot, framework, core). A parameter counts
when the file's own prototype says `float param_N`, or says float under another name while the called
function's converted text says `float param_N`.

    python3 tools/tests/int_for_float_test.py [--root DIR]

Runs its self-test first. Exit 1 with file, line and call of every finding."""
import argparse
import json
import os
import re
import sys
import tempfile

HERE = os.path.dirname(os.path.abspath(__file__))
ROOT = os.path.dirname(os.path.dirname(HERE))
sys.path.insert(0, os.path.join(ROOT, "tools"))
sys.dont_write_bytecode = True
import pmf_call_fix  # noqa: E402

NATIVE_DIRS = ("compilefix", "game", "gameplay", "robust", "route", "hot", "framework", "core")
PORT_DIRS = ("sdk", "render")                            # the port's own code: only what it replaces counts
# calls that may stay: (file, called function, argument) -> why
ALLOW = {}

RE_FUNC = re.compile(r"\bfunc_([0-9A-F]{8})\s*\(")
RE_WORD = re.compile(r"float\s+param_\d+")
RE_FLOAT = re.compile(r"(?:const\s+)?float(?:\s+\w+)?")
RE_CAST = re.compile(r"\(\s*(?:(?:un)?signed|int|uint|short|ushort|char|byte|long|ulong|float|undefined[124]?|u?int(?:8|16|32)_t|\s)+\)")
RE_NUMBER = re.compile(r"[-+~]?\s*(?:0[xX][0-9a-fA-F]+|\d+)[uUlL]*|'(?:[^'\\]|\\.[^']*)'")
RE_ZERO = re.compile(r"[-+]?\s*(?:0[xX])?0+[uUlL]*|'\\(?:x?0+)'")


def split_args(s):
    out, depth, start = [], 0, 0
    for i, ch in enumerate(s):
        if ch in "([{":
            depth += 1
        elif ch in ")]}":
            depth -= 1
        elif ch == "," and depth == 0:
            out.append((start, s[start:i]))
            start = i + 1
    if s[start:].strip() or out:
        out.append((start, s[start:]))
    return out


def calls(t):
    """[(address, position, [(position, argument)], is a declaration, is a definition)] of the func_XXXXXXXX(...) of a text
    without comments"""
    for m in RE_FUNC.finditer(t):
        depth, i = 1, m.end()
        while i < len(t) and depth:
            depth += (t[i] == "(") - (t[i] == ")")
            i += 1
        head = t[max(t.rfind(c, 0, m.start()) for c in ";{}") + 1:m.start()]
        head = re.sub(r"^\s*#.*$", "", head, flags=re.M).strip()
        # a declaration has a type before the name and nothing else; `return f(1)` and `x = f(1)` have not
        decl = bool(re.fullmatch(r"(?:\w+[\s*]+)*\w+[\s*]*", head)) and not re.match(r"(?:return|else|do|case|goto)\b", head)
        yield m[1], m.start(), [(m.end() + p, a) for p, a in split_args(t[m.end():i - 1])], decl, decl and t[i:i + 200].lstrip()[:1] == "{"


def bare_number(a):
    """is the argument a whole number other than 0, with or without brackets and casts"""
    def outer(b):
        """do the first and the last bracket belong together"""
        depth = 0
        for i, ch in enumerate(b):
            depth += (ch == "(") - (ch == ")")
            if depth == 0:
                return i == len(b) - 1
        return False
    a = a.strip()
    while True:
        b = RE_CAST.sub("", a, count=1).strip() if RE_CAST.match(a) else a
        if b.startswith("(") and outer(b):
            b = b[1:-1].strip()
        if b == a:
            break
        a = b
    return bool(RE_NUMBER.fullmatch(a)) and not RE_ZERO.fullmatch(a)


def words_of(t):
    """{address: {argument numbers that the definition calls float param_N}}"""
    return {a: {k for k, (_, x) in enumerate(args) if RE_WORD.fullmatch(x.strip())} for a, _, args, _, isdef in calls(t) if isdef}


def findings(text, words=None):
    """[(line, called address, argument number, the argument)] of a text; words: {address: argument numbers} of the called texts"""
    if "float" not in text:
        return []
    t = pmf_call_fix.mask_source(text)
    if len(t) != len(text):
        raise ValueError("mask_source moved the text")
    protos, uses = {}, []
    for addr, pos, args, decl, _ in calls(t):
        if decl:
            known = (words or {}).get(addr, ())
            hit = {k for k, (_, a) in enumerate(args) if RE_WORD.fullmatch(a.strip()) or (k in known and RE_FLOAT.fullmatch(a.strip()))}
            protos[addr] = protos.get(addr, set()) | hit
        else:
            uses.append((addr, pos, args))
    out = []
    for addr, pos, args in uses:
        for k in sorted(protos.get(addr, ())):
            if k >= len(args):
                continue
            p, a = args[k]
            lit = text[p:p + len(a)] if not a.strip() or "'" in a else a           # the mask blanks characters as well
            if bare_number(lit):
                out.append((text.count("\n", 0, pos) + 1, addr, k + 1, lit.strip()))
    return out


def self_test():
    head = ("#include \"ghidra_types.h\"\nextern int func_001E8440(int param_1,float *param_2,float param_3);\n"
            "extern int func_001E8500(int param_1,float *param_2,\n    float param_3,float fparam_0);\n"
            "void func_00000001(int *param_1)\n{\n  float fVar1;\n  /* func_001E8440(p,q,5); */\n")
    bad = ["func_001E8440(*(int *)(*param_1 + 0x18),param_1 + 2,1);", "if (x) func_001E8500(f(1,2),param_1,0x64,2);", "return func_001E8440(a,b,(100));",
           "x = func_001E8440(a,b,-1);", "func_001E8440(a,b,(int)1U);", "func_001E8440(a,b,((1)));", "func_001E8440(a,b,((int)(1)));", "func_001E8440(a,\n   b,\n   10);", "else func_001E8440(a,b,'\\x01');"]
    good = ["func_001E8440(a,param_1 + 2,ALBW_AS_F32(1));", "func_001E8440(a,b,0);", "func_001E8440(a,b,0x0);", "func_001E8440(a,1,fVar1);",
            "func_001E8500(a,b,ALBW_AS_F32(1),1);", "func_001E8440(a,b,DAT_0015b880);", "func_001E8440(a,b,1.0);", "func_00000002(a,b,1);",
            "/* func_001E8440(a,b,1); */", "func_001E8440(a,b,ALBW_AS_F32(uVar15 >> 0x20));"]
    err = []
    for s in bad:
        r = findings(head + "  " + s + "\n}\n")
        if len(r) != 1 or r[0][2] != 3 or r[0][0] != 9:
            err.append("not found, or not once in line 9: %s %s" % (s, r))
    for s in good:
        r = findings(head + "  " + s + "\n}\n")
        if r:
            err.append("found by mistake: %s %s" % (s, r))
    # a prototype with a name of its own: the called function's text tells what the parameter is
    callee = "#include \"ghidra_types.h\"\n\nvoid func_001E8440(int param_1,float *param_2,float param_3)\n\n{\n  return;\n}\n"
    own = "int func_001E8440(int cam, float *at, float bits);\nvoid f(int c, float *p) { func_001E8440(c, p, %s); }\n"
    if words_of(callee) != {"001E8440": {2}} or len(findings(own % "1", words_of(callee))) != 1 or findings(own % "ALBW_AS_F32(1)", words_of(callee)) \
            or findings(own % "1"):
        err.append("a prototype with other names")
    # the whole search on two files that are read in either order: the caller names the parameter in its own way, the called text comes from
    # the snapshot, where a native file has replaced it
    with tempfile.TemporaryDirectory(prefix="int_for_float.") as tmp:
        def put(rel, text):
            os.makedirs(os.path.dirname(os.path.join(tmp, rel)), exist_ok=True)
            with open(os.path.join(tmp, rel), "w", encoding="utf-8") as fh:
                fh.write(text)
        put("decomp/src/ghidra_fallback/a.c", own.replace("func_001E8440", "func_00000003") % "1")
        put("decomp/src/ghidra_fallback/b.c", callee.replace("001E8440", "00000003"))
        put("native/compilefix/func_00000003.c", "void func_00000003(int cam, float *at, float bits) { }\n")
        put("decomp/jobs.json", json.dumps([["ghidra_fallback/a.c", ["00000004"]], ["ghidra_fallback/b.c", ["00000003"]]]))
        hits, n = run(tmp)
        if [h[:4] for h in hits] != [("decomp/src/ghidra_fallback/a.c", 2, "00000003", 3)] or n != 2:
            err.append("the search over files: %s in %d" % (hits, n))
    return err


def read(p):
    with open(p, encoding="utf-8", errors="replace") as fh:
        return fh.read()


def run(root):
    """([(file, line, address, argument number, argument)], number of texts)"""
    native, defined, words, snap, out, n = [], set(), {}, [], [], 0
    for d in NATIVE_DIRS + PORT_DIRS:
        top = os.path.join(root, "native", d)
        for f in sorted(os.listdir(top)) if os.path.isdir(top) else ():
            if not f.endswith((".c", ".cpp", ".h")):
                continue
            text = read(os.path.join(top, f))
            if d in NATIVE_DIRS:
                native.append(("native/%s/%s" % (d, f), text))
            if f.endswith(".c"):
                defined |= {a for a, _, _, _, isdef in calls(pmf_call_fix.mask_source(text)) if isdef}
    with open(os.path.join(root, "decomp", "jobs.json"), encoding="utf-8") as fh:
        jobs = json.load(fh)
    for rel, addrs in jobs:
        p = os.path.join(root, "decomp", "src", rel)
        if not rel.startswith("ghidra_fallback/") or not os.path.isfile(p):
            continue
        text = read(p)
        if RE_WORD.search(text):                         # (such a parameter, or a prototype with one)
            for a, k in words_of(pmf_call_fix.mask_source(text)).items():
                if k:
                    words.setdefault(a, set()).update(k)
        if not all(a in defined for a in addrs):         # else a native file replaces it
            snap.append(("decomp/src/" + rel, text))
            n += 1
    # which texts name a called function with such a parameter, or have a prototype with one: only these can hold a finding
    some = re.compile(r"\bfunc_(?:%s)\s*\(" % "|".join(sorted(words)) if words else r"(?!)")
    for rel, text in snap + native:
        if not RE_WORD.search(text) and not some.search(text):
            continue
        out += [(rel,) + h for h in findings(text, words) if (rel, h[1], h[2]) not in ALLOW]
    return out, n + len(native)


def main(argv=None):
    ap = argparse.ArgumentParser()
    ap.add_argument("--root", default=ROOT)
    a = ap.parse_args(argv)
    err = self_test()
    for e in err:
        print("int_for_float_test: self-test: %s" % e, file=sys.stderr)
    hits, n = run(a.root)
    for rel, line, addr, k, lit in hits:
        print("INT FOR FLOAT %s:%d: func_%s: argument %d is a word of bits, %s is converted: write ALBW_AS_F32(%s)" % (rel, line, addr, k, lit, lit), file=sys.stderr)
    print("int_for_float_test: %s (%d texts, %d findings, self-test %s)" % ("FAILED" if err or hits or not n else "ok", n, len(hits), "failed" if err else "ok"))
    return 1 if err or hits or not n else 0


if __name__ == "__main__":
    sys.exit(main())
