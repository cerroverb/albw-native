#!/usr/bin/env python3
"""tools/x87check.py on a small i386 program, linked, patched and run as tools/link.sh does it (BOOT_LOG 242): a float
a function returns through an exit it shares with its other returns is not a leak, a dropped one is.

    python3 tools/tests/x87check_test.py
"""
import json
import os
import re
import shutil
import subprocess
import sys
import tempfile
import unittest

HERE = os.path.dirname(os.path.abspath(__file__))
TOOL = os.path.join(os.path.dirname(HERE), "x87check.py")
sys.dont_write_bytecode = True

# what the tool reads of the sources: the return types. native/ decides over the decomp's weak copy
NATIVE = """
float func_00000001(float x) {
}
float func_00000002(int which, float x)
{
}
// no comment starts here: native/*
float func_00000003(void) {
}
float func_00000005(void) {
}
static float helper(int a) {
}
void func_00000008(void) {
}
const char *pattern = "native/*";
void albw_example(int which)
{
}
/* no definition, only words about one, as made by
void func_00000002(int which, float x) {
 */
/*/ nor here: this sign opens a comment, it does not close one
void func_00000001(float x) {
 */
// nor in a line that goes on \\
void func_00000005(void) {
const char *link = R"("http://example")"; /* a raw string (C++) ends where it says
void func_00000002(int which, float x) {
 */
const char *text = u8R"x(what it holds is no definition: ")
void func_00000003(void) {
)x";
"""
DECOMP = """
void func_00000003(void)
{
}
void func_00000004(void)
{
}
undefined4 func_00000006(void)
{
}
void func_00000007(int which)
{
}
"""
ASM = """
    .text
    .macro FUNC name
    .globl \\name
    .type \\name, @function
\\name:
    .endm
    .macro END name
    .size \\name, . - \\name
    .p2align 4
    .endm
FUNC func_00000001              # float: 2 * x
    flds 4(%esp)
    fadd %st(0), %st
    ret
END func_00000001
FUNC func_00000002              # float: which ? 2 * x : 1.5, one exit (as clang laid out 004D89B8)
    subl $12, %esp
    cmpl $0, 16(%esp)
    je 1f
    movl 20(%esp), %eax
    movl %eax, (%esp)
    call func_00000001
    jmp 2f
1:  flds half3
2:  addl $12, %esp
    ret
END func_00000002
FUNC func_00000003              # float in native/, void in the decomp's copy: 2 * 1.5
    subl $12, %esp
    movl half3, %eax
    movl %eax, (%esp)
    call func_00000001
    addl $12, %esp
    ret
END func_00000003
FUNC func_00000004              # void, drops the float
    subl $12, %esp
    movl half3, %eax
    movl %eax, (%esp)
    call func_00000001
    addl $12, %esp
    ret
END func_00000004
FUNC func_00000005              # float 0, loaded long before the ret
    fldz
    .rept 40
    nop
    .endr
    ret
END func_00000005
FUNC func_00000006              # drops it
    subl $12, %esp
    call func_00000005
    movl $7, %eax
    addl $12, %esp
    ret
END func_00000006
FUNC func_00000007              # void, drops the float and jumps to its exit
    subl $12, %esp
    cmpl $0, 16(%esp)
    je 2f
    movl half3, %eax
    movl %eax, (%esp)
    call func_00000001
    jmp 2f
    nop
2:  addl $12, %esp
    ret
END func_00000007
    .type helper, @function
helper:                         # a static float function, in clang's own convention: argument in %ecx, result in %xmm0
    cvtsi2ss %ecx, %xmm0
    ret
END helper
FUNC func_00000008              # void, takes it from there
    movl $41, %ecx
    call helper
    jmp 2f
    nop
2:  movss %xmm0, seen
    ret
END func_00000008
FUNC func_00000009              # float, but no source names it so (matched C++ calls some f_00000009): as func_00000002
    subl $12, %esp
    cmpl $0, 16(%esp)
    je 1f
    movl 20(%esp), %eax
    movl %eax, (%esp)
    call func_00000001
    jmp 2f
1:  flds half3
2:  addl $12, %esp
    ret
END func_00000009
FUNC func_0000000A              # float, named by no source either; its other return is one of a function the tool does not know
    subl $12, %esp
    movl 20(%esp), %eax
    movl %eax, (%esp)
    cmpl $0, 16(%esp)
    je 1f
    call func_00000001
    jmp 2f
1:  call cosf
2:  addl $12, %esp
    ret
END func_0000000A
FUNC albw_example               # void in native/, drops the float of one of its calls
    subl $12, %esp
    movl half3, %eax
    movl %eax, (%esp)
    cmpl $0, 16(%esp)
    je 1f
    call func_00000001
    jmp 2f
1:  call func_00000004
2:  addl $12, %esp
    ret
END albw_example
FUNC wrong_caller               # takes it for a float function (never run)
    subl $12, %esp
    movl $0, (%esp)
    call albw_example
    fstps seen
    addl $12, %esp
    ret
END wrong_caller
    .section .rodata
half3: .float 1.5
    .section .note.GNU-stack,"",@progbits
"""
MAIN = r"""
#include <stdint.h>
#include <stdio.h>
float func_00000001(float), func_00000002(int, float), func_00000003(void), func_00000009(int, float), func_0000000A(int, float);
void func_00000004(void), func_00000007(int), func_00000008(void), albw_example(int);
int func_00000006(void);
float seen;
static int depth(void)
{
    uint32_t env[7]; int n = 0;
    __asm__ volatile("fnstenv %0\n\tfldenv %0" : "=m"(env));
    for (int r = 0; r < 8; r++) n += ((env[2] >> (2 * r)) & 3) != 3;
    return n;
}
int main(void)
{
    float a = func_00000002(1, 3), b = func_00000002(0, 3), c = func_00000003();
    int left = 0, six = 0; unsigned short bad;
    __asm__ volatile("fnclex");
    for (int i = 0; i < 3; i++) { func_00000004(); six = func_00000006(); func_00000007(1); func_00000007(0); func_00000008(); albw_example(1); albw_example(0); left += depth(); }
    __asm__ volatile("fnstsw %0" : "=am"(bad));            /* 0x41: a pop from an empty stack */
    printf("%g %g %g | %d %x %d | %g | %g | %g %g | %g %g\n", a, b, c, left, bad & 0x41, six, func_00000001(5), seen, func_00000009(1, 4), func_00000009(0, 4),
           func_0000000A(1, 3), func_0000000A(0, 0));
    return 0;
}
"""


def run(cmd, cwd, env=None):
    return subprocess.run(cmd, cwd=cwd, env=env, capture_output=True, text=True)


class X87Check(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        cls.d = tempfile.mkdtemp(prefix="x87check")
        cls.addClassCleanup(shutil.rmtree, cls.d, True)
        for p in ("native/t", "build/decomp/d", "bin"):
            os.makedirs(os.path.join(cls.d, p))
        cls.write("native/t/functions.c", NATIVE)
        cls.write("build/decomp/d/func_00000003.c", DECOMP)
        cls.write("build/decomp/report.json", json.dumps({"objects": ["build/decomp/obj/d/func_00000003.c.final.o"]}))
        cls.write("f.s", ASM)
        cls.write("main.c", MAIN)
        cls.env = dict(os.environ)
        if not shutil.which("llvm-readelf") and shutil.which("readelf"):    # the same table from binutils
            os.symlink(shutil.which("readelf"), os.path.join(cls.d, "bin", "llvm-readelf"))
            cls.env["PATH"] = os.path.join(cls.d, "bin") + os.pathsep + cls.env["PATH"]
        for tool in ("clang", "objdump", "nm"):
            if not shutil.which(tool):
                raise unittest.SkipTest(tool + " not found")
        r = cls.link()
        if r.returncode:
            raise unittest.SkipTest("no 32-bit toolchain: " + r.stderr.strip()[:200])

    @classmethod
    def write(cls, name, text):
        with open(os.path.join(cls.d, name), "w", encoding="utf-8", newline="\n") as fh:
            fh.write(text)

    @classmethod
    def link(cls, *more):
        return run(["clang", "-m32", "-O1", "-msse2", "-mfpmath=sse", "-no-pie", "-fno-pic", "-o", "prog", "main.c", "f.s", *more, "-lm"],
                   cls.d, cls.env)

    def tool(self, *args):
        r = run([sys.executable, TOOL, *args, "prog"], self.d, self.env)
        self.assertEqual(r.returncode, 0, r.stderr)
        return r

    def test_which_calls_leak(self):
        self.assertEqual(self.link().returncode, 0)
        leaks = re.findall(r"^LEAK  (\S+) -> (\S+) @", self.tool().stdout, re.M)
        self.assertEqual(sorted(leaks), [("albw_example", "func_00000001"), ("func_00000004", "func_00000001"), ("func_00000006", "func_00000005"),
                                         ("func_00000007", "func_00000001")])

    def test_patched_program(self):
        self.assertEqual(self.link().returncode, 0)
        before = run(["./prog"], self.d).stdout
        self.assertRegex(before, r"^6 1\.5 3 \| [1-9]", "the unpatched program should leave values on the stack")
        self.write("pop.s", self.tool("--thunks").stdout)
        r = self.link("pop.s")
        self.assertEqual(r.returncode, 0, r.stderr)
        self.assertIn("4 leaking call sites", self.tool("--patch").stdout)
        # returned floats arrive (2, 3, 9, A), nothing is left behind, eax and the static function's result are kept
        self.assertEqual(run(["./prog"], self.d).stdout, "6 1.5 3 | 0 0 7 | 10 | 41 | 8 1.5 | 6 1\n")


class FollowTheResult(unittest.TestCase):
    """reaches_ret(): is a call's result still on the x87 stack at a ret? In a process of its own: it must end."""

    def reaches(self, *ins):
        code = ("import importlib.util as u; s = u.spec_from_file_location('x', %r); x = u.module_from_spec(s); "
                "s.loader.exec_module(x); print(x.reaches_ret(%r, 0))" % (TOOL, [(a, *t.partition(" ")[::2]) for a, t in ins]))
        try:
            r = subprocess.run([sys.executable, "-c", code], capture_output=True, text=True, timeout=20)
        except subprocess.TimeoutExpired:
            self.fail("reaches_ret() does not end")
        self.assertEqual(r.returncode, 0, r.stderr)
        return r.stdout.strip()

    def test_loop_that_keeps_the_depth(self):
        self.assertEqual(self.reaches((0, "call 100 <f>"), (5, "mov $0x3,%ecx"), (10, "fld1"), (12, "faddp %st,%st(1)"),
                                      (14, "dec %ecx"), (15, "jne a <g+0xa>"), (17, "ret")), "True")

    def test_loop_that_does_not(self):
        self.assertEqual(self.reaches((0, "call 100 <f>"), (5, "fld1"), (7, "jne 5 <g+0x5>"), (9, "ret")), "False")

    def test_result_used_up_by_arithmetic(self):
        self.assertEqual(self.reaches((0, "call 100 <f>"), (5, "fcomps 0x8049000"), (11, "ret")), "False")
        self.assertEqual(self.reaches((0, "call 100 <f>"), (5, "fld1"), (7, "fcompp"), (9, "ret")), "False")


if __name__ == "__main__":
    unittest.main()
