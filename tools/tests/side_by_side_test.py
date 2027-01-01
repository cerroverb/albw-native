#!/usr/bin/env python3
"""tools/side_by_side.py on a made-up game: small ARM functions written for this test are "the program", C versions of them are
"ours", once right and once with one planted mistake of a kind that Ghidra makes. The right one has to come out the same, the
wrong one has to be found, for the right reason. Needs clang, Unicorn and capstone, no game; without them it is skipped
(ALBW_SBS_REQUIRED=1: that is a failure)."""
import concurrent.futures
import contextlib
import ctypes
import io
import json
import multiprocessing
import multiprocessing.connection
import os
import random
import re
import shutil
import struct
import subprocess
import sys
import tempfile

HERE = os.path.dirname(os.path.abspath(__file__))
ROOT = os.path.dirname(os.path.dirname(HERE))
sys.path.insert(0, os.path.join(ROOT, "tools"))

TEXT, DATA_END = 0x100000, 0x7279F0

# called functions: EU address -> code. (r0 = an object in all of them)
CALLED = {
    0x110100: "str r1, [r0]; str r2, [r0, #4]; bx lr",                                         # keep two words
    0x110140: "vldr s0, [r0]; vldr s1, [r0, #4]; vldr s2, [r0, #8]; vadd.f32 s0, s0, s1; vadd.f32 s0, s0, s2; bx lr",
    0x110180: "ldrb r0, [r0]; cmp r0, #5; moveq r0, #1; movne r0, #0; bx lr",                  # is the first byte 5
    0x1101C0: "str r2, [r0, #0x1c]; bx lr",                                                    # a priority, a whole number in r2
    0x110200: "ldr r1, [r0]; add r1, r1, #1; str r1, [r0]; bx lr",
    0x110240: "strb r1, [r0, #8]; bx lr",
    0x110280: "add r0, r0, #1; b f_110180",
    0x1102C0: "push {r4, lr}; bl f_122100; cmp r0, #0; movne r0, #2; pop {r4, pc}",             # asks for the result of 122100
    0x110300: "bx lr",                                                                         # nothing
    0x110340: "add r0, r0, #1",                                                                # goes on in the next one
    0x110344: "cmp r0, #5; movgt r0, #5; bx lr",                                               # at most 5
    0x110380: "ldr ip, [sp]; str ip, [r0, #16]; bx lr",                                        # its fifth argument
    0x1103C0: "ldr r2, [r0]; cmp r2, #7; streq r1, [r0, #4]; strbne r1, [r0, #8]; bx lr",      # needs all of r1 only when the word is 7
    0x110400: "ldr r2, [r0]; add r2, r2, #1; str r2, [r1]; ldr r0, [r0]; bx lr",
    0x110440: "vldr d0, [r0]; vmov r0, r1, d0; eor r0, r0, r1; bx lr",                         # reads eight bytes at once
    0x110480: "mov r1, #1; strb r1, [r0]; ldr r0, [r0]; bx lr",                                # the word with another first byte
    0x1104B0: "ldrb r1, [r0]; ldr r2, [r0]; add r0, r1, r2; bx lr",
    # the compiler's signed division, quotient in r0, remainder in r1, 0 and the number for one by 0 (same address as in the game: the checker knows it)
    0x1104E4: "cmp r1, #0; moveq r1, r0; moveq r0, #0; bxeq lr; push {r4, r5, r6, lr}; eor r4, r0, r1; mov r5, r0; cmp r0, #0; rsblt r0, r0, #0; cmp r1, #0; rsblt r1, r1, #0;"
              "mov r2, #0; mov r3, #32; 1: lsls r0, r0, #1; adc r2, r2, r2; cmp r2, r1; subhs r2, r2, r1; addhs r0, r0, #1;"
              "subs r3, r3, #1; bne 1b; cmp r4, #0; rsblt r0, r0, #0; mov r1, r2; cmp r5, #0; rsblt r1, r1, #0; pop {r4, r5, r6, pc}",
    0x110600: "str r2, [r0]; bx lr",                                                           # (r0, a text, ...)
    0x110640: "ldr ip, [sp]; str ip, [r0]; ldr ip, [sp, #4]; str ip, [r0, #4]; str r2, [r0, #8]; bx lr",      # (r0, a text, int, double)
    0x110680: "ldr r1, [r0]; and r1, r1, #255; orr r1, r1, #1; mov r2, #0x40000000; vmov d0, r1, r2; bx lr",  # a little more than 2.0
    0x1106C0: "ldr r2, [r0]; ldr r3, =0x12345678; cmp r2, r3; ldreq r3, [r1, #4]; streq r3, [r0, #4]; bx lr",  # hardly ever looks at the second word
    0x110700: "ldr r1, [r0, #4]; ldr r1, [r1]; str r1, [r0]; bx lr",                           # follows an address
    0x110740: "vldr s0, [r0]; vldr s1, [r0, #4]; vadd.f32 s0, s0, s1; vstr s0, [r0]; bx lr",   # a step
    0x110780: "and r1, r1, r2; str r1, [r0]; bx lr",
    0x1107C0: "str r1, [r0]; bx lr",                                                           # (no text of ours has it)
    0x110800: "push {r4, lr}; mov r4, r0; mov r1, #1; cmp r1, #0; bleq f_110200; vstr s0, [r4, #4]; pop {r4, pc}",
    0x110840: "svc #0x3c; bx lr",                                                              # ends the program
    0x110880: "mov r2, #0; 1: cmp r2, #0; beq 1b; str r2, [r1]; bx lr",                         # never gives its second argument what it should
    0x1108C0: "ldrb r2, [r1, #10]; ldr r3, [r1]; str r3, [r0]; bx lr",                         # looks at more than its caller has set
    0x110900: "ldr r0, =0xFC010180; bx lr",                                                    # a number like an address of the emulator's own
    0x110940: "ldr r2, [r1]; str r0, [r2, #4]; bx lr",                                         # keeps the address that it gets
    0x110980: "add r0, r0, #4; bx lr",
    0x1109C0: "vldr s0, [r0]; vcmp.f32 s0, #0; vmrs APSR_nzcv, fpscr; vldreq s1, [r0, #4]; vcmpeq.f32 s1, #0; vmrs APSR_nzcv, fpscr; moveq r1, #1; movne r1, #2;"
              "str r1, [r0, #8]; bx lr",                                                       # (it does not take s1: what it looks at it has read itself)
    0x110A00: "mov r2, #7; strb r2, [r1]; bx lr",                                              # gives a byte
    0x110A40: "ldr r1, [r0, #4]; str r1, [r0, #8]; bx lr",
    0x110A80: "strd r0, r1, [r2]; ldr r3, [r2, #4]; mov r0, #1; str r0, [r3]; bx lr",          # writes through an address that it has kept for a moment
    0x110B40: "vldr s0, [r0]; vldr s1, [r0, #4]; bx lr",                                       # two floats
    0x110B80: "vadd.f32 s0, s0, s1; vstr s0, [r0, #12]; bx lr",
    0x110BC0: "lsr r1, r1, #16; lsl r1, r1, #16; orr r1, r1, #5; str r1, [sp, #-4]; mov r1, #9; str r1, [r0, #12]; bx lr",        # half of a structure
    0x110C00: "ldr r2, =0x0907; strh r2, [r0]; ldrb r0, [r1]; bx lr",                          # writes two bytes, and reads one that may be the second of them
    0x110C40: "vldr s0, [r0]; vsub.f32 s1, s0, s0; vdiv.f32 s1, s1, s1; bx lr",                # a number, and 0 / 0
    0x110C80: "ldr r1, [r0]; cmp r1, #0; vldrne s0, [r0, #4]; bx lr",                          # gives a float, but for a 0
    0x110CC0: "vstr s0, [r0, #12]; bx lr",
    0x110D00: "tst r1, #256; moveq r2, #16; streq r1, [r2]; mov r3, #0x4000; 1: ldr r2, [r0, #12]; add r2, r2, #1; str r2, [r0, #12]; subs r3, r3, #1; bne 1b; bx lr",
                                                                                               # uses a place that is none, or runs for a long time
    0x110D40: "tst r1, #256; moveq r2, #16; streq r1, [r2]; bx lr",                            # the same place, or nothing at all
    0x110D80: "mov r0, #0; bx lr",
    0x110DC0: "mov r2, #5; mov r3, #9; vmov d0, r2, r3; vstr d0, [r0]; ldr r0, [r1]; bx lr",   # writes eight bytes at once
    0x110E00: "mov r1, #7; strb r1, [r0, #1]; bx lr",
    0x110E40: "vadd.f32 s1, s1, s1; bx lr",                                                    # hands on its first number, and doubles the second
    0x110E80: "strb r1, [r0, #8]; add r1, r1, #1; bx lr",                                      # keeps a byte, and leaves something in r1
    0x110EC0: "mov r2, #7; mov r3, #9; vmov d0, r2, r3; vstr d0, [r0, #4]; ldr r0, [r1]; bx lr",      # the same, further on
    0x110F00: "and r1, r1, #3; add pc, pc, r1, lsl #2; nop; b 1f; b 1f; b 2f; b 2f; 1: mov r0, #0; bx lr; 2: mov r0, #0; bx lr",      # a switch without a question before it
    0x110F40: "cmp r0, #0; vldreq s2, [r1]; bx lr",                                            # hardly ever gives a third number
    0x110F80: "push {r4, lr}; ldr lr, [r0]; blx lr; pop {r4, pc}",                             # calls through lr
    0x110FC0: "ldr r1, [r1]; mov r2, #7; mov r3, #9; vmov d0, r2, r3; vstr d0, [r0]; ldr r0, [r1]; bx lr",      # gets an address in a local
    0x111000: "cmp r1, #0; bne f_111040; vstr s1, [r0, #8]; bx lr",                             # keeps its second number, and these two jump to each other
    0x111040: "sub r1, r1, #1; b f_111000",
    0x111080: "mov r2, #0; b f_110180 + 4",                                                    # goes on in the middle of an earlier one
    0x1110C0: "vadd.f32 s0, s0, s0; bx lr",                                                    # two numbers, the second one as it was
    0x111100: "push {r4, lr}; bl f_110E40; pop {r4, pc}",                                      # hands on both numbers of another one
    0x111280: "add r0, r0, #4; vmul.f32 s0, s0, s0; vstr s0, [r0]; bx lr",
    0x1112C0: "vadd.f32 s0, s0, s0; bx lr",
    0x111300: "push {r4, lr}; bl f_110240 + 4; pop {r4, pc}",                                  # calls the middle of another one
    # three that the table of what a function takes (LESS) does not know all of
    0x111340: "ldrb r0, [r0]; mov r2, #1; ands r0, r0, r2, lsl r1; movne r0, #1; bx lr",       # is bit r1 set
    0x111380: "push {r0, r1, r2, r3}; push {r4, lr}; mov r4, #0; str r4, [r0]; pop {r4, lr}; ldr r1, [sp, #8]; str r1, [r0]; add sp, sp, #16; bx lr",      # reads r2 back from the stack
    0x1113C0: "push {r4, lr}; add r0, r0, #4; bl f_111380; pop {r4, pc}",                      # hands r2 on to that one
    0x111400: "push {r2, r3, r4, lr}; mov r4, r0; add r0, sp, #4; str r1, [sp]; bl f_1107C0; ldm sp, {r0, r1}; str r0, [r4]; str r1, [r4, #4]; pop {r2, r3, r4, pc}",      # r2, r3: to make room
    0x111440: "push {r4, lr}; ldr r2, [r0]; blx r2; pop {r4, pc}",                             # hands r1 on (or r1 would have been free for the address), nobody knows to whom
    0x111480: "push {r2, lr}; ldr r1, [sp], #4; str r1, [r0]; ldr pc, [sp], #4",               # takes r2 off the stack
    0x1114C0: "push {r3, lr}; strb r1, [sp]; ldrb r2, [sp]; str r2, [r0]; pop {r3, pc}",       # r3: to make room for a byte
    0x111540: "push {r2, lr}; strb r1, [sp]; ldr r1, [sp]; str r1, [r0]; pop {r3, pc}",        # r2 but for its lowest byte
    0x111580: "ldr r1, [r0, #4]; ldr r0, [r0]; bx lr",                                         # a number of 64 bits
    0x1115C0: "ldr ip, [sp]; str ip, [r0]; ldr ip, [sp, #4]; str ip, [r0, #4]; bx lr",         # (r0, a text, int that it does not use, double)
    0x111500: "push {r4, lr}; ldr r1, [r0, #8]; cmp r1, #0; popeq {r4, pc}; ldr r2, [r0]; blx r2; pop {r4, pc}",      # hands a number of its own on
    0x110AC0: "ldrsb r0, [r0]; bx lr",
    0x110B00: "push {r4, lr}; bl f_110AC0; pop {r4, pc}",
    0x10E3C4: "1: subs r2, r2, #4; ldrhs r3, [r1], #4; strhs r3, [r0], #4; bhs 1b; bx lr",     # memcpy (same address as in the game, too)
}
CALLED_C = """
int func_00110100(int param_1, int param_2, int param_3) { *(int *)param_1 = param_2; *(int *)(param_1 + 4) = param_3; return param_1; } int albw_exact(int a, int b, int c) { return func_00110100(a, b, c); }
float func_00110140(float *param_1) { return param_1[0] + param_1[1] + param_1[2]; }
int func_00110180(char *param_1) { return *param_1 == 5; }
void func_001101C0(int param_1, int param_2, float param_3) { *(float *)(param_1 + 0x1c) = param_3; }
void func_00110200(int *param_1) { *param_1 = *param_1 + 1; }
void func_00110240(int param_1, unsigned param_2) { *(char *)(param_1 + 8) = param_2; }
void func_00110280(int param_1) { int func_00110180(); func_00110180(param_1 + 1); }
int func_001102C0(int param_1) { int func_00122100(); return func_00122100(param_1) ? 2 : 0; }
void func_00110300(int param_1) { }
int func_00110340(int param_1) { return param_1 + 1 > 5 ? 5 : param_1 + 1; }
int func_00110344(int param_1) { return param_1 > 5 ? 5 : param_1; }
void func_00110380(int param_1, int param_2, int param_3, int param_4, int param_5) { *(int *)(param_1 + 16) = param_5; }
void func_001103C0(int *param_1, unsigned param_2) { if (*param_1 == 7) param_1[1] = param_2; else *(char *)(param_1 + 2) = param_2; }
int func_00110400(int *param_1, int *param_2) { *param_2 = *param_1 + 1; return *param_1; }
int func_00110440(int *param_1) { return param_1[0] ^ param_1[1]; }
int func_00110480(char *param_1) { *param_1 = 1; return *(int *)param_1; }
int func_001104B0(unsigned char *param_1) { return *param_1 + *(int *)param_1; }
void func_00110600(int *param_1, char *param_2, ...) { __builtin_va_list a; __builtin_va_start(a, param_2); *param_1 = __builtin_va_arg(a, int); }
void func_00110640(int *param_1, char *param_2, ...) { __builtin_va_list a; __builtin_va_start(a, param_2); param_1[2] = __builtin_va_arg(a, int); *(double *)param_1 = __builtin_va_arg(a, double); }
void func_001106C0(int *param_1, int *param_2) { if (*param_1 == 0x12345678) param_1[1] = param_2[1]; }
void func_00110700(int **param_1) { param_1[0] = (int *)*param_1[1]; }
void func_00110780(int *param_1, int param_2, int param_3) { *param_1 = param_2 & param_3; }
void func_00110800(float *param_1, float fparam_0) { param_1[1] = fparam_0; }
void func_00110840(int param_1) { }
void func_00110880(int param_1, int *param_2) { for (;;); }
void func_001108C0(int *param_1, int *param_2) { *param_1 = *param_2; }
int func_00110900(void) { return 0xFC010180; }
void func_00110940(int param_1, int **param_2) { (*param_2)[1] = param_1; }
void func_00110740(float *param_1) { param_1[0] = param_1[0] + param_1[1]; }
double func_00110680(int *param_1) { union { int i[2]; double d; } u = {{(*param_1 & 255) | 1, 0x40000000}}; return u.d; }
int func_00110980(int a) { return a + 4; }
void func_001109C0(float *p, float a, float b) { ((int *)p)[2] = p[0] == 0 && p[1] == 0 ? 1 : 2; }
void func_00110A00(int a, char *b) { *b = 7; }
void func_00110A40(int *a) { a[2] = a[1]; }
void func_00110A80(int a, int *b, int **c) { c[0] = (int *)a; c[1] = b; *b = 1; }
float func_00110B40(float *a) { float *albw_s012_get(void); albw_s012_get()[1] = a[1]; return a[0]; }
void func_00110B80(float *a, float b, float c) { a[3] = b + c; }
void func_00110BC0(int *a, int b) { a[3] = 9; }
int func_00110C00(unsigned short *a, unsigned char *b) { *a = 0x0907; return *b; }
float func_00110C40(float *a) { return a[0]; }
float func_00110C80(float *a) { return a[1]; }
void func_00110CC0(float *a, float b) { a[3] = b; }
void func_00110D00(int *a, unsigned b) { if (!(b & 256)) *(volatile int *)16 = b; for (int i = 0; i < 0x4000; i++) a[3]++; }
void func_00110D40(int *a, unsigned b) { if (!(b & 256)) *(volatile int *)16 = b; }
int func_00110D80(void) { return 0; }
int func_00110DC0(long long *a, int *b) { *a = 0x900000005LL; return *b; }
void func_00110E00(char *a) { a[1] = 7; }
float func_00110E40(float a, float b) { float *albw_s012_get(void); albw_s012_get()[1] = b + b; return a; }
void func_00110E80(int a, unsigned b) { *(char *)(a + 8) = b; }
int func_00110EC0(int *a, int *b) { a[1] = 7; a[2] = 9; return *b; }
int func_00110F00(int a, int b) { return 0; }
void func_00110F40(int a, float *b) { }
void func_00110F80(void (**a)(void)) { (*a)(); }
int func_00110FC0(int *a, int **b) { int *c = *b; a[0] = 7; a[1] = 9; return *c; }
void func_00111000(float *a, int n, float b, float c) { a[2] = c; }
void func_00111040(float *a, int n, float b, float c) { void func_00111000(float *, int, float, float); func_00111000(a, n - 1, b, c); }
int func_00111080(int a) { return a == 5; }
float func_001110C0(float a, float b) { float *albw_s012_get(void); albw_s012_get()[1] = b; return a + a; }
float func_00111100(float a, float b) { float func_00110E40(float, float); return func_00110E40(a, b); }
void func_00111280(float *a, float b) { a[1] = b * b; }
float func_001112C0(float a) { return a + a; }
void func_00111300(void) { }
int func_00111340(char *a, int b) { return *a >> b & 1; }
void func_00111380(int *a, int b, int c) { *a = c; }
void func_001113C0(int *a, int b, int c) { void func_00111380(int *, int, int); func_00111380(a + 1, b, c); }
void func_00111400(int *a, int b, int c, int d) { *a = b; a[1] = b; }
void func_00111440(int *a, int b) { ((void (*)(int *, int))*a)(a, b); }
void func_00111480(int *a, int b, int c) { *a = c; }
void func_001114C0(int *a, unsigned char b, int c, int d) { *a = b; }
void func_00111540(int *a, int b, int c) { *a = c & ~255 | b & 255; }
long long func_00111580(long long *a) { return *a; }
void func_001115C0(int *param_1, char *param_2, int param_3, ...) { __builtin_va_list a; __builtin_va_start(a, param_3); *(double *)param_1 = __builtin_va_arg(a, double); }
void func_00111500(int *a, int b) { if (a[2]) ((void (*)(int *, int))*a)(a, a[2]); }
int func_00110AC0(signed char *a) { return *a; }
int func_00110B00(signed char *a) { int func_00110AC0(signed char *); return func_00110AC0(a); }
"""
# a switch with 40 cases
MANY = ("ldr r1, [r0]; cmp r1, #40; ldrlo pc, [pc, r1, lsl #2]; b 8f; " + "".join(".word 0x%X; " % (0x121400 + 16 + 160 + 8 * k) for k in range(40))
        + "".join("mov r2, #%d; b 9f; " % (3 * k + 1) for k in range(40)) + "8: mov r2, #0; 9: str r2, [r0, #4]; bx lr")

# (name, EU address, ARM code, our C, the C with a mistake, what the checker has to say about it)
CASES = [
    ("a value that moves to its goal from both sides; the way down lost", 0x120000,
     "vldr s0, [r0, #8]; vldr s1, [r0, #12]; vldr s2, [r0, #16]; vcmpe.f32 s0, s1; vmrs APSR_nzcv, fpscr; bxeq lr; bhs 1f;"
     "vadd.f32 s0, s0, s2; vcmpe.f32 s0, s1; vmrs APSR_nzcv, fpscr; vmovge.f32 s0, s1; vstr s0, [r0, #8]; bx lr;"
     "1: vsub.f32 s0, s0, s2; vcmpe.f32 s0, s1; vmrs APSR_nzcv, fpscr; vmovle.f32 s0, s1; vstr s0, [r0, #8]; bx lr",
     "void F(int p) { float v = *(float *)(p + 8), t = *(float *)(p + 12), s = *(float *)(p + 16);"
     " if (v == t) return; if (v < t) { v = v + s; if (t <= v) v = t; } else { v = v - s; if (v <= t) v = t; } *(float *)(p + 8) = v; }",
     "void F(int p) { float v = *(float *)(p + 8), t = *(float *)(p + 12), s = *(float *)(p + 16);"
     " if (v == t) return; if (v < t) { v = v + s; if (t <= v) v = t; } else { v = t; } *(float *)(p + 8) = v; }", "at the end"),
    ("a result that only one way out sets", 0x120100,
     "ldr r1, =0x700000; ldr r1, [r1]; cmp r1, #0; moveq r0, #1; ldrne r0, [r1, #4]; bx lr",
     "extern int *DAT_00700000; int F(int p) { int *q = DAT_00700000; if (q) return q[1]; return 1; }",
     "extern int *DAT_00700000; int F(int p) { int *q = DAT_00700000; if (q) return q[1]; return 0; }", "result r0: game 00000001 ours 00000000"),
    ("an argument lost at a call", 0x120200,
     "push {r4, lr}; ldr r1, [r0, #4]; ldr r2, [r0, #8]; add r0, r0, #0x20; bl f_110100; pop {r4, pc}",
     "int func_00110100(int, int, int); void F(int p) { func_00110100(p + 0x20, *(int *)(p + 4), *(int *)(p + 8)); }",
     "int func_00110100(); void F(int p) { func_00110100(p + 0x20, *(int *)(p + 4)); }", "argument 3 (r2)"),
    ("an argument lost at a call through a pointer", 0x120300,
     "push {r4, lr}; ldr r3, [r0]; mov r2, #7; ldr r1, [r0, #4]; ldr r3, [r3, #0x10]; blx r3; pop {r4, pc}",
     "typedef int code(); void F(int *p) { (**(code **)(*p + 0x10))(p, p[1], 7); }",
     "typedef int code(); void F(int *p) { (**(code **)(*p + 0x10))(p, p[1]); }", "r2 = 00000007 is not among ours"),
    ("a local vector split into three variables", 0x120400,
     "push {r4, lr}; sub sp, sp, #16; vldr s0, [r0]; vldr s1, [r0, #4]; vldr s2, [r0, #8]; vstr s0, [sp]; vstr s1, [sp, #4]; vstr s2, [sp, #8];"
     "mov r4, r0; mov r0, sp; bl f_110140; vstr s0, [r4, #12]; add sp, sp, #16; pop {r4, pc}",
     "float func_00110140(float *); void F(float *p) { float v[3]; v[0] = p[0]; v[1] = p[1]; v[2] = p[2]; p[3] = func_00110140(v); }",
     "float func_00110140(float *); void F(float *p) { float a, b, c; a = p[0]; b = p[1]; c = p[2]; p[3] = func_00110140(&a); }", "(a local)"),
    ("a word taken for a number and converted", 0x120500,
     "str r1, [r0, #12]; bx lr",
     "void F(int param_1, int param_2) { *(int *)(param_1 + 12) = param_2; }",
     "void F(int param_1, int param_2) { *(float *)(param_1 + 12) = (float)param_2; }", "at the end"),
    ("float parameters that the text does not have", 0x120600,
     "vstr s0, [r0, #4]; vstr s1, [r0, #8]; bx lr",
     "void F(int param_1, float fparam_0, float fparam_1) { *(float *)(param_1 + 4) = fparam_0; *(float *)(param_1 + 8) = fparam_1; }",
     "void F(int param_1) { float a = 0, b = 0; *(float *)(param_1 + 4) = a; *(float *)(param_1 + 8) = b; }", "at the end"),
    ("a store that comes after the call that reads it", 0x120700,
     "push {r4, lr}; mov r4, r0; mov r1, #5; strb r1, [r0]; bl f_110180; strb r0, [r4, #1]; pop {r4, pc}",
     "int func_00110180(char *); void F(char *p) { *p = 5; p[1] = func_00110180(p); }",
     "int func_00110180(char *); void F(char *p) { p[1] = func_00110180(p); *p = 5; }", "reads"),
    ("the body of the function it jumps to inside the text (right), and one number in it wrong", 0x120800,
     "add r0, r0, #8; b f_120900",
     "void F(int p) { *(int *)(p + 8) = *(int *)(p + 8) + 1; }",
     "void F(int p) { *(int *)(p + 8) = *(int *)(p + 8) + 2; }", "at the end"),
    ("the remainder of a division", 0x120A00,
     "push {r4, lr}; mov r4, r0; ldr r0, [r4]; mov r1, #60; bl f_1104E4; str r1, [r4, #4]; pop {r4, pc}",
     "void F(int *p) { p[1] = p[0] % 60; }", "void F(int *p) { p[1] = p[0] / 60; }", "at the end"),
    ("a whole number written for a parameter that carries bits", 0x120B00,
     "push {r4, lr}; add r1, r0, #0x40; mov r2, #1; bl f_1101C0; pop {r4, pc}",
     "void func_001101C0(int, int, float); void F(int p) { union { int i; float f; } u = {1}; func_001101C0(p, p + 0x40, u.f); }",
     "void func_001101C0(int, int, float); void F(int p) { func_001101C0(p, p + 0x40, 1); }", "argument 3 (r2): game 00000001 ours 3F800000"),
    ("a test for less that only asks for a not-a-number, after two others", 0x120C00,
     "push {r4, lr}; ldr r1, [r0]; cmp r1, #3; popne {r4, pc}; vldr s0, [r0, #4]; vldr s1, [r0, #8]; vcmpe.f32 s0, s1; vmrs APSR_nzcv, fpscr; popgt {r4, pc};"
     "vldr s1, [r0, #12]; vcmpe.f32 s0, s1; vmrs APSR_nzcv, fpscr; poplt {r4, pc}; add r0, r0, #0x20; bl f_110200; pop {r4, pc}",
     "void func_00110200(int *); void F(int *p) { float v = *(float *)(p + 1); if (p[0] != 3) return; if (v > *(float *)(p + 2)) return;"
     " if (v < *(float *)(p + 3)) return; func_00110200(p + 8); }",
     "void func_00110200(int *); void F(int *p) { float v = *(float *)(p + 1); if (p[0] != 3) return; if (v > *(float *)(p + 2)) return;"
     " if (v != v) return; func_00110200(p + 8); }", "ours makes one more call: func_00110200 (r0 = 1"),
    ("one case of a switch", 0x120D00,
     "ldr r1, [r0]; sub r1, r1, #10; cmp r1, #4; ldrlo pc, [pc, r1, lsl #2]; b 5f; .word 0x120D28; .word 0x120D30; .word 0x120D38; .word 0x120D40;"
     "nop; mov r2, #1; b 6f; mov r2, #4; b 6f; mov r2, #9; b 6f; mov r2, #16; b 6f; 5: mov r2, #0; 6: str r2, [r0, #4]; bx lr",
     "void F(int *p) { int v = 0; switch (p[0]) { case 10: v = 1; break; case 11: v = 4; break; case 12: v = 9; break; case 13: v = 16; } p[1] = v; }",
     "void F(int *p) { int v = 0; switch (p[0]) { case 10: v = 1; break; case 11: v = 4; break; case 12: v = 8; break; case 13: v = 16; } p[1] = v; }",
     "at the end"),
    ("a call that the text lost", 0x120E00,
     "push {r4, lr}; mov r4, r0; bl f_110200; add r0, r4, #4; bl f_110200; pop {r4, pc}",
     "void func_00110200(int *); void F(int *p) { func_00110200(p); func_00110200(p + 1); }",
     "void func_00110200(int *); void F(int *p) { func_00110200(p); }", "the game calls func_00110200"),
    ("is a byte 5 to 9: the difference compared as a signed number", 0x120F00,
     "ldrb r1, [r0]; sub r1, r1, #5; cmp r1, #4; movls r2, #1; movhi r2, #0; str r2, [r0, #4]; bx lr",
     "void F(unsigned char *p) { *(int *)(p + 4) = (unsigned)(*p - 5) < 5; }",
     "void F(unsigned char *p) { *(int *)(p + 4) = *p - 5 < 5; }", "at the end"),
    ("a function with four answers made one that says yes or no", 0x121000,
     "ldr r1, [r0]; cmp r1, #7; movhi r0, #3; bxhi lr; cmp r1, #4; movhi r0, #2; bxhi lr; cmp r1, #1; movhi r0, #1; movls r0, #0; bx lr",
     "int F(unsigned *p) { return *p > 7 ? 3 : *p > 4 ? 2 : *p > 1; }", "_Bool F(unsigned *p) { return *p > 7 ? 3 : *p > 4 ? 2 : *p > 1; }", "result r0"),
    ("a byte that the called function stores, extended in another way (right), and cut (wrong)", 0x121100,
     "push {r4, lr}; ldrsb r1, [r0]; bl f_110240; pop {r4, pc}",
     "void func_00110240(int, unsigned); void F(unsigned char *p) { func_00110240((int)p, *p); }",
     "void func_00110240(int, unsigned); void F(unsigned char *p) { func_00110240((int)p, *p & 0x7F); }", "argument 2 (r1)"),
    ("the result of a function that is written as one without a result", 0x121200,
     "push {r4, lr}; mov r4, r0; bl f_110280; str r0, [r4, #4]; pop {r4, pc}",
     "int func_00110280(); void F(char *p) { *(int *)(p + 4) = func_00110280(p); }",
     "int func_00110280(); void F(char *p) { *(int *)(p + 4) = !func_00110280(p); }", "at the end"),
    ("one case of 40", 0x121400, MANY, "void F(int *p) { unsigned k = p[0]; p[1] = k < 40 ? 3 * k + 1 : 0; }",
     "void F(int *p) { unsigned k = p[0]; p[1] = k == 37 ? 1 : k < 40 ? 3 * k + 1 : 0; }", "at the end"),
    ("the sign of a short, taken eight places too low", 0x122000,
     "ldrsh r1, [r0, #4]; mov r2, #1; add r2, r2, r1, asr #31; strb r2, [r0, #8]; bx lr",
     "void F(int p) { *(char *)(p + 8) = (char)(*(short *)(p + 4) >> 15) + 1; }",
     "void F(int p) { *(char *)(p + 8) = (char)(*(short *)(p + 4) >> 7) + 1; }", "at the end"),
    ("a result that is only handed on, lost", 0x122100,
     "push {r4, lr}; bl f_110180; pop {r4, pc}",
     "int func_00110180(); int F(char *p) { return func_00110180(p); }",
     "int func_00110180(); void F(char *p) { func_00110180(p); __asm__ volatile(\"movl $7, %%eax\" : : : \"eax\"); }", "ours has no result"),
    ("an argument on the stack lost at a call through a pointer", 0x122200,
     "push {r4, lr}; sub sp, sp, #8; ldr r3, [r0]; ldr ip, [r3, #0x10]; mov r1, #1; str r1, [sp]; mov r2, #6; mov r3, #4; blx ip; add sp, sp, #8;"
     "pop {r4, pc}",
     "typedef int code(); void F(int *p) { (**(code **)(*p + 0x10))(p, 1, 6, 4, 1); }",
     "typedef int code(); void F(int *p) { (**(code **)(*p + 0x10))(p, 1, 6, 4); }", "00000001 on the stack"),
    ("the body of a function that it jumps to, in a text that also calls it (right), and one number in it wrong", 0x122300,
     "push {r4, lr}; mov r4, r0; add r0, r0, #0x20; bl f_110200; mov r0, r4; pop {r4, lr}; b f_110200",
     "void func_00110200(int *); void F(int *p) { func_00110200(p + 8); *p = *p + 1; }",
     "void func_00110200(int *); void F(int *p) { func_00110200(p + 8); *p = *p + 2; }", "ours ends after 1 calls"),
    ("the bits of a float compared without a sign, where only a difference of exactly 0 shows it", 0x122400,
     "vldr s0, [r0, #8]; ldr r3, =0x3CCCCCCD; vmov s1, r3; vsub.f32 s0, s0, s1; vstr s0, [r0, #8]; vcmpe.f32 s0, #0; vmrs APSR_nzcv, fpscr; bxgt lr;"
     "vneg.f32 s0, s0; vmov r1, s0; ldr r2, =0x3DCCCCCD; cmp r1, r2; movlt r1, #1; movge r1, #0; str r1, [r0]; bx lr",
     "void F(int p) { union { float f; int i; } u; float v = *(float *)(p + 8) - 0.025f; *(float *)(p + 8) = v; if (v > 0) return; u.f = -v;"
     " *(int *)p = u.i < 0x3DCCCCCD; }",
     "void F(int p) { union { float f; int i; } u; float v = *(float *)(p + 8) - 0.025f; *(float *)(p + 8) = v; if (v > 0) return; u.f = -v;"
     " *(int *)p = (unsigned)u.i < 0x3DCCCCCD; }", "at the end"),
    ("a call of a function that does nothing, which the game's linker left out (right), and the wrong function called", 0x122500,
     "push {r4, lr}; mov r4, r0; mov r0, r0; mov r1, #3; bl f_110240; pop {r4, pc}",
     "void func_00110300(int); void func_00110240(int, unsigned); void F(int p) { func_00110300(p); func_00110240(p, 3); }",
     "void func_00110300(int); void func_00110200(int); void F(int p) { func_00110300(p); func_00110200(p); }", "the game calls func_00110240"),
    ("one place in the stack for two vectors in turn, and the first one handed on twice", 0x122600,
     "push {r4, lr}; sub sp, sp, #16; mov r4, r0; ldm r0, {r1, r2, r3}; stm sp, {r1, r2, r3}; mov r0, sp; bl f_110140; vstr s0, [r4, #24]; add r1, r4, #12;"
     "ldm r1, {r1, r2, r3}; stm sp, {r1, r2, r3}; mov r0, sp; bl f_110140; vstr s0, [r4, #28]; add sp, sp, #16; pop {r4, pc}",
     "float func_00110140(float *); void F(float *p) { float a[3], b[3]; a[0] = p[0]; a[1] = p[1]; a[2] = p[2]; p[6] = func_00110140(a);"
     " b[0] = p[3]; b[1] = p[4]; b[2] = p[5]; p[7] = func_00110140(b); }",
     "float func_00110140(float *); void F(float *p) { float a[3], b[3]; a[0] = p[0]; a[1] = p[1]; a[2] = p[2]; p[6] = func_00110140(a);"
     " b[0] = p[3]; b[1] = p[4]; b[2] = p[5]; p[7] = func_00110140(a) + b[0] * 0; }", "(a local)"),
    ("a yes or no (right: only a byte that is neither shows a difference), turned round", 0x122700,
     "ldrb r1, [r0]; cmp r1, #0; movne r2, #5; moveq r2, #2; str r2, [r0, #4]; bx lr",
     "struct S { _Bool b; int n; }; void F(struct S *p) { p->n = p->b ? 5 : 2; }",
     "struct S { _Bool b; int n; }; void F(struct S *p) { p->n = p->b ? 2 : 5; }", "at the end"),
    ("a float in a whole register, as a matched source has it (right), and 1 more", 0x122800,
     "str r1, [r0, #4]; bx lr",
     "void F(int p, float v) { *(float *)(p + 4) = v; }", "void F(int p, float v) { *(float *)(p + 4) = v + 1; }", "at the end"),
    ("the share of a time (a count by its step), its bits compared without a sign", 0x122900,
     "ldr r1, [r0]; vmov s0, r1; vcvt.f32.u32 s0, s0; vldr s1, [r0, #4]; vmul.f32 s0, s0, s1; vmov r2, s0; ldr r3, =0x3F4CCCCD; cmp r2, r3;"
     "movlt r1, #1; movge r1, #0; str r1, [r0, #8]; bx lr",
     "void F(int p) { union { float f; int i; } u; u.f = (float)*(unsigned *)p * *(float *)(p + 4); *(int *)(p + 8) = u.i < 0x3F4CCCCD; }",
     "void F(int p) { union { float f; int i; } u; u.f = (float)*(unsigned *)p * *(float *)(p + 4); *(int *)(p + 8) = (unsigned)u.i < 0x3F4CCCCD; }",
     "at the end"),
    ("the code of two called functions inside, which share their end; the second limit lost", 0x122B00,
     "push {r4, lr}; mov r4, r0; ldr r0, [r4]; bl f_110340; str r0, [r4, #4]; ldr r0, [r4, #8]; bl f_110344; str r0, [r4, #12]; pop {r4, pc}",
     "void F(int *p) { int a = p[0] + 1, b = p[2]; p[1] = a > 5 ? 5 : a; p[3] = b > 5 ? 5 : b; }",
     "void F(int *p) { int a = p[0] + 1, b = p[2]; p[1] = a > 5 ? 5 : a; p[3] = b; }", "at the end"),
    ("a variable of our own, which starts anew in every run (right), and with another start", 0x122D00,
     "mov r1, #1; str r1, [r0]; bx lr", "static int n; void F(int *p) { *p = ++n; }", "static int n = 1; void F(int *p) { *p = ++n; }", "at the end"),
    ("a loop that does not end where the game's ends", 0x122E00,
     "ldr r1, [r0]; and r1, r1, #15; 1: cmp r1, #0; subne r1, r1, #1; bne 1b; str r1, [r0, #4]; bx lr",
     "void F(int *p) { volatile int n = *p & 15; while (n) n--; p[1] = n; }",
     "void F(int *p) { volatile int n = *p & 15; while (n) if (n != 5) n--; p[1] = n; }", "does not come to an end"),
    ("the wrong word handed on, before the function reads where nothing is", 0x122C00,
     "push {r4, lr}; mov r4, r0; ldr r1, [r0, #4]; bl f_110240; mov r0, #0x30000000; ldr r0, [r0]; str r0, [r4]; pop {r4, pc}",
     "void func_00110240(int, unsigned); void F(int *p) { func_00110240((int)p, p[1]); p[0] = *(volatile int *)0x30000000; }",
     "void func_00110240(int, unsigned); void F(int *p) { func_00110240((int)p, p[2]); p[0] = *(volatile int *)0x30000000; }", "argument 2 (r1)"),
    ("-1, which is no number as a float, as every other below 0", 0x123000, "mvn r1, #0; str r1, [r0]; bx lr",
     "void F(int *p) { *p = -1; }", "void F(int *p) { *p = -2; }", "at the end"),
    ("two whole numbers that are nearly the same as floats", 0x123040, "mov r1, #0x40000000; str r1, [r0]; bx lr",
     "void F(int *p) { *p = 0x40000000; }", "void F(int *p) { *p = 0x40000001; }", "at the end"),
    ("the highest bit alone, a zero as a float", 0x123080, "mov r1, #0x80000000; str r1, [r0]; bx lr",
     "void F(int *p) { *p = 0x80000000; }", "void F(int *p) { *p = 0; }", "at the end"),
    ("an address that is one too high", 0x1230C0, "add r1, r0, #1; str r1, [r0, #4]; bx lr",
     "void F(char *p) { *(char **)(p + 4) = p + 1; }", "void F(char *p) { *(char **)(p + 4) = p + 2; }", "at the end"),
    ("such a whole number as an argument", 0x123100, "push {r4, lr}; mov r1, #0x40000000; mov r2, #0; bl f_110100; pop {r4, pc}",
     "int func_00110100(int, int, int); void F(int p) { func_00110100(p, 0x40000000, 0); }",
     "int func_00110100(int, int, int); void F(int p) { func_00110100(p, 0x40000001, 0); }", "argument 2 (r1)"),
    ("0 - x for -x (right: only the sign of a zero is another), and x", 0x123140, "vldr s0, [r0]; vneg.f32 s0, s0; vstr s0, [r0, #4]; bx lr",
     "void F(float *p) { p[1] = 0.0f - p[0]; }", "void F(float *p) { p[1] = p[0]; }", "at the end"),
    ("a product in another order (right: only its rounding is another), and 0.01% more", 0x123180,
     "vldr s0, [r0]; vldr s1, [r0, #4]; vldr s2, [r0, #8]; vmul.f32 s0, s0, s1; vmul.f32 s0, s0, s2; vmov r1, s0; str r1, [r0, #12]; bx lr",
     "void F(float *p) { p[3] = p[0] * (p[1] * p[2]); }", "void F(float *p) { p[3] = p[0] * p[1] * p[2] * 1.0001f; }", "at the end"),
    ("the upper bytes of a local whose first byte the called function sets itself", 0x1231C0,
     "push {r4, lr}; sub sp, sp, #8; mov r4, r0; ldr r1, [r0]; str r1, [sp]; mov r0, sp; bl f_110480; str r0, [r4, #4]; add sp, sp, #8; pop {r4, pc}",
     "int func_00110480(char *); void F(int *p) { int v = p[0]; p[1] = func_00110480((char *)&v); }",
     "int func_00110480(char *); void F(int *p) { int v = (unsigned char)p[0]; p[1] = func_00110480((char *)&v); }", "(a local)"),
    ("the upper bytes of a local that the called function reads as a byte and as a word", 0x123200,
     "push {r4, lr}; sub sp, sp, #8; mov r4, r0; ldr r1, [r0]; str r1, [sp]; mov r0, sp; bl f_1104B0; str r0, [r4, #4]; add sp, sp, #8; pop {r4, pc}",
     "int func_001104B0(unsigned char *); void F(int *p) { int v = p[0]; p[1] = func_001104B0((unsigned char *)&v); }",
     "int func_001104B0(unsigned char *); void F(int *p) { int v = (unsigned char)p[0]; p[1] = func_001104B0((unsigned char *)&v); }", "(a local)"),
    ("the second word of eight bytes read at once", 0x123240,
     "push {r4, lr}; mov r4, r0; mov r1, #3; str r1, [r0, #4]; bl f_110440; str r0, [r4, #8]; mov r1, #0; str r1, [r4, #4]; pop {r4, pc}",
     "int func_00110440(int *); void F(int *p) { p[1] = 3; p[2] = func_00110440(p); p[1] = 0; }",
     "int func_00110440(int *); void F(int *p) { p[1] = 4; p[2] = func_00110440(p); p[1] = 0; }", "reads"),
    ("an argument that happens to be what the last called function left in its register", 0x123280,
     "push {r4, lr}; mov r4, r0; bl f_110200; ldr r1, [r4]; mov r0, r4; bl f_110240; pop {r4, pc}",
     "void func_00110200(int *); void func_00110240(int, unsigned); void F(int *p) { func_00110200(p); func_00110240((int)p, p[0]); }",
     "void func_00110200(int *); void func_00110240(int, unsigned); void F(int *p) { func_00110200(p); func_00110240((int)p, p[1]); }", "argument 2 (r1)"),
    ("its own fifth argument, handed on by a jump", 0x1232C0, "add r1, r1, #1; b f_110380",
     "void func_00110380(int, int, int, int, int); void F(int param_1, int param_2, int param_3, int param_4, int param_5) { func_00110380(param_1, param_2 + 1, param_3, param_4, param_5); }",
     "void func_00110380(int, int, int, int, int); void F(int param_1, int param_2, int param_3, int param_4, int param_5) { func_00110380(param_1, param_2 + 1, param_3, param_4, param_5 + 1); }",
     "argument 5 (k0)"),
    ("one local given twice, for which the text has two", 0x123300,
     "push {r4, lr}; sub sp, sp, #8; mov r4, r0; ldr r1, [r0]; str r1, [sp]; mov r0, sp; mov r1, sp; bl f_110400; str r0, [r4, #4]; add sp, sp, #8; pop {r4, pc}",
     "int func_00110400(int *, int *); void F(int *p) { int a = p[0]; p[1] = func_00110400(&a, &a); }",
     "int func_00110400(int *, int *); void F(int *p) { int a = p[0], b = a; p[1] = func_00110400(&a, &b); }", "argument 2 (r1)"),
    ("two locals, for which the text has one", 0x123340,
     "push {r4, lr}; sub sp, sp, #8; mov r4, r0; ldr r1, [r0]; str r1, [sp]; str r1, [sp, #4]; mov r0, sp; add r1, sp, #4; bl f_110400; str r0, [r4, #4]; add sp, sp, #8; pop {r4, pc}",
     "int func_00110400(int *, int *); void F(int *p) { int a = p[0], b = a; p[1] = func_00110400(&a, &b); }",
     "int func_00110400(int *, int *); void F(int *p) { int a = p[0]; p[1] = func_00110400(&a, &a); }", "argument 2 (r1)"),
    ("a byte's extension that matters only in the last of 24 calls", 0x123380,
     "push {r4, r5, r6, lr}; mov r4, r0; ldrsb r5, [r0, #12]; mov r6, #0; 1: cmp r6, #23; moveq r2, #7; movne r2, #0; str r2, [r4]; mov r1, r5; mov r0, r4; bl f_1103C0;"
     "add r6, r6, #1; cmp r6, #24; blo 1b; pop {r4, r5, r6, pc}",
     "void func_001103C0(int *, unsigned); void F(int *p) { for (int i = 0; i < 24; i++) { p[0] = i == 23 ? 7 : 0; func_001103C0(p, *(signed char *)(p + 3)); } }",
     "void func_001103C0(int *, unsigned); void F(int *p) { for (int i = 0; i < 24; i++) { p[0] = i == 23 ? 7 : 0; func_001103C0(p, *(unsigned char *)(p + 3)); } }",
     "argument 2 (r1)"),
    ("the high half of a result of 64 bits", 0x123400, "ldr r0, [r0]; mov r1, #5; bx lr",
     "long long F(unsigned *p) { return 5LL << 32 | *p; }", "long long F(unsigned *p) { return 6LL << 32 | *p; }", "result r1"),
    ("an argument after the named ones", 0x123440, "push {r4, lr}; ldr r2, [r0, #4]; mov r1, r0; bl f_110600; pop {r4, pc}",
     "void func_00110600(int *, char *, ...); void F(int *p) { func_00110600(p, (char *)p, p[1]); }",
     "void func_00110600(int *, char *, ...); void F(int *p) { func_00110600(p, (char *)p, p[2]); }", "r2 ="),
    ("a double after the named ones", 0x123480,
     "push {r4, lr}; sub sp, sp, #8; vldr s0, [r0, #4]; vcvt.f64.f32 d0, s0; vstr d0, [sp]; mov r2, #7; mov r1, r0; bl f_110640; add sp, sp, #8; pop {r4, pc}",
     "void func_00110640(int *, char *, ...); void F(int *p) { func_00110640(p, (char *)p, 7, (double)*(float *)(p + 1)); }",
     "void func_00110640(int *, char *, ...); void F(int *p) { func_00110640(p, (char *)p, 7, (double)*(float *)(p + 2)); }", "on the stack"),
    ("the low word of a double, a small number", 0x1234C0, "push {r4, lr}; mov r4, r0; bl f_110680; vmov r1, s0; str r1, [r4, #8]; pop {r4, pc}",
     "double func_00110680(int *); void F(int *p) { union { double d; int i[2]; } u; u.d = func_00110680(p); p[2] = u.i[0]; }",
     "double func_00110680(int *); void F(int *p) { union { double d; int i[2]; } u; u.d = func_00110680(p); p[2] = 0; }", "at the end"),
    ("a double whose low word would be no number as a float", 0x123500,
     "mvn r1, #0; ldr r2, [r0]; bic r2, r2, #0x40000000; vmov d0, r1, r2; vcmpe.f64 d0, #0; vmrs APSR_nzcv, fpscr; movgt r3, #1; movle r3, #0; str r3, [r0, #4]; bx lr",
     "void F(int *p) { union { int i[2]; double d; } u = {{-1, p[0] & ~0x40000000}}; p[1] = u.d > 0; }",
     "void F(int *p) { union { int i[2]; double d; } u = {{-1, p[0] & ~0x40000000}}; p[1] = u.d < 0; }", "at the end"),
    ("a byte that the callers give without a sign", 0x123540, "str r1, [r0]; bx lr",
     "void F(int *p, unsigned char v) { *p = v; }", "void F(int *p, signed char v) { *p = v; }", "at the end"),
    ("its caller", 0x123580, "push {r4, lr}; ldrb r1, [r0, #4]; bl f_123540; pop {r4, pc}",
     "void func_00123540(int *, unsigned char); void F(int *p) { func_00123540(p, *(unsigned char *)(p + 1)); }",
     "void func_00123540(int *, unsigned char); void F(int *p) { func_00123540(p, *(unsigned char *)(p + 1) & 0x7F); }", "argument 2 (r1)"),
    ("a short that the callers give with a sign", 0x1235C0, "str r1, [r0]; bx lr",
     "void F(int *p, short v) { *p = v; }", "void F(int *p, unsigned short v) { *p = v; }", "at the end"),
    ("its caller, too", 0x123600, "push {r4, lr}; ldrsh r1, [r0, #4]; bl f_1235C0; pop {r4, pc}",
     "void func_001235C0(int *, short); void F(int *p) { func_001235C0(p, *(short *)(p + 1)); }",
     "void func_001235C0(int *, short); void F(int *p) { func_001235C0(p, *(short *)(p + 1) & 0x7FFF); }", "argument 2 (r1)"),
    ("a word of a local that the called function hardly ever looks at", 0x1236C0,
     "push {r4, lr}; sub sp, sp, #8; ldr r2, [r0, #12]; ldr r3, [r0, #16]; stm sp, {r2, r3}; mov r1, sp; bl f_1106C0; add sp, sp, #8; pop {r4, pc}",
     "void func_001106C0(int *, int *); void F(int *p) { int v[2]; v[0] = p[3]; v[1] = p[4]; func_001106C0(p, v); }",
     "void func_001106C0(int *, int *); void F(int *p) { int v[2] = {0}; v[0] = p[3]; func_001106C0(p, v); }", "may read"),
    ("a way through that needs a 0 and an address, where a called function goes through another 0", 0x123700,
     "push {r4, lr}; cmp r1, #0; popne {r4, pc}; mov r4, r0; ldr r0, [r0, #8]; cmp r0, #0; popeq {r4, pc}; bl f_110700; mov r1, #5; str r1, [r4, #12]; pop {r4, pc}",
     "void func_00110700(int **); void F(int *p, int q) { if (q) return; if (p[2]) { func_00110700((int **)p[2]); p[3] = 5; } }",
     "void func_00110700(int **); void F(int *p, int q) { if (q) return; if (p[2]) { func_00110700((int **)p[2]); p[3] = 6; } }", "at the end"),
    ("a letter below the digits taken for one, which only shows with a comma", 0x123740,
     "ldrh r1, [r0]; sub r2, r1, #48; cmp r2, #10; bhs 1f; cmp r1, #44; moveq r0, #1; movne r0, #2; bx lr; 1: mov r0, #2; bx lr",
     "int F(unsigned short *p) { int c = *p; if ((unsigned)(c - 48) < 10) { if (c == 44) return 1; } return 2; }",
     "int F(unsigned short *p) { int c = *p; if (c - 48 < 10) { if (c == 44) return 1; } return 2; }", "result r0"),
    ("a speed that a called function makes exactly 0, its size compared without a sign", 0x123780,
     "push {r4, lr}; mov r4, r0; bl f_110740; vldr s0, [r4]; vcmpe.f32 s0, #0; vmrs APSR_nzcv, fpscr; popgt {r4, pc}; vneg.f32 s0, s0; vmov r0, s0;"
     "ldr r1, =0x3DCCCCCD; cmp r0, r1; movlt r2, #1; movge r2, #0; str r2, [r4, #8]; pop {r4, pc}",
     "void func_00110740(float *); void F(float *p) { union { float f; int i; } u; func_00110740(p); if (*p > 0) return; u.f = -*p; ((int *)p)[2] = u.i < 0x3DCCCCCD; }",
     "void func_00110740(float *); void F(float *p) { union { float f; int i; } u; func_00110740(p); if (*p > 0) return; u.f = -*p; ((int *)p)[2] = (unsigned)u.i < 0x3DCCCCCD; }",
     "at the end"),
    ("a word that has to be another one and 0 at the same time", 0x123800,
     "ldr r1, [r0]; ldr r2, [r0, #4]; cmp r1, r2; bxne lr; cmp r1, #0; bxne lr; mov r3, #5; str r3, [r0, #8]; bx lr",
     "void F(int *p) { if (p[0] == p[1] && p[0] == 0) p[2] = 5; }", "void F(int *p) { if (p[0] == p[1] && p[0] == 0) p[2] = 6; }", "at the end"),
    ("a word of a local that is filled for a call through a pointer", 0x123840,
     "push {r4, lr}; sub sp, sp, #8; mov r4, r0; mov r2, #3; mov r3, #4; stm sp, {r2, r3}; mov r1, sp; ldr r2, [r0]; ldr r2, [r2, #0x10]; blx r2; add sp, sp, #8; pop {r4, pc}",
     "typedef int code(); void F(int *p) { int v[2] = {3, 4}; (**(code **)(*p + 0x10))(p, v); }",
     "typedef int code(); void F(int *p) { int v[2] = {3, 0}; (**(code **)(*p + 0x10))(p, v); }", "may read"),
    ("two arguments whose upper bits matter only together", 0x123880, "push {r4, lr}; mov r1, #0; mov r2, #0; bl f_110780; pop {r4, pc}",
     "void func_00110780(int *, int, int); void F(int *p) { func_00110780(p, 0, 0); }",
     "void func_00110780(int *, int, int); void F(int *p) { func_00110780(p, 256, 256); }", "argument 2 (r1)"),
    ("a float result, lost", 0x1238C0, "vadd.f32 s0, s0, s0; bx lr", "float F(float x) { return x + x; }", "void F(float x) { }", "ours has no result"),
    ("who reads it", 0x123900, "push {r4, lr}; mov r4, r0; vldr s0, [r0]; bl f_1238C0; vstr s0, [r4, #4]; pop {r4, pc}",
     "float func_001238C0(float); void F(float *p) { p[1] = func_001238C0(p[0]); }", "float func_001238C0(float); void F(float *p) { p[1] = -func_001238C0(p[0]); }",
     "at the end"),
    ("a result above 255 made a byte", 0x123940, "ldr r1, [r0]; cmp r1, #0; movne r0, #256; moveq r0, #0; bx lr",
     "int F(int *p) { return *p ? 256 : 0; }", "unsigned char F(int *p) { return *p ? 256 : 0; }", "result r0"),
    ("who keeps it", 0x123980, "push {r4, lr}; mov r4, r0; bl f_123940; str r0, [r4, #4]; pop {r4, pc}",
     "int func_00123940(int *); void F(int *p) { p[1] = func_00123940(p); }", "int func_00123940(int *); void F(int *p) { p[1] = func_00123940(p) + 1; }", "at the end"),
    ("bits given back as they are, where ours says yes or no to one who keeps them", 0x1239C0, "ldr r0, [r0]; and r0, r0, #0x30000; bx lr",
     "int F(int *p) { return *p & 0x30000; }", "_Bool F(int *p) { return *p & 0x30000; }", "result r0"),
    ("who keeps them", 0x123A00, "push {r4, lr}; mov r4, r0; bl f_1239C0; str r0, [r4, #4]; pop {r4, pc}",
     "int func_001239C0(int *); void F(int *p) { p[1] = func_001239C0(p); }", "int func_001239C0(int *); void F(int *p) { p[1] = !func_001239C0(p); }", "at the end"),
    ("bits given back as they are, where ours says yes or no (right: who asks only tests them), the wrong way round", 0x123A40,
     "ldr r0, [r0]; and r0, r0, #0x30000; bx lr", "_Bool F(int *p) { return *p & 0x30000; }", "_Bool F(int *p) { return !(*p & 0x30000); }", "result r0"),
    ("who tests them", 0x123A80, "push {r4, lr}; mov r4, r0; bl f_123A40; cmp r0, #0; movne r1, #1; moveq r1, #2; str r1, [r4, #4]; pop {r4, pc}",
     "_Bool func_00123A40(int *); void F(int *p) { p[1] = func_00123A40(p) ? 1 : 2; }", "_Bool func_00123A40(int *); void F(int *p) { p[1] = func_00123A40(p) ? 1 : 3; }",
     "at the end"),
    ("an argument of a function that has no text", 0x123AC0, "push {r4, lr}; mov r1, #7; bl f_1107C0; pop {r4, pc}",
     "void func_001107C0(int *, int); void F(int *p) { func_001107C0(p, 7); }", "void func_001107C0(int *, int); void F(int *p) { func_001107C0(p, 8); }", "r1 = 00000007"),
    ("-1 compared with a big whole number, neither of them a float", 0x123B00,
     "ldr r1, [r0]; mov r2, #0x40000000; cmp r1, r2; movlt r3, #1; movge r3, #0; str r3, [r0, #4]; bx lr",
     "void F(int *p) { p[1] = p[0] < 0x40000000; }", "void F(int *p) { p[1] = p[0] != -1 && p[0] < 0x40000000; }", "at the end"),
    ("a float argument of a function that uses it after a call that it does not always make", 0x123B40,
     "push {r4, lr}; vldr s0, [r0, #8]; bl f_110800; pop {r4, pc}",
     "void func_00110800(float *, float); void F(float *p) { func_00110800(p, p[2]); }", "void func_00110800(float *, float); void F(float *p) { func_00110800(p, 11.0f); }",
     "argument 2 (s0)"),
    ("the wrong number kept, before the function reads where nothing is", 0x123B80,
     "ldr r1, [r0]; cmp r1, #0; bxeq lr; mov r2, #7; str r2, [r0, #4]; mov r3, #0x30000000; ldr r3, [r3]; bx lr",
     "void F(int *p) { if (p[0]) { p[1] = 7; *(volatile int *)0x30000000; } }", "void F(int *p) { if (p[0]) p[1] = 8; }", "game 00000007 ours 00000008"),
    ("the wrong number kept, before a shift by 40", 0x123BC0, "mov r2, #7; str r2, [r0, #4]; ldr r1, [r0]; and r1, r1, #1; add r1, r1, #40; mov r2, #1; lsl r2, r2, r1; str r2, [r0, #8]; bx lr",
     "void F(int *p) { p[1] = 7; p[2] = 1 << (p[0] & 1) + 40; }", "void F(int *p) { p[1] = 8; p[2] = 1 << (p[0] & 1) + 40; }", "game 00000007 ours 00000008"),
    ("a number that is not 0, for which the text asks for 1", 0x123C00, "ldrb r1, [r0]; cmp r1, #0; movne r2, #5; moveq r2, #2; str r2, [r0, #4]; bx lr",
     "void F(unsigned char *p) { *(int *)(p + 4) = *p ? 5 : 2; }", "void F(unsigned char *p) { *(int *)(p + 4) = *p == 1 ? 5 : 2; }", "at the end"),
    ("a whole number without a sign made a float", 0x1237C0, "vldr s0, [r0]; vcvt.f32.u32 s0, s0; vstr s0, [r0, #4]; bx lr",
     "void F(unsigned *p) { ((float *)p)[1] = (float)*p; }", "void F(int *p) { ((float *)p)[1] = (float)*p; }", "at the end"),
    ("two locals for a call through a pointer, the first handed over only sometimes", 0x124000,
     "push {r4, lr}; sub sp, sp, #24; mov r1, #3; str r1, [sp, #8]; str r1, [sp, #12]; mov r1, #4; str r1, [sp, #16]; mov r1, #5; str r1, [sp, #20]; ldr r1, [r0, #4];"
     "ldr r3, [r0]; ldr r3, [r3, #0x10]; cmp r1, #0; addne r1, sp, #8; add r2, sp, #16; blx r3; add sp, sp, #24; pop {r4, pc}",
     "typedef int code(); void F(int *p) { int a[2] = {3, 3}, b[2] = {4, 5}; (**(code **)(*p + 0x10))(p, p[1] ? a : 0, b); }",
     "typedef int code(); void F(int *p) { int a[2] = {3, 3}, b[2] = {4, 0}; (**(code **)(*p + 0x10))(p, p[1] ? a : 0, b); }", "may read"),
    ("a failed check that ends the program: what the code behind it does never happens", 0x124080,
     "push {r4, lr}; mov r4, r0; ldr r1, [r0]; cmp r1, #5; bls 1f; bl f_110840; 1: mov r1, #7; str r1, [r4, #4]; pop {r4, pc}",
     "void func_00110840(int); void F(unsigned *p) { if (p[0] > 5) { func_00110840((int)p); return; } p[1] = 7; }",
     "void func_00110840(int); void F(unsigned *p) { if (p[0] > 5) { func_00110840((int)p); return; } p[1] = 8; }", "at the end"),
    ("a word that the 3DS shows to all programs", 0x124100, "ldr r1, =0x1FF81000; ldrb r1, [r1, #0x84]; ldr r2, [r0]; add r1, r1, r2; str r1, [r0, #4]; bx lr",
     "void F(int *p) { p[1] = p[0]; }", "void F(int *p) { p[1] = p[0] + 1; }", "at the end"),
    ("a vector in s0 to s2, which ours leaves in memory, y and z changed about", 0x124180, "vldmia r0, {s0, s1, s2}; bx lr",
     "float *albw_s012_get(void); void F(float *p) { float *v = albw_s012_get(); v[0] = p[0]; v[1] = p[1]; v[2] = p[2]; }",
     "float *albw_s012_get(void); void F(float *p) { float *v = albw_s012_get(); v[0] = p[0]; v[1] = p[2]; v[2] = p[1]; }", "result s1"),
    ("who reads it", 0x124200, "push {r4, lr}; mov r4, r0; bl f_124180; add r0, r4, #16; vstmia r0, {s0, s1, s2}; pop {r4, pc}",
     "void func_00124180(float *); float *albw_s012_get(void); void F(float *p) { float *v; func_00124180(p); v = albw_s012_get(); p[4] = v[0]; p[5] = v[1]; p[6] = v[2]; }",
     "void func_00124180(float *); float *albw_s012_get(void); void F(float *p) { float *v; func_00124180(p); v = albw_s012_get(); p[4] = v[0]; p[5] = v[1]; p[6] = v[1]; }", "at the end"),
    ("a vector of which ours gives the first number only", 0x124280, "vldmia r0, {s0, s1, s2}; bx lr",
     "float *albw_s012_get(void); float F(float *p) { float *v = albw_s012_get(); v[0] = p[0]; v[1] = p[1]; v[2] = p[2]; return p[0]; }", "float F(float *p) { return p[0]; }",
     "result s1"),
    ("who reads all of it", 0x124300, "push {r4, lr}; mov r4, r0; bl f_124280; add r0, r4, #16; vstmia r0, {s0, s1, s2}; pop {r4, pc}",
     "float func_00124280(float *); float *albw_s012_get(void); void F(float *p) { p[4] = func_00124280(p); p[5] = albw_s012_get()[1]; p[6] = albw_s012_get()[2]; }",
     "float func_00124280(float *); float *albw_s012_get(void); void F(float *p) { p[4] = func_00124280(p); p[5] = p[6] = albw_s012_get()[2]; }", "at the end"),
    ("a number that is there for a while, before a loop whose end the game's side does not reach", 0x124380,
     "mov r2, #7; str r2, [r0, #4]; mov r1, #0x10000000; 1: subs r1, r1, #1; bne 1b; mov r2, #8; str r2, [r0, #4]; bx lr",
     "void F(volatile int *p) { p[1] = 7; p[1] = 8; }", "void F(volatile int *p) { p[1] = 6; p[1] = 8; }", "game 00000007 ours 00000008"),
    ("a function called by the name of its version with all parameters", 0x124400, "push {r4, lr}; ldr r1, [r0, #4]; ldr r2, [r0, #8]; bl f_110100; pop {r4, pc}",
     "int albw_exact(int, int, int); void F(int p) { albw_exact(p, *(int *)(p + 4), *(int *)(p + 8)); }",
     "int albw_exact(int, int, int); void F(int p) { albw_exact(p, *(int *)(p + 4), 0); }", "argument 3 (r2)"),
    ("a place far inside a big object", 0x123640, "add r0, r0, #0x200000; ldr r1, [r0, #4]; add r1, r1, #1; str r1, [r0, #4]; bx lr",
     "void F(char *p) { *(int *)(p + 0x200004) += 1; }", "void F(char *p) { *(int *)(p + 0x200004) += 2; }", "at the end"),
]
# a local that the text does not set: the build starts it at 0, and only with other numbers in it (--unset) the lost line shows
UNSET = ("the 0 of a vector that the text has lost", 0x122A00,
         "push {r4, lr}; sub sp, sp, #16; mov r4, r0; ldm r0, {r1, r2}; mov r3, #0; stm sp, {r1, r2, r3}; mov r0, sp; bl f_110140; vstr s0, [r4, #24];"
         "add sp, sp, #16; pop {r4, pc}",
         "float func_00110140(float *); void F(float *p) { float a[3]; a[0] = p[0]; a[1] = p[1]; a[2] = 0; p[6] = func_00110140(a); }",
         "float func_00110140(float *); void F(float *p) { float a[3]; a[0] = p[0]; a[1] = p[1]; p[6] = func_00110140(a); }", "(a local)")
CASES.append(UNSET)
# the PC gives a structure back in memory, the 3DS one of one word in r0: not compared (no function of the game's text does this)
APART = 0x123680, "ldr r0, [r0, #4]; bx lr", "struct S { int a; }; struct S func_00123680(int *p) { struct S s = {p[1]}; return s; }"
# nor one that takes arguments without names itself: they stand at other places
OPEN = 0x125E40, "str r1, [r0]; bx lr", "void func_00125E40(int *p, ...) { __builtin_va_list a; __builtin_va_start(a, p); *p = __builtin_va_arg(a, int); }"
# texts with two mistakes each, for the command and its file of known differences
TWICE = {0x123C40: ("mov r1, #1; str r1, [r0, #4]; mov r1, #2; str r1, [r0, #8]; bx lr", "void func_00123C40(int *p) { p[1] = 3; p[2] = 4; }"),
         0x123C80: ("push {r4, lr}; mov r4, r0; mov r1, #5; bl f_110240; mov r0, r4; mov r1, #6; bl f_110240; pop {r4, pc}",
                    "void func_00110240(int, unsigned); void func_00123C80(int p) { func_00110240(p, 7); func_00110240(p, 8); }"),
         0x124480: ("push {r4, lr}; sub sp, sp, #8; mov r4, r0; mov r1, #1; mov r2, #2; mov r0, sp; bl f_110100; ldm sp, {r1, r2}; str r1, [r4, #4]; str r2, [r4, #8];"
                    "mov r1, #5; str r1, [r4, #12]; add sp, sp, #8; pop {r4, pc}",
                    "int func_00110100(int, int, int); void func_00124480(int *p) { func_00110100((int)(p + 1), 1, 2); p[3] = 6; }"),
         0x124500: ("push {r4, lr}; mov r4, r0; bl f_110180; mov r0, r4; mov r1, #5; bl f_110240; mov r0, r4; bl f_110180; pop {r4, pc}",
                    "void func_00110240(int, unsigned); int func_00110180(int); int func_00124500(int p) { func_00110240(p, 5); return func_00110180(p); }"),
         0x124580: ("mov r1, #100; mov r2, #1; 1: str r2, [r0, r1, lsl #2]; subs r1, r1, #1; bne 1b; bx lr",
                    "void func_00124580(int *p) { for (int i = 1; i <= 100; i++) p[i] = 2; }"),
         0x125D00: ("mov r1, #100; mov r2, #1; 1: str r2, [r0, r1, lsl #2]; subs r1, r1, #1; bne 1b; bx lr",
                    "void func_00125D00(int *p) { for (int i = 1; i <= 100; i++) p[i] = i < 100 ? 2 : 3; }"),
         0x125D40: ("mov r1, #1; str r1, [r0]; ldr r2, [r0, #4]; and r2, r2, #1; add r2, r2, #40; lsr r1, r1, r2; str r1, [r0, #8]; bx lr",
                    "void func_00125D40(int *p) { p[0] = 2; p[2] = 9; }"),
         0x125D80: ("push {r4, lr}; mov r4, r0; mov r1, #5; bl f_110240; add r0, r4, #16; mov r1, #6; bl f_110240; pop {r4, pc}", "void func_00125D80(int *p) { }"),
         0x125DC0: ("push {r4, lr}; mov r4, r0; mov r1, #5; bl f_110240; mov r0, r4; bl f_110200; add r0, r4, #4; bl f_110200; mov r1, #5; str r1, [r4, #12]; pop {r4, pc}",
                    "void func_00110200(int *), func_00110240(int *, unsigned); void func_00125DC0(int *p) { func_00110240(p, 5); func_00110240(p, 1); func_00110200(p + 1); p[3] = 6; }"),
         0x125E80: ("push {r4, lr}; mov r4, r0; mov r1, #5; bl f_110240; mov r0, r4; bl f_110200; mov r1, #5; str r1, [r4, #12]; pop {r4, pc}",
                    "void func_00110200(int *), func_00110240(int *, unsigned); void func_00125E80(int *p) { func_00110240(p, 5); func_00110240(p, 1); func_00110200(p); p[3] = 6; }"),
         0x125EC0: ("push {r4, lr}; mov r4, r0; b 2f; 1: bl f_110240; mov r1, #5; str r1, [r4, #12]; pop {r4, pc}; 2: bl f_110200; mov r0, r4; mov r1, #7; b 1b",
                    "void func_00110240(int *, unsigned); void func_00125EC0(int *p) { func_00110240(p, 7); p[3] = 6; }"),
         0x127000: ("push {r4, lr}; mov r4, r0; mov r1, #5; bl f_110240; mov r0, r4; bl f_110200; pop {r4, pc}",
                    "void func_00110200(int *), func_00110240(int *, unsigned); void func_00127000(int *p) { func_00110240(p, 5); func_00110240(p, 5); *p = 9; func_00110200(p); }"),
         0x126E40: ("push {r4, lr}; sub sp, sp, #16; mov r4, r0; mov r1, #0; str r1, [sp]; mov r0, sp; mov r1, #5; bl f_110240; mov r0, sp; bl f_110200; ldr r1, [sp];"
                    "str r1, [r4, #4]; add sp, sp, #16; pop {r4, pc}",
                    "void func_00110200(volatile int *), func_00110240(volatile int *, unsigned); void func_00126E40(int *p) { volatile int x[3]; x[0] = 0; func_00110240(x, 5);"
                    " func_00110240(x, 5); x[0] = 1; func_00110200(x); p[1] = x[0]; }"),
         0x126E80: ("push {r4, lr}; mov r4, r0; mov r1, #5; bl f_110240; mov r0, r4; bl f_110200; mov r2, #0x30000000; ldr r3, [r2]; pop {r4, pc}",
                    "void func_00110200(int *), func_00110240(int *, unsigned); void func_00126E80(int *p) { func_00110200(p); func_00110240(p, 7); *(volatile int *)0x30000000; }"),
         0x126F40: ("push {r4, lr}; mov r4, r0; mov r1, #7; str r1, [r0, #16]; mov r1, #5; bl f_110240; mov r0, r4; bl f_110200; pop {r4, pc}",
                    "void func_00110200(int *), func_00110240(int *, unsigned); void func_00126F40(int *p) { p[4] = 8; func_00110200(p); func_00110240(p, 5); }"),
         0x126EC0: ("push {r4, lr}; mov r4, r0; mov r1, #5; bl f_110240; mov r1, #7; str r1, [r4, #16]; pop {r4, pc}",
                    "void func_00110240(int *, unsigned); void func_00126EC0(int *p) { func_00110240(p, 5); func_00110240(p, 6); }"),
         0x126F00: ("push {r4, lr}; mov r1, #0x700; str r1, [r0, #8]; mov r1, #5; bl f_110240; pop {r4, pc}",
                    "void func_00110240(int *, unsigned); void func_00126F00(int *p) { p[2] = 0x800; func_00110240(p, 6); }"),
         0x127040: ("push {r4, lr}; mov r4, r0; mov r1, #5; bl f_110240; mov r1, #7; str r1, [r4, #16]; pop {r4, pc}",
                    "void func_00110240(int *, unsigned); void func_00127040(int *p) { func_00110240(p, 5); p[4] = 8; func_00110240(p, 6); }"),
         0x127080: ("push {r4, lr}; mov r4, r0; mov r1, #5; bl f_110240; mov r1, #7; str r1, [r4, #16]; pop {r4, pc}",
                    "void func_00110240(int *, unsigned); void func_00127080(int *p) { func_00110240(p, 5); p[4] = 7; func_00110240(p, 6); }"),
         0x1270C0: ("push {r4, lr}; mov r4, r0; mov r1, #5; bl f_110240; mov r1, #7; str r1, [r4, #16]; mov r0, r4; bl f_110200; pop {r4, pc}",
                    "void func_00110240(int *, unsigned); void func_001270C0(int *p) { func_00110240(p, 5); p[4] = 8; func_00110240(p, 6); }"),
         0x127100: ("push {r4, lr}; bl f_110980; pop {r4, pc}", "int func_00110980(int); void func_00127100(int p) { func_00110980(p); }"),
         0x1271C0: ("push {r4, lr}; mov r1, #1; str r1, [r0, #4]; bl f_110200; pop {r4, pc}", "void func_001271C0(volatile int *p) { for (p[1] = 2; ; p[1]++) ; }"),
         0x127180: ("ldr r1, [r0, #4]; mov r2, #0; str r2, [r0, #4]; cmp r1, #0x1000; moveq r2, #1; str r2, [r0, #8]; bx lr", "void func_00127180(int *p) { p[1] = 0; p[2] = 0; }"),
         0x127140: ("push {r4, lr}; mov r4, r0; bl f_127100; str r0, [r4, #4]; pop {r4, pc}", "int func_00127100(int *); void func_00127140(int *p) { p[1] = func_00127100(p); }")}
CASES += [
    ("an address that a call which gets stuck should have left in a local", 0x124800,
     "push {r4, lr}; sub sp, sp, #8; mov r4, r0; mov r1, sp; bl f_110880; ldr r1, [sp]; ldr r2, [r1, #8]; str r2, [r4, #4]; add sp, sp, #8; pop {r4, pc}",
     "void func_00110880(int, int *); void F(int *p) { int q = 0; func_00110880((int)p, &q); p[1] = ((int *)q)[2]; }",
     "void func_00110880(int, int *); void F(int *p) { int q = 0; func_00110880((int)p, &q); p[1] = ((int *)q)[3]; }", "at the end"),
    ("nine numbers of things of 0x50C bytes", 0x124880, "push {r4, r5}; mov r3, #0x140; add r3, r3, #3; mov r4, #0; mov r5, #1; 1: ldr r1, [r0, r5, lsl #2]; mul r2, r1, r3;"
     "add r2, r0, r2, lsl #2; ldrsh r2, [r2, #0x70]; add r4, r4, r2; add r5, r5, #1; cmp r5, #10; blt 1b; str r4, [r0, #0x40]; pop {r4, r5}; bx lr",
     "void F(int *p) { int s = 0; for (int k = 1; k < 10; k++) s += *(short *)((char *)p + p[k] * 0x50C + 0x70); p[16] = s; }",
     "void F(int *p) { int s = 0; for (int k = 1; k < 10; k++) s += *(short *)((char *)p + p[k] * 0x508 + 0x70); p[16] = s; }", "at the end"),
    ("a place given by how far it is from the object", 0x124900, "ldr r1, [r0, #0x1c]; add r1, r1, r0; ldr r2, [r1, #4]; str r2, [r0, #8]; bx lr",
     "void F(int *p) { p[2] = *(int *)((char *)p + p[7] + 4); }", "void F(int *p) { p[2] = *(int *)((char *)p + p[7] + 8); }", "at the end"),
    ("something after 336 calls", 0x124980,
     "push {r4, r5, lr}; mov r4, r0; mov r5, #0; 1: mov r0, r4; bl f_110200; add r5, r5, #1; cmp r5, #0x150; blt 1b; ldr r0, [r4, #4]; add r0, r0, #1; str r0, [r4, #4]; pop {r4, r5, pc}",
     "void func_00110200(int *); void F(int *p) { for (int i = 0; i < 0x150; i++) func_00110200(p); p[1]++; }",
     "void func_00110200(int *); void F(int *p) { for (int i = 0; i < 0x150; i++) func_00110200(p); p[1] += 2; }", "at the end"),
]
STUCK, LIVE, TEXT_OF_ITS_OWN = 0x124A00, 0x124D80, 0x125180
CASES += [
    ("an address that a call which gets stuck should have left in an object", STUCK,
     "push {r4, lr}; mov r4, r0; mov r2, #0; str r2, [r0, #0x30]; add r1, r0, #0x30; bl f_110880; ldr r1, [r4, #0x30]; ldr r2, [r1, #8]; str r2, [r4, #4]; pop {r4, pc}",
     "void func_00110880(int, int *); void F(int *p) { p[12] = 0; func_00110880((int)p, p + 12); p[1] = ((int *)p[12])[2]; }",
     "void func_00110880(int, int *); void F(int *p) { p[12] = 0; func_00110880((int)p, p + 12); p[1] = ((int *)p[12])[3]; }", "at the end"),
    ("a byte that a called function reads where its caller has set nothing", 0x124A80,
     "push {r4, lr}; sub sp, sp, #8; mov r4, r0; mov r2, #3; str r2, [sp]; str r2, [sp, #4]; mov r1, sp; bl f_1108C0; add sp, sp, #8; pop {r4, pc}",
     "void func_001108C0(int *, int *); void F(int *p) { int a[3] = {3, 3, 0}; func_001108C0(p, a); }",
     "void func_001108C0(int *, int *); void F(int *p) { int a[3] = {3, 4, 0}; func_001108C0(p, a + 1); }", "reads"),
    ("a number that looks like an address of the emulator's own", 0x124B00, "push {r4, lr}; mov r4, r0; bl f_110900; ldr r1, [r4]; add r0, r0, r1; str r0, [r4, #4]; pop {r4, pc}",
     "int func_00110900(void); void F(int *p) { p[1] = func_00110900() + p[0]; }", "int func_00110900(void); void F(int *p) { p[1] = func_00110900() - p[0]; }", "at the end"),
    ("a first access to a place that is none", 0x124B80, "ldr r3, =0x12345678; cmp r1, r3; moveq r2, #0; streq r1, [r2]; str r1, [r0, #4]; bx lr",
     "void F(int *p, int a) { if (a == 0x12345678) *(volatile int *)0 = a; p[1] = a; }",
     "void F(int *p, int a) { if (a == 0x12345678) *(volatile int *)0 = a; p[1] = a + 1; }", "at the end"),
    ("a float given back, where ours gives a whole number", 0x124C00, "vldr s0, [r0]; vldr s1, [r0, #4]; vadd.f32 s0, s0, s1; bx lr",
     "float F(float *p) { return p[0] + p[1]; }", "int F(float *p) { return 0; }", "ours gives a whole number"),
    ("who reads it, some way on", 0x124C80, "push {r4, lr}; mov r4, r0; ldr r1, [r0, #8]; cmp r1, #0; beq 1f; bl f_124C00; b 2f; 1: vldr s0, [r4]; 2: vstr s0, [r4, #12]; pop {r4, pc}",
     "float func_00124C00(float *); void F(float *p) { p[3] = ((int *)p)[2] ? func_00124C00(p) : p[0]; }",
     "float func_00124C00(float *); void F(float *p) { p[3] = ((int *)p)[2] ? func_00124C00(p) : p[1]; }", "at the end"),
    ("a call and a number through the pointers in an object", LIVE, "push {r4, lr}; mov r4, r0; ldr r1, [r0, #4]; ldr r0, [r0, #8]; blx r1; ldr r1, [r4]; ldr r1, [r1];"
     "str r1, [r4, #12]; pop {r4, pc}",
     "void F(int *p) { (*(void (**)(int))(p + 1))(p[2]); p[3] = *(int *)p[0]; }", "void F(int *p) { (*(void (**)(int))(p + 1))(p[2]); p[3] = p[0]; }", "at the end"),
    ("calls that another object of ours makes", 0x124D00, "push {r4, lr}; mov r4, r0; bl f_110200; mov r0, r4; bl f_110200; pop {r4, pc}",
     "void albw_twice(int *); void F(int *p) { albw_twice(p); }", "void albw_twice(int *); void F(int *p) { albw_twice(p + 1); }", "argument 1 (r0)"),
    ("the answer of a call that is handed on in two ways, by a text that says it has none", 0x124E00, "push {r4, lr}; mov r4, r0; bl f_110180; mov r1, #0; str r1, [r4, #4];"
     "ldr r1, [r4, #8]; tst r1, #1; bne 1f; pop {r4, lr}; b f_110980; 1: pop {r4, pc}",
     "int func_00110180(int *), func_00110980(int); void F(int *p) { int r = func_00110180(p); p[1] = 0; if (!(p[2] & 1)) func_00110980(r); }",
     "int func_00110180(int *), func_00110980(int); void F(int *p) { int r = func_00110180(p); p[1] = 1; if (!(p[2] & 1)) func_00110980(r); }", "at the end"),
    ("who takes it", 0x124E80, "push {r4, lr}; mov r4, r0; bl f_124E00; str r0, [r4, #12]; pop {r4, pc}",
     "int func_00124E00(int *); void F(int *p) { p[3] = func_00124E00(p); }", "int func_00124E00(int *); void F(int *p) { p[3] = func_00124E00(p) + 1; }", "at the end"),
    ("an answer that is lost on one of two ways", 0x125080, "push {r4, lr}; mov r4, r0; bl f_110180; ldr r1, [r4, #12]; ldr r2, [r4, #16]; mul r3, r1, r2; str r3, [r4, #4];"
     "ldr r1, [r4, #8]; tst r1, #1; bne 1f; ldr r0, [r4, #12]; pop {r4, lr}; b f_110980; 1: pop {r4, pc}",
     "int func_00110180(int *), func_00110980(int); int F(int *p) { int r = func_00110180(p); p[1] = p[3] * p[4]; return p[2] & 1 ? r : func_00110980(p[3]); }",
     "int func_00110180(int *), func_00110980(int); void F(int *p) { func_00110180(p); p[1] = p[3] * p[4]; if (!(p[2] & 1)) func_00110980(p[3]); }", "ours has no result"),
    ("who would take it", 0x125100, "push {r4, lr}; mov r4, r0; bl f_125080; str r0, [r4, #12]; pop {r4, pc}",
     "int func_00125080(int *); void F(int *p) { p[3] = func_00125080(p); }", "int func_00125080(int *); void F(int *p) { p[3] = func_00125080(p); }", "at the end"),
    ("the 0 for which nobody is called, asked for a little later", 0x124F00, "ldr r0, [r0, #16]; mov r3, r1; cmp r0, #0; beq 1f; mov r1, r3; b f_110180; 1: bx lr",
     "int func_00110180(int); void F(int *p) { if (p[4]) func_00110180(p[4]); }", "int func_00110180(int); void F(int *p) { if (p[4]) func_00110180(p[3]); }", "argument 1 (r0)"),
    ("who takes that", 0x124F80, "push {r4, lr}; mov r4, r0; bl f_124F00; cmp r0, #0; movne r0, #5; str r0, [r4]; pop {r4, pc}",
     "int func_00124F00(int *); void F(int *p) { p[0] = func_00124F00(p) ? 5 : 0; }", "int func_00124F00(int *); void F(int *p) { p[0] = func_00124F00(p) ? 6 : 0; }", "at the end"),
    ("a text of its own, handed on and kept", TEXT_OF_ITS_OWN, "push {r4, lr}; mov r4, r0; adr r1, 1f; mov r2, #5; bl f_110100; add r0, r4, #16; bl f_110200; pop {r4, pc}; 1: .asciz \"text\"; .align 2",
     "void func_00110100(int *, char *, int), func_00110200(int *); void F(int *p) { func_00110100(p, \"text\", 5); func_00110200(p + 4); }",
     "void func_00110100(int *, char *, int), func_00110200(int *); void F(int *p) { func_00110100(p, \"test\", 5); func_00110200(p + 4); }", "argument 2 (r1)"),
    ("a float in a register that the called function does not take", 0x125000, "push {r4, lr}; vldr s1, [r0, #32]; vldr s2, [r0, #36]; vadd.f32 s1, s1, s2; vstr s1, [r0, #40];"
     "add r0, r0, #16; bl f_1109C0; pop {r4, pc}",
     "void func_001109C0(float *); void F(float *p) { p[10] = p[8] + p[9]; func_001109C0(p + 4); }",
     "void func_001109C0(float *); void F(float *p) { p[10] = p[8] + p[9]; func_001109C0(p + 5); }", "argument 1 (r0)"),
]
X, SAYS_TWO, NAMED, MOVED, TWO_STEPS = 0x125C00, 0x125600, 0x125740, 0x1252C0, 0x126A80
OWN_FIRST, BYTE_LATER, HALVES, BEFORE_CALL, TOO_BIG = 0x126D80, 0x126E00, 0x127980, 0x127E80, 0x128340
CASES += [
    ("the quotient of a division, one too much", 0x125200, "push {r4, lr}; mov r4, r0; ldr r0, [r4]; mov r1, #60; bl f_1104E4; str r0, [r4, #4]; pop {r4, pc}",
     "void F(int *p) { p[1] = p[0] / 60; }", "void F(int *p) { p[1] = p[0] / 60 + 1; }", "at the end"),
    ("a number that is a calculated float as well, somewhere else", 0x125240,
     "mov r1, #1; vmov s0, r1; vcvt.f32.s32 s0, s0; vadd.f32 s0, s0, s0; vstr s0, [r0, #8]; mov r1, #0x40000000; str r1, [r0, #12]; bx lr",
     "void F(int *p) { p[2] = p[3] = 0x40000000; }", "void F(int *p) { p[2] = 0x40000000; p[3] = 0x40000001; }", "at the end"),
    ("the bits of a not-a-number that nobody has calculated", 0x125280, "ldr r1, =0x7FC00000; str r1, [r0]; bx lr",
     "void F(int *p) { *p = 0x7FC00000; }", "void F(int *p) { *p = -1; }", "at the end"),
    # (0.19 and 0.83: with 17 to 24 the product is never the same to the last bit in both orders)
    ("a product in another order that goes through memory, whole registers and a copy (right), and 0.01% more", MOVED,
     "push {r4, r5, lr}; sub sp, sp, #12; mov r4, r0; ldr r1, [r0]; and r1, r1, #7; add r1, r1, #17; vmov s0, r1; vcvt.f32.s32 s0, s0; ldr r1, =0x3E428F5C; vmov s1, r1;"
     "ldr r1, =0x3F547AE1; vmov s2, r1; vmul.f32 s0, s0, s1; vmul.f32 s0, s0, s2; mov r5, #0; str r5, [sp]; vstr s0, [sp, #4]; ldm sp, {r1, r2}; stmib r4, {r1, r2};"
     "bic r2, r2, #0x80000000; str r2, [r4, #12]; add r0, r4, #16; add r1, r4, #4; mov r2, #8; bl f_10E3C4; add sp, sp, #12; pop {r4, r5, pc}",
     "void func_0010E3C4(void *, void *, int); void F(float *p) { union { float f; int i; } u; u.f = ((*(int *)p & 7) + 17) * (0.19f * 0.83f); p[1] = 0; p[2] = u.f; u.i &= 0x7FFFFFFF;"
     " p[3] = u.f; func_0010E3C4(p + 4, p + 1, 8); }",
     "void func_0010E3C4(void *, void *, int); void F(float *p) { union { float f; int i; } u; u.f = ((*(int *)p & 7) + 17) * (0.19f * 0.83f); p[1] = 0; p[2] = u.f; u.i &= 0x7FFFFFFF;"
     " p[3] = u.f; func_0010E3C4(p + 4, p + 1, 8); p[5] *= 1.0001f; }", "at the end"),
    ("a byte of its own at an odd place that a called function reads", 0x125340,
     "push {r4, lr}; sub sp, sp, #8; mov r4, r0; mov r1, #5; strb r1, [sp, #1]; add r0, sp, #1; bl f_110180; str r0, [r4, #4]; add sp, sp, #8; pop {r4, pc}",
     "int func_00110180(char *); void F(int *p) { char v = 5; p[1] = func_00110180(&v); }", "int func_00110180(char *); void F(int *p) { char v = 6; p[1] = func_00110180(&v); }", "(a local)"),
    ("one that a called function writes", 0x1253C0,
     "push {r4, lr}; sub sp, sp, #8; mov r4, r0; mov r1, #0; str r1, [sp]; add r1, sp, #3; bl f_110A00; ldrb r1, [sp, #3]; str r1, [r4, #4]; add sp, sp, #8; pop {r4, pc}",
     "void func_00110A00(int *, char *); void F(int *p) { char v = 0; func_00110A00(p, &v); p[1] = v; }",
     "void func_00110A00(int *, char *); void F(int *p) { char v = 0; func_00110A00(p, &v); p[1] = v + 1; }", "at the end"),
    ("the second word of eight bytes stored at once, which only a called function has seen", 0x125440,
     "push {r4, lr}; mov r4, r0; mov r1, #7; mov r2, #9; vmov d0, r1, r2; vstr d0, [r0]; bl f_110A40; mov r1, #0; mov r2, #0; vmov d0, r1, r2;"
     "vstr d0, [r4]; pop {r4, pc}",
     "void func_00110A40(int *); void F(int *p) { p[0] = 7; p[1] = 9; func_00110A40(p); *(long long *)p = 0; }",
     "void func_00110A40(int *); void F(int *p) { func_00110A40(p); *(long long *)p = 0; }", "reads"),
    ("the address of the called function as an argument", 0x1254C0, "push {r4, lr}; ldr r1, =0x110100; mov r2, #0; bl f_110100; pop {r4, pc}",
     "void func_00110100(int *, int, int); void F(int *p) { func_00110100(p, 0x110100, 0); }", "void func_00110100(int *, int, int); void F(int *p) { func_00110100(p, 0, 0); }", "argument 2 (r1)"),
    ("two answers made yes and no, for one who keeps them when they are not 0", 0x125500, "ldr r0, [r0]; cmp r0, #0; movne r0, #2; bx lr",
     "int F(int *p) { return *p ? 2 : 0; }", "_Bool F(int *p) { return *p; }", "result r0"),
    ("who keeps it then", 0x125540, "push {r4, lr}; mov r4, r0; bl f_125500; cmp r0, #0; beq 1f; str r0, [r4, #4]; 1: pop {r4, pc}",
     "int func_00125500(int *); void F(int *p) { int n = func_00125500(p); if (n) p[1] = n; }", "int func_00125500(int *); void F(int *p) { int n = func_00125500(p); if (n) p[1] = n + 1; }", "at the end"),
    ("a float result, lost, for one who mostly takes it", 0x125580, "vadd.f32 s0, s0, s0; bx lr", "float F(float x) { return x + x; }", "void F(float x) { }", "ours has no result"),
    ("who mostly takes it", 0x1255C0, "push {r4, lr}; mov r4, r0; vldr s0, [r0]; bl f_125580; ldr r1, [r4, #8]; cmp r1, #1; vldreq s0, [r4]; vstr s0, [r4, #4]; pop {r4, pc}",
     "float func_00125580(float); void F(float *p) { float x = func_00125580(p[0]); p[1] = ((int *)p)[2] == 1 ? p[0] : x; }",
     "float func_00125580(float); void F(float *p) { float x = func_00125580(p[0]); p[1] = ((int *)p)[2] == 1 ? x : p[0]; }", "at the end"),
    ("a yes that is 2 (right: who asks only tests it), the wrong way round", SAYS_TWO, "ldr r0, [r0]; cmp r0, #0; movne r0, #2; bx lr",
     "_Bool F(int *p) { return *p; }", "_Bool F(int *p) { return !*p; }", "result r0"),
    ("who asks", 0x125640, "push {r4, lr}; mov r4, r0; bl f_125600; cmp r0, #0; movne r1, #1; moveq r1, #2; str r1, [r4, #4]; pop {r4, pc}",
     "_Bool func_00125600(int *); void F(int *p) { p[1] = func_00125600(p) ? 1 : 2; }", "_Bool func_00125600(int *); void F(int *p) { p[1] = func_00125600(p) ? 1 : 3; }", "at the end"),
    ("256 made a byte, for one who takes the second byte", 0x125680, "ldr r0, [r0]; cmp r0, #0; movne r0, #256; bx lr",
     "int F(int *p) { return *p ? 256 : 0; }", "unsigned char F(int *p) { return 0; }", "result r0"),
    ("who takes it", 0x1256C0, "push {r4, lr}; mov r4, r0; bl f_125680; uxtb r1, r0, ror #8; str r1, [r4, #4]; pop {r4, pc}",
     "int func_00125680(int *); void F(int *p) { p[1] = func_00125680(p) >> 8 & 255; }", "int func_00125680(int *); void F(int *p) { p[1] = func_00125680(p) >> 8 & 254; }", "at the end"),
    ("two answers made yes and no, where all who are known only ask but a table names the function", NAMED, "ldr r0, [r0]; cmp r0, #0; movne r0, #2; bx lr",
     "int F(int *p) { return *p ? 2 : 0; }", "_Bool F(int *p) { return *p; }", "result r0"),
    ("who asks, and the table", 0x125780, "push {r4, lr}; mov r4, r0; bl f_125740; cmp r0, #0; movne r1, #1; moveq r1, #2; str r1, [r4, #4]; pop {r4, pc}; .word 0x125740",
     "int func_00125740(int *); void F(int *p) { p[1] = func_00125740(p) ? 1 : 2; }", "int func_00125740(int *); void F(int *p) { p[1] = func_00125740(p) ? 1 : 3; }", "at the end"),
    ("a result of two words made one", 0x1257C0, "ldr r1, [r0]; mov r0, #7; bx lr", "long long F(int *p) { return (long long)*p << 32 | 7; }", "int F(int *p) { return 7; }", "ours gives one word"),
    ("who keeps both", 0x125800, "push {r4, lr}; mov r4, r0; bl f_1257C0; stmib r4, {r0, r1}; pop {r4, pc}",
     "long long func_001257C0(int *); void F(int *p) { long long n = func_001257C0(p); p[1] = n; p[2] = n >> 32; }",
     "int func_001257C0(int *); void F(int *p) { p[1] = p[2] = func_001257C0(p); }", "at the end"),
    ("a double given back", 0x125840, "vldr s0, [r0]; vcvt.f64.f32 d0, s0; bx lr", "double F(float *p) { return *p; }", "double F(float *p) { return -*p; }", "result s1"),
    ("who keeps it, all of it", 0x125880, "push {r4, lr}; mov r4, r0; bl f_125840; vstr d0, [r4, #8]; pop {r4, pc}",
     "double func_00125840(float *); void F(double *p) { p[1] = func_00125840((float *)p); }", "double func_00125840(float *); void F(double *p) { p[1] = -func_00125840((float *)p); }", "at the end"),
    ("a 7 behind the last call, about which the code asks whether it is 0", 0x1258C0, "push {r4, lr}; bl f_110180; mov r0, #7; cmp r0, #0; popne {r4, pc}; pop {r4, pc}",
     "int func_00110180(char *); int F(char *p) { func_00110180(p); return 7; }", "int func_00110180(char *); void F(char *p) { func_00110180(p); }", "ours has no result"),
    ("who keeps that", 0x125900, "push {r4, lr}; mov r4, r0; bl f_1258C0; str r0, [r4, #4]; pop {r4, pc}",
     "int func_001258C0(char *); void F(int *p) { p[1] = func_001258C0((char *)p); }", "int func_001258C0(char *); void F(int *p) { p[1] = func_001258C0((char *)p) + 1; }", "at the end"),
    ("the second byte of a result that is only handed on, written over", 0x125940, "push {r4, lr}; bl f_110980; pop {r4, pc}",
     "int func_00110980(int); int F(int p) { return func_00110980(p); }",
     "int func_00110980(int); void F(int p) { func_00110980(p); __asm__ volatile(\"movb $1, %%ah\" : : : \"eax\"); }", "ours has no result"),
    ("who keeps all of it", 0x125980, "push {r4, lr}; mov r4, r0; bl f_125940; str r0, [r4, #4]; pop {r4, pc}",
     "int func_00125940(int *); void F(int *p) { p[1] = func_00125940(p); }", "int func_00125940(int *); void F(int *p) { p[1] = func_00125940(p) + 1; }", "at the end"),
    ("the wrong number kept, before both go where nothing is (right: the other way round, as a compiler may have it)", 0x1259C0,
     "ldr r1, [r0]; cmp r1, #0; bxeq lr; mov r1, #7; str r1, [r0]; mov r2, #0x30000000; ldr r3, [r2]; bx lr",
     "void F(int *p) { if (*p) { *(volatile int *)0x30000000; *p = 7; } }", "void F(int *p) { if (*p) { *p = 8; *(volatile int *)0x30000000; } }", "game 00000007 ours 00000008"),
    ("a number that is not 0, for which the text asks for 1, beside a function with a real yes or no", 0x125A00,
     "ldrb r1, [r0]; cmp r1, #0; movne r2, #5; moveq r2, #2; str r2, [r0, #4]; bx lr",
     "int other(_Bool *p) { return *p; } void F(unsigned char *p) { *(int *)(p + 4) = *p ? 5 : 2; }",
     "int other(_Bool *p) { return *p; } void F(unsigned char *p) { *(int *)(p + 4) = *p == 1 ? 5 : 2; }", "at the end"),
    ("a whole word that the text takes for a byte", 0x125A40, "str r1, [r0]; bx lr", "void F(int *p, int v) { *p = v; }", "void F(int *p, unsigned char v) { *p = v; }", "at the end"),
    ("who gives it 256", 0x125A80, "push {r4, lr}; mov r1, #256; bl f_125A40; pop {r4, pc}",
     "void func_00125A40(int *, int); void F(int *p) { func_00125A40(p, 256); }", "void func_00125A40(int *, unsigned char); void F(int *p) { func_00125A40(p, 0); }", "argument 2 (r1)"),
    ("the same where only the memory says that it is more than a byte", 0x125AC0, "str r1, [r0]; bx lr", "void F(int *p, int v) { *p = v; }", "void F(int *p, unsigned char v) { p[0] = v; }", ""),
    ("who gives it that", 0x125B00, "push {r4, lr}; ldr r1, [r0, #4]; bl f_125AC0; pop {r4, pc}",
     "void func_00125AC0(int *, int); void F(int *p) { func_00125AC0(p, p[1]); }", "void func_00125AC0(int *, unsigned char); void F(int *p) { func_00125AC0(p, p[1]); }", "argument 2 (r1)"),
    ("a byte with a sign that comes from two functions further down", X, "str r1, [r0]; bx lr", "void F(int *p, signed char v) { *p = v; }", "void F(int *p, unsigned char v) { *p = v; }", "at the end"),
    ("who gives it that", 0x125C40, "push {r4, lr}; mov r4, r0; bl f_110B00; mov r1, r0; mov r0, r4; bl f_125C00; pop {r4, pc}",
     "int func_00110B00(char *); void func_00125C00(int *, signed char); void F(int *p) { func_00125C00(p, func_00110B00((char *)p)); }",
     "int func_00110B00(char *); void func_00125C00(int *, unsigned char); void F(int *p) { func_00125C00(p, func_00110B00((char *)p) + 1); }", "argument 2 (r1)"),
    ("the second number of a result, handed on as it is by the next call", 0x120A80, "push {r4, lr}; mov r4, r0; bl f_110B40; mov r0, r4; bl f_110B80; pop {r4, pc}",
     "float func_00110B40(float *); void func_00110B80(float *, float, float); float *albw_s012_get(void); void F(float *p) { float x = func_00110B40(p); func_00110B80(p, x, albw_s012_get()[1]); }",
     "float func_00110B40(float *); void func_00110B80(float *, float, float); void F(float *p) { func_00110B80(p, func_00110B40(p), 0); }", "argument 3 (s1)"),
    ("what is left in a register for a structure of which only half is set (right), and the wrong object", 0x120AC0,
     "push {r4, lr}; mov r4, r0; bl f_110200; add r0, r4, #16; bl f_110BC0; pop {r4, pc}",
     "void func_00110200(int *), func_00110BC0(int *, int); void F(int *p) { func_00110200(p); func_00110BC0(p + 4, 0); }",
     "void func_00110200(int *), func_00110BC0(int *, int); void F(int *p) { func_00110200(p); func_00110BC0(p + 5, 0); }", "argument 1 (r0)"),
    ("a parameter that nobody knows of, handed on as it came", 0x120D80, "push {r4, lr}; add r0, r0, #4; bl f_110240; pop {r4, pc}",
     "void func_00110240(int, unsigned); void F(int p, unsigned v) { func_00110240(p + 4, v); }", "void func_00110240(int, unsigned); void F(int p) { func_00110240(p + 4, 0); }",
     "(what it has got in r1)"),
    ("one that is kept", 0x120DC0, "str r1, [r0, #8]; bx lr", "void F(int *p, int v) { p[2] = v; }", "void F(int *p) { p[2] = 0; }", "what it has got in r1)"),
    ("a number that is 1 or 0 for all who call (right: the text asks for 1), turned round", 0x121080, "cmp r1, #0; movne r1, #5; str r1, [r0]; bx lr",
     "void F(int *p, int v) { *p = v == 1 ? 5 : 0; }", "void F(int *p, int v) { *p = v == 1 ? 0 : 5; }", "at the end"),
    ("who gives it that, through one that hands it on", 0x1210C0, "b f_121080", "void func_00121080(int *, int); void F(int *p, int v) { func_00121080(p, v); }",
     "void func_00121080(int *, int); void F(int *p, int v) { func_00121080(p + 1, v); }", "argument 1 (r0)"),
    ("who gives it that one", 0x1212C0, "push {r4, lr}; ldr r1, [r0, #4]; cmp r1, #3; movgt r1, #1; movle r1, #0; bl f_1210C0; pop {r4, pc}",
     "void func_001210C0(int *, int); void F(int *p) { func_001210C0(p, p[1] > 3); }", "void func_001210C0(int *, int); void F(int *p) { func_001210C0(p, p[1] > 4); }", "argument 2 (r1)"),
    ("what a called function gives back, in the register that had a calculated float", 0x125C80,
     "push {r4, lr}; mov r4, r0; vldr s0, [r0]; vadd.f32 s0, s0, s0; vmov r0, s0; bl f_110980; str r0, [r4, #4]; pop {r4, pc}",
     "int func_00110980(int); void F(float *p) { union { float f; int i; } u; u.f = p[0] + p[0]; ((int *)p)[1] = func_00110980(u.i); }",
     "int func_00110980(int); void F(float *p) { union { float f; int i; } u; u.f = p[0] + p[0]; ((int *)p)[1] = func_00110980(u.i) + 1; }", "at the end"),
    ("a number written over a calculated float", 0x125CC0,
     "mov r1, #1; vmov s0, r1; vcvt.f32.s32 s0, s0; vadd.f32 s0, s0, s0; vstr s0, [r0, #8]; ldr r2, [r0, #8]; mov r2, #0x40000000; str r2, [r0, #8]; bx lr",
     "void F(int *p) { *(volatile float *)(p + 2) = 2.0f; p[2] = 0x40000000; }", "void F(int *p) { *(volatile float *)(p + 2) = 2.0f; p[2] = 0x40000001; }", "at the end"),
]
CASES += [
    ("a constant of the code in the register that had a calculated float", 0x126200,
     "mov r1, #0x3f800000; vmov s0, r1; vadd.f32 s0, s0, s0; vmov r1, s0; ldr r1, =0x40000123; str r1, [r0]; bx lr",
     "void F(int *p) { *p = 0x40000123; }", "void F(int *p) { *p = 0x40000124; }", "at the end"),
    ("the same in a float register", 0x126240, "mov r1, #0x3f800000; vmov s0, r1; vadd.f32 s0, s0, s0; vldr s0, 1f; vstr s0, [r0]; bx lr; 1: .word 0x40000123",
     "void F(int *p) { *p = 0x40000123; }", "void F(int *p) { *p = 0x40000124; }", "at the end"),
    ("one half of a double that looks like a not-a-number", 0x126280, "ldr r1, =0x7FC00000; mov r2, #0x40000000; vmov d0, r1, r2; vstr d0, [r0]; bx lr",
     "void F(long long *p) { *p = 0x400000007FC00000; }", "void F(long long *p) { *p = 0x40000000FFFFFFFF; }", "at the end"),
    ("the bits of a not-a-number that have been in a float register", 0x1262C0, "ldr r1, =0x7FC00000; vmov s2, r1; vstr s2, [r0]; bx lr",
     "void F(int *p) { *p = 0x7FC00000; }", "void F(int *p) { *p = -1; }", "at the end"),
    ("such bits as a result", 0x126300, "ldr r0, =0x7FC00000; vmov s0, r0; bx lr", "float F(int *p) { return __builtin_nanf(\"\"); }", "float F(int *p) { return __builtin_nanf(\"1\"); }",
     "result s0"),
    ("who keeps them", 0x126A40, "push {r4, lr}; mov r4, r0; bl f_126300; vstr s0, [r4, #4]; pop {r4, pc}",
     "float func_00126300(int *); void F(float *p) { p[1] = func_00126300((int *)p); }", "float func_00126300(int *); void F(float *p) { p[2] = func_00126300((int *)p); }", "at the end"),
    ("a constant that looks like what the checker puts into a register which nobody has set", 0x126340, "ldr r1, =0x0BAD1234; str r1, [r0]; mov r1, #0x0B000000; str r1, [r0, #4]; bx lr",
     "void F(int *p) { p[0] = 0x0BAD1234; p[1] = 0x0B000000; }", "void F(int *p) { p[0] = 0x0BAD1234; p[1] = 0; }", "at the end"),
    ("such a constant as an argument", 0x126380, "push {r4, lr}; ldr r1, =0x0BAD2042; mov r2, #0; bl f_110100; pop {r4, pc}",
     "void func_00110100(int *, int, int); void F(int *p) { func_00110100(p, 0x0BAD2042, 0); }", "void func_00110100(int *, int, int); void F(int *p) { func_00110100(p, 0, 0); }",
     "argument 2 (r1): game 0BAD2042 ours 00000000"),
    ("two locals for one thing that a called function writes in one go and reads in part", 0x1263C0,
     "push {r4, lr}; sub sp, sp, #8; mov r4, r0; mov r2, #0; str r2, [sp]; mov r0, sp; add r1, sp, #1; bl f_110C00; str r0, [r4]; add sp, sp, #8; pop {r4, pc}",
     "int func_00110C00(unsigned short *, unsigned char *); void F(int *p) { union { unsigned short s; unsigned char c[4]; } u = {0}; p[0] = func_00110C00(&u.s, u.c + 1); }",
     "int func_00110C00(unsigned short *, unsigned char *); void F(int *p) { unsigned short x = 0; unsigned char y[4] = {0}; p[0] = func_00110C00(&x, y); }", "not together in ours"),
    ("a whole word kept by one that stops half-way, which the text takes for a byte", 0x126400, "str r1, [r0]; mov r2, #0x30000000; ldr r3, [r2]; bx lr",
     "void F(int *p, int v) { *p = v; *(volatile int *)0x30000000; }", "void F(int *p, unsigned char v) { *p = v; *(volatile int *)0x30000000; }", "goes astray"),
    ("who gives it 256", 0x126440, "push {r4, lr}; mov r1, #256; bl f_126400; pop {r4, pc}",
     "void func_00126400(int *, int); void F(int *p) { func_00126400(p, 256); }", "void func_00126400(int *, unsigned char); void F(int *p) { func_00126400(p, 0); }", "argument 2 (r1)"),
    ("one that calls through a pointer after that", 0x126480, "push {r4, lr}; str r1, [r0]; ldr r2, [r0, #8]; mov r1, #0; blx r2; pop {r4, pc}",
     "typedef void code(int *, int); void F(int *p, int v) { *p = v; ((code *)p[2])(p, 0); }", "typedef void code(int *, int); void F(int *p, unsigned char v) { *p = v; ((code *)p[2])(p, 0); }", "at the end"),
    ("who gives it 256, too", 0x1264C0, "push {r4, lr}; mov r1, #256; bl f_126480; pop {r4, pc}",
     "void func_00126480(int *, int); void F(int *p) { func_00126480(p, 256); }", "void func_00126480(int *, unsigned char); void F(int *p) { func_00126480(p, 0); }", "argument 2 (r1)"),
    ("two answers made yes and no, for one who keeps them by way of the stack", 0x126500, "ldr r0, [r0]; cmp r0, #0; movne r0, #2; bx lr",
     "int F(int *p) { return *p ? 2 : 0; }", "_Bool F(int *p) { return *p; }", "result r0"),
    ("who keeps it that way", 0x126540, "push {r4, lr}; mov r4, r0; bl f_126500; cmp r0, #0; beq 1f; push {r0, r1}; pop {r2, r3}; str r2, [r4, #4]; 1: pop {r4, pc}",
     "int func_00126500(int *); void F(int *p) { int n = func_00126500(p); if (n) p[1] = n; }", "int func_00126500(int *); void F(int *p) { int n = func_00126500(p); if (n) p[1] = n + 1; }", "at the end"),
    ("256 made a byte, for one who fills the lowest byte", 0x126580, "ldr r0, [r0]; cmp r0, #0; movne r0, #256; bx lr",
     "int F(int *p) { return *p ? 256 : 0; }", "unsigned char F(int *p) { return 0; }", "result r0"),
    ("who fills it", 0x1265C0, "push {r4, lr}; mov r4, r0; bl f_126580; orr r1, r0, #255; str r1, [r4, #4]; pop {r4, pc}",
     "int func_00126580(int *); void F(int *p) { p[1] = func_00126580(p) | 255; }", "int func_00126580(int *); void F(int *p) { p[1] = func_00126580(p) | 254; }", "at the end"),
    ("65536 made a byte, for one who clears the lower half", 0x126600, "ldr r0, [r0]; cmp r0, #0; movne r0, #0x10000; bx lr",
     "int F(int *p) { return *p ? 65536 : 0; }", "unsigned char F(int *p) { return 0; }", "result r0"),
    ("who clears it", 0x126640, "push {r4, lr}; mov r4, r0; bl f_126600; lsr r1, r0, #16; lsl r1, r1, #16; str r1, [r4, #4]; pop {r4, pc}",
     "int func_00126600(int *); void F(int *p) { p[1] = func_00126600(p) & 0xFFFF0000; }", "int func_00126600(int *); void F(int *p) { p[1] = func_00126600(p) & 0xFFFE0000; }", "at the end"),
    ("two answers made yes and no, for one who turns their bytes round when they are not 0", 0x126680, "ldr r0, [r0]; cmp r0, #0; movne r0, #2; bx lr",
     "int F(int *p) { return *p ? 2 : 0; }", "_Bool F(int *p) { return *p; }", "result r0"),
    ("who turns them round", 0x1266C0, "push {r4, lr}; mov r4, r0; bl f_126680; cmp r0, #0; beq 1f; rev r1, r0; str r1, [r4, #4]; 1: pop {r4, pc}",
     "int func_00126680(int *); void F(int *p) { int n = func_00126680(p); if (n) p[1] = __builtin_bswap32(n); }",
     "int func_00126680(int *); void F(int *p) { int n = func_00126680(p); if (n) p[1] = __builtin_bswap32(n) + 1; }", "at the end"),
    ("a float result, lost, for one who takes two registers at once", 0x126700, "vadd.f32 s0, s0, s0; bx lr", "float F(float x) { return x + x; }", "void F(float x) { }", "ours has no result"),
    ("who takes them", 0x126740, "push {r4, lr}; mov r4, r0; vldr s0, [r0]; bl f_126700; vmov r0, r1, s0, s1; str r0, [r4, #4]; pop {r4, pc}",
     "float func_00126700(float); void F(float *p) { p[1] = func_00126700(p[0]); }", "float func_00126700(float); void F(float *p) { p[1] = func_00126700(p[0]) * 1.01f; }", "at the end"),
    ("the second word of a result that one of three callers takes", 0x126780, "ldr r1, [r0]; mov r0, #7; bx lr", "long long F(int *p) { return (long long)*p << 32 | 7; }", "int F(int *p) { return 7; }",
     "ours gives one word"),
    ("who takes both", 0x1267C0, "push {r4, lr}; mov r4, r0; bl f_126780; stmib r4, {r0, r1}; pop {r4, pc}",
     "long long func_00126780(int *); void F(int *p) { long long n = func_00126780(p); p[1] = n; p[2] = n >> 32; }",
     "int func_00126780(int *); void F(int *p) { p[1] = p[2] = func_00126780(p); }", "at the end"),
    ("two who take one of them", 0x126800, "push {r4, lr}; mov r4, r0; bl f_126780; str r0, [r4, #4]; mov r0, r4; bl f_126780; str r0, [r4, #8]; pop {r4, pc}",
     "long long func_00126780(int *); void F(int *p) { p[1] = func_00126780(p); p[2] = func_00126780(p); }", "int func_00126780(int *); void F(int *p) { p[1] = func_00126780(p); p[2] = func_00126780(p) + 1; }",
     "at the end"),
    ("a whole number for which the text gives a float", 0x126840, "mov r0, #7; bx lr", "int F(int *p) { return 7; }", "float F(int *p) { return 1.0f; }", "ours gives a float"),
    ("who keeps the number", 0x126880, "push {r4, lr}; mov r4, r0; bl f_126840; str r0, [r4, #4]; pop {r4, pc}",
     "int func_00126840(int *); void F(int *p) { p[1] = func_00126840(p); }", "int func_00126840(int *); void F(int *p) { p[1] = func_00126840(p) + 1; }", "at the end"),
    ("a 7 behind the last call of one that comes back another way", 0x1268C0, "push {r4, lr}; bl f_110180; mov r0, #7; pop {r4, lr}; mov pc, lr",
     "int func_00110180(char *); int F(char *p) { func_00110180(p); return 7; }", "int func_00110180(char *); void F(char *p) { func_00110180(p); }", "ours has no result"),
    ("who keeps that one", 0x126900, "push {r4, lr}; mov r4, r0; bl f_1268C0; str r0, [r4, #4]; pop {r4, pc}",
     "int func_001268C0(char *); void F(int *p) { p[1] = func_001268C0((char *)p); }", "int func_001268C0(char *); void F(int *p) { p[1] = func_001268C0((char *)p) + 1; }", "at the end"),
    ("a number that only seems to be 1 or 0 for all who call", 0x126940, "str r1, [r0]; bx lr", "void F(int *p, int v) { *p = v; }", "void F(int *p, int v) { *p = v == 1; }", "at the end"),
    ("who makes it 1 or 0, but not always", 0x126980, "push {r4, lr}; cmp r2, #0; bne 1f; cmp r1, #0; movne r1, #1; 1: bl f_126940; pop {r4, pc}",
     "void func_00126940(int *, int); void F(int *p, int v, int as_it_is) { func_00126940(p, as_it_is ? v : v != 0); }",
     "void func_00126940(int *, int); void F(int *p, int v, int as_it_is) { func_00126940(p, v != 0); }", "argument 2 (r1)"),
    ("the wrong number kept, before ours goes to many places where nothing is", 0x1269C0, "ldr r1, [r0]; cmp r1, #0; bxeq lr; mov r1, #7; str r1, [r0]; mov r2, #0x30000000; ldr r3, [r2]; bx lr",
     "void F(int *p) { if (*p) { *p = 7; *(volatile int *)0x30000000; } }",
     "void F(int *p) { if (*p) { *p = 8; for (int i = 0; i < 40; i++) *(volatile int *)(0x30000000 + 0x1000 * i); } }", "game 00000007 ours 00000008"),
    ("the wrong number kept, before ours goes there and round for ever", 0x126A00, "ldr r1, [r0]; cmp r1, #0; bxeq lr; mov r1, #7; str r1, [r0]; mov r2, #0x30000000; ldr r3, [r2]; bx lr",
     "void F(int *p) { if (*p) { *p = 7; *(volatile int *)0x30000000; } }", "void F(int *p) { if (*p) { *p = 8; *(volatile int *)0x30000000; for (;;) *(volatile int *)(p + 1); } }", "game 00000007 ours 00000008"),
    ("a place written twice, where ours has only got to the first (right), and to another number", TWO_STEPS,
     "mov r1, #5; str r1, [r0, #4]; mov r1, #0; str r1, [r0, #4]; mov r2, #0x30000000; ldr r3, [r2]; bx lr",
     "void F(volatile int *p) { p[1] = 5; for (int i = 0; i < 40; i++) *(volatile int *)(0x30000000 + 0x1000 * i); p[1] = 0; }",
     "void F(volatile int *p) { p[1] = 6; for (int i = 0; i < 40; i++) *(volatile int *)(0x30000000 + 0x1000 * i); p[1] = 0; }", "game 00000000 ours 00000006"),
    ("a not-a-number that a called function gives, and ours calculates as well (right)", 0x126AC0, "push {r4, lr}; mov r4, r0; bl f_110C40; vstr s1, [r4, #4]; pop {r4, pc}",
     "float func_00110C40(float *); void F(float *p) { func_00110C40(p); float x = p[0] - p[0]; p[1] = x / x; }",
     "float func_00110C40(float *); void F(float *p) { func_00110C40(p); float x = p[0] - p[0]; p[2] = x / x; }", "at the end"),
    ("a calculated float that a called function leaves alone (right: in another order), and 0.01% more", 0x126B40,
     "push {r4, lr}; mov r4, r0; ldr r1, [r0]; and r1, r1, #7; add r1, r1, #17; vmov s0, r1; vcvt.f32.s32 s0, s0; ldr r1, =0x3E428F5C; vmov s1, r1; ldr r1, =0x3F547AE1;"
     "vmov s2, r1; vmul.f32 s0, s0, s1; vmul.f32 s5, s0, s2; bl f_110200; vstr s5, [r4, #4]; pop {r4, pc}",
     "void func_00110200(int *); void F(float *p) { float x = ((*(int *)p & 7) + 17) * (0.19f * 0.83f); func_00110200((int *)p); p[1] = x; }",
     "void func_00110200(int *); void F(float *p) { float x = ((*(int *)p & 7) + 17) * (0.19f * 0.83f); func_00110200((int *)p); p[1] = x * 1.0001f; }", "at the end"),
    ("a float that a called function has not given, handed on", 0x126B00, "push {r4, lr}; mov r4, r0; bl f_110C80; mov r0, r4; bl f_110CC0; pop {r4, pc}",
     "float func_00110C80(float *); void func_00110CC0(float *, float); void F(float *p) { func_00110CC0(p, func_00110C80(p)); }",
     "float func_00110C80(float *); void func_00110CC0(float *, float); void F(float *p) { func_00110C80(p); func_00110CC0(p, 0); }", "argument 2 (s0)"),
    # a byte with a sign and one without: the one makes the called function crash, the other makes it run for too long
    ("a call that is stopped half-way, with ours for a reason", 0x126C00, "push {r4, lr}; ldrsb r1, [r0]; bl f_110D00; pop {r4, pc}",
     "void func_00110D00(int *, unsigned); void F(signed char *p) { func_00110D00((int *)p, *p); }",
     "void func_00110D00(int *, unsigned); void F(unsigned char *p) { func_00110D00((int *)p, *p); }", "argument 2 (r1)"),
    ("a call that is stopped half-way, in the game for a reason", 0x126C40, "push {r4, lr}; ldrb r1, [r0]; bl f_110D00; pop {r4, pc}",
     "void func_00110D00(int *, unsigned); void F(unsigned char *p) { func_00110D00((int *)p, *p); }",
     "void func_00110D00(int *, unsigned); void F(signed char *p) { func_00110D00((int *)p, *p); }", "argument 2 (r1)"),
    ("a call that crashes in the game, and comes to its end with ours", 0x126C80, "push {r4, lr}; ldrb r1, [r0]; bl f_110D40; pop {r4, pc}",
     "void func_00110D40(int *, unsigned); void F(unsigned char *p) { func_00110D40((int *)p, *p); }",
     "void func_00110D40(int *, unsigned); void F(signed char *p) { func_00110D40((int *)p, *p); }", "argument 2 (r1)"),
    # (0.0 in r0 before the call, 0 behind it: the first one is a calculated float, the second one is not)
    ("a whole number that a called function gives where a calculated float was", 0x126CC0,
     "push {r4, lr}; mov r4, r0; vldr s0, [r0]; vsub.f32 s0, s0, s0; vmov r0, s0; bl f_110D80; str r0, [r4, #4]; pop {r4, pc}",
     "int func_00110D80(void); void F(int *p) { p[1] = func_00110D80(); }", "int func_00110D80(void); void F(int *p) { p[1] = func_00110D80() + 1; }", "at the end"),
    ("a not-a-number in a register that a called function leaves alone", 0x126D00, "push {r4, lr}; mov r4, r0; ldr r1, =0x7FC00000; vmov s2, r1; bl f_110200; vstr s2, [r4, #8]; pop {r4, pc}",
     "void func_00110200(int *); void F(int *p) { func_00110200(p); p[2] = 0x7FC00000; }", "void func_00110200(int *); void F(int *p) { func_00110200(p); p[2] = 0x3F800000; }", "at the end"),
    ("one local that the text has split in two, written eight bytes at once", 0x126D40,
     "push {r4, lr}; sub sp, sp, #8; mov r4, r0; mov r0, sp; add r1, sp, #4; bl f_110DC0; str r0, [r4]; add sp, sp, #8; pop {r4, pc}",
     "int func_00110DC0(long long *, int *); void F(int *p) { long long x; *p = func_00110DC0(&x, (int *)&x + 1); }",
     "int func_00110DC0(long long *, int *); void F(int *p) { long long x; int y; *p = func_00110DC0(&x, &y); }", "not together in ours"),
    ("a byte written twice, before a called function writes the next one", OWN_FIRST,
     "push {r4, lr}; mov r1, #5; strb r1, [r0]; bl f_110E00; mov r2, #0x30000000; ldr r3, [r2]; pop {r4, pc}",
     "void func_00110E00(volatile char *); void F(volatile char *p) { p[0] = 5; func_00110E00(p); *(volatile int *)0x30000000; }",
     "void func_00110E00(volatile char *); void F(volatile char *p) { p[0] = 5; p[0] = 6; func_00110E00(p); *(volatile int *)0x30000000; }", "kept before"),
    ("a byte, and the next one after a not-a-number is compared", 0x126DC0,
     "mov r1, #5; strb r1, [r0]; ldr r2, =0x7FC00000; vmov s0, r2; vcmp.f32 s0, s0; vmrs APSR_nzcv, fpscr; mov r1, #7; strb r1, [r0, #1]; bx lr",
     "void F(volatile char *p) { p[0] = 5; p[1] = 7; }", "void F(volatile char *p) { p[0] = 6; p[1] = 7; }", "at the end"),
    ("the same in a run that ends at a place that is none", BYTE_LATER, "mov r1, #5; strb r1, [r0]; ldr r2, =0x7FC00000; vmov s0, r2; vcmp.f32 s0, s0; vmrs APSR_nzcv, fpscr; mov r1, #7;"
     "strb r1, [r0, #1]; mov r2, #0x30000000; ldr r3, [r2]; bx lr", "void F(volatile char *p) { p[0] = 5; p[1] = 7; *(volatile int *)0x30000000; }",
     "void F(volatile char *p) { p[0] = 6; p[1] = 7; *(volatile int *)0x30000000; }", "kept before"),
    # what a call gives back besides its first number: with ours, in r1, and in s2 alone
    ("another second number for a call whose first result does not depend on it", 0x127500,
     "push {r4, lr}; mov r4, r0; vldr s0, [r0]; mov r1, #0x3F800000; vmov s1, r1; bl f_110E40; vstr s1, [r4, #4]; pop {r4, pc}",
     "float func_00110E40(float, float); float *albw_s012_get(void); void F(float *p) { func_00110E40(p[0], 1.0f); p[1] = albw_s012_get()[1]; }",
     "float func_00110E40(float, float); float *albw_s012_get(void); void F(float *p) { func_00110E40(p[0], 2.0f); p[1] = albw_s012_get()[1]; }", "argument 2 (s1)"),
    ("a byte with a sign (right: without one) for a function that keeps the byte: a jump, behind which other code stands", 0x127780,
     "ldrsb r1, [r0, #4]; b f_110E80; str r1, [r0]; bx lr", "void func_00110E80(int *, unsigned); void F(int *p) { func_00110E80(p, *(unsigned char *)(p + 1)); }",
     "void func_00110E80(int *, unsigned); void F(int *p) { func_00110E80(p, *(unsigned char *)(p + 1) + 1); }", "argument 2 (r1)"),
    ("the same with a call, behind which nobody asks for r1", 0x1277C0, "push {r4, lr}; ldrsb r1, [r0, #4]; bl f_110E80; pop {r4, pc}",
     "void func_00110E80(int *, unsigned); void F(int *p) { func_00110E80(p, *(unsigned char *)(p + 1)); }",
     "void func_00110E80(int *, unsigned); void F(int *p) { func_00110E80(p, *(unsigned char *)(p + 1) + 1); }", "argument 2 (r1)"),
    ("another second number, which the caller takes only after the next call", 0x127800,
     "push {r4, lr}; mov r4, r0; vldr s0, [r0]; mov r1, #0x3F800000; vmov s1, r1; bl f_110E40; mov r0, r4; bl f_110200; vstr s1, [r4, #4]; pop {r4, pc}",
     "float func_00110E40(float, float); void func_00110200(void *); float *albw_s012_get(void); void F(float *p) { func_00110E40(p[0], 1.0f); float y = albw_s012_get()[1]; func_00110200(p); p[1] = y; }",
     "float func_00110E40(float, float); void func_00110200(void *); float *albw_s012_get(void); void F(float *p) { func_00110E40(p[0], 2.0f); float y = albw_s012_get()[1]; func_00110200(p); p[1] = y; }",
     "argument 2 (s1)"),
    ("three floats, of which a caller takes the last one after the next call", 0x127840, "vldr s2, [r0, #8]; vldr s1, [r0, #4]; vldr s0, [r0]; bx lr",
     "float F(float *p) { float *albw_s012_get(void); float *v = albw_s012_get(); v[1] = p[1]; v[2] = p[2]; return p[0]; }", "float F(float *p) { return p[0]; }", "result s2"),
    ("who takes it then", 0x127880, "push {r4, lr}; mov r4, r0; bl f_127840; mov r0, r4; bl f_110200; vstr s2, [r4, #16]; pop {r4, pc}",
     "float func_00127840(float *), *albw_s012_get(void); void func_00110200(void *); void F(float *p) { func_00127840(p); float z = albw_s012_get()[2]; func_00110200(p); p[4] = z; }",
     "float func_00127840(float *), *albw_s012_get(void); void func_00110200(void *); void F(float *p) { func_00127840(p); float z = albw_s012_get()[1]; func_00110200(p); p[4] = z; }", "at the end"),
    ("one local that the text has split in two, written in one go from the middle of the first on", 0x1278C0,
     "push {r4, lr}; sub sp, sp, #16; mov r4, r0; add r0, sp, #4; add r1, sp, #12; bl f_110EC0; str r0, [r4]; add sp, sp, #16; pop {r4, pc}",
     "int func_00110EC0(int *, int *); void F(int *p) { int x[3]; *p = func_00110EC0(x, x + 2); }",
     "int func_00110EC0(int *, int *); void F(int *p) { int x[3], y = 0; *p = func_00110EC0(x, &y); }", "not together in ours"),
    ("a whole number from a switch, where a calculated float was", 0x127900,
     "push {r4, lr}; mov r4, r0; vldr s0, [r0]; vsub.f32 s0, s0, s0; ldr r1, [r0, #4]; vmov r0, s0; bl f_110F00; str r0, [r4, #8]; pop {r4, pc}",
     "int func_00110F00(int, int); void F(int *p) { p[2] = func_00110F00(0, p[1]); }", "int func_00110F00(int, int); void F(int *p) { int v = func_00110F00(0, p[1]); p[2] = v ? v : 1; }", "at the end"),
    ("a not-a-number in a register that a called function might have written", 0x127940,
     "push {r4, lr}; mov r4, r0; ldr r1, =0x7FC00000; vmov s2, r1; mov r1, r4; bl f_110F40; vstr s2, [r4, #8]; pop {r4, pc}",
     "void func_00110F40(int *, float *); void F(int *p) { func_00110F40(p, (float *)p); p[2] = 0x7FC00000; }",
     "void func_00110F40(int *, float *); void F(int *p) { func_00110F40(p, (float *)p); p[2] = 0x3F800000; }", "at the end"),
    ("a word written twice, and in ours half of each", HALVES, "ldr r1, =0x1111; str r1, [r0]; ldr r1, =0x2222; str r1, [r0]; mov r2, #0x30000000; ldr r3, [r2]; bx lr",
     "void F(volatile int *p) { p[0] = 0x1111; p[0] = 0x2222; for (int i = 0; i < 40; i++) *(volatile int *)(0x30000000 + 0x1000 * i); }",
     "void F(volatile int *p) { p[0] = 0x1122; for (int i = 0; i < 40; i++) *(volatile int *)(0x30000000 + 0x1000 * i); }", "kept before"),
    ("three bytes before a not-a-number is compared, the first of which ours had right for a while", 0x1279C0,
     "mov r1, #0; str r1, [r0]; strb r1, [r0]; mov r1, #7; strb r1, [r0, #1]; mov r1, #9; strb r1, [r0, #2]; ldr r2, =0x7FC00000; vmov s0, r2; vcmp.f32 s0, s0; vmrs APSR_nzcv, fpscr; bx lr",
     "void F(volatile char *p) { *(volatile int *)p = 0; p[1] = 7; p[0] = 0; p[2] = 9; }", "void F(volatile char *p) { *(volatile int *)p = 0; p[1] = 7; p[0] = 1; p[2] = 9; }", "at the end"),
    ("three bytes before a not-a-number is compared, and then one of two, in ours the other one", 0x127D00,
     "mov r1, #0; strb r1, [r0, #4]; strb r1, [r0, #5]; strb r1, [r0, #6]; ldr r2, [r0, #8]; and r2, r2, #1; vmov s0, r2; vcvt.f32.s32 s0, s0; vdiv.f32 s0, s0, s0; vldr s1, [r0, #12];"
     "vcmpe.f32 s0, s1; vmrs APSR_nzcv, fpscr; mov r1, #1; strblo r1, [r0, #5]; strbhs r1, [r0, #6]; bx lr",
     "void F(char *p) { float n = ((int *)p)[2] & 1, x = ((float *)p)[3]; p[4] = p[5] = p[6] = 0; if (n / n >= x) p[6] = 1; else p[5] = 1; }",
     "void F(char *p) { float n = ((int *)p)[2] & 1, x = ((float *)p)[3]; p[4] = p[5] = p[6] = 0; if (n / n >= x) p[6] = 1; else p[5] = 2; }", "at the end"),
    ("a byte that is wrong since before the last call, and then a not-a-number is compared", 0x127E40,
     "push {r4, lr}; mov r4, r0; mov r1, #0; str r1, [r4]; add r0, r4, #8; bl f_110200; add r0, r4, #8; bl f_110200; ldr r2, =0x7FC00000; vmov s0, r2; vcmp.f32 s0, s0;"
     "vmrs APSR_nzcv, fpscr; mov r1, #1; strb r1, [r4, #1]; pop {r4, pc}",
     "void func_00110200(void *); void F(volatile char *p) { *(volatile int *)p = 0; func_00110200((void *)(p + 8)); func_00110200((void *)(p + 8)); p[1] = 1; }",
     "void func_00110200(void *); void F(volatile char *p) { *(volatile int *)p = 0; func_00110200((void *)(p + 8)); p[0] = 2; func_00110200((void *)(p + 8)); p[1] = 1; }", "at the end"),
    ("the same in a run that ends at a place that is none", BEFORE_CALL,
     "push {r4, lr}; mov r4, r0; mov r1, #0; str r1, [r4]; add r0, r4, #8; bl f_110200; add r0, r4, #8; bl f_110200; mov r2, #0x30000000; ldr r3, [r2]; pop {r4, pc}",
     "void func_00110200(void *); void F(volatile char *p) { *(volatile int *)p = 0; func_00110200((void *)(p + 8)); func_00110200((void *)(p + 8)); *(volatile int *)0x30000000; }",
     "void func_00110200(void *); void F(volatile char *p) { *(volatile int *)p = 0; func_00110200((void *)(p + 8)); p[0] = 2; func_00110200((void *)(p + 8)); *(volatile int *)0x30000000; }",
     "kept before"),
    ("a second number that a called function leaves as it is, and gives", 0x127D80,
     "push {r4, lr}; mov r4, r0; vldr s0, [r0]; vldr s1, [r0, #4]; bl f_1110C0; vstr s0, [r4, #8]; vstr s1, [r4, #12]; pop {r4, pc}",
     "float func_001110C0(float, float), *albw_s012_get(void); void F(float *p) { p[2] = func_001110C0(p[0], p[1]); p[3] = albw_s012_get()[1]; }",
     "float func_001110C0(float, float), *albw_s012_get(void); void F(float *p) { p[2] = func_001110C0(p[0], p[1]); p[3] = albw_s012_get()[2]; }", "at the end"),
    ("another second number for a function that hands on what the next one gives, only called through a pointer", 0x127DC0,
     "push {r4, lr}; vldr s0, [r0]; mov r1, #0x3F800000; vmov s1, r1; bl f_111100; pop {r4, pc}",
     "float func_00111100(float, float); float F(float *p) { return func_00111100(p[0], 1.0f); }", "float func_00111100(float, float); float F(float *p) { return func_00111100(p[0], 2.0f); }",
     "argument 2 (s1)"),
    ("who calls that", 0x127E00, "push {r4, lr}; mov r4, r0; ldr r1, =f_127DC0; blx r1; vstr s1, [r4, #4]; pop {r4, pc}",
     "float func_00127DC0(float *), *albw_s012_get(void); void F(float *p) { ((float (*)(float *))func_00127DC0)(p); p[1] = albw_s012_get()[1]; }",
     "float func_00127DC0(float *), *albw_s012_get(void); void F(float *p) { ((float (*)(float *))func_00127DC0)(p); p[1] = albw_s012_get()[2]; }", "at the end"),
    ("another number for one that the called function gives back as it was", 0x127F80,
     "push {r4, lr}; mov r4, r0; vldr s0, [r0]; vldr s1, [r0, #4]; bl f_1110C0; vstr s0, [r4, #8]; vstr s1, [r4, #12]; pop {r4, pc}",
     "float func_001110C0(float, float), *albw_s012_get(void); void F(float *p) { p[2] = func_001110C0(p[0], p[1]); p[3] = albw_s012_get()[1]; }",
     "float func_001110C0(float, float), *albw_s012_get(void); void F(float *p) { p[2] = func_001110C0(p[0], p[3]); p[3] = albw_s012_get()[1]; }", "argument 2 (s1)"),
    ("a second number that it gives back as it got it", 0x127FC0, "vadd.f32 s0, s0, s0; bx lr",
     "float F(float a, float b) { float *albw_s012_get(void); albw_s012_get()[1] = b; return a + a; }", "float F(float a, float b) { float *albw_s012_get(void); albw_s012_get()[1] = 99; return a + a; }",
     "result s1"),
    ("who takes that", 0x128000, "push {r4, lr}; mov r4, r0; vldr s0, [r0]; vldr s1, [r0, #4]; bl f_127FC0; vstr s1, [r4, #12]; pop {r4, pc}",
     "float func_00127FC0(float, float), *albw_s012_get(void); void F(float *p) { func_00127FC0(p[0], p[1]); p[3] = albw_s012_get()[1]; }",
     "float func_00127FC0(float, float), *albw_s012_get(void); void F(float *p) { func_00127FC0(p[0], p[1]); p[3] = albw_s012_get()[2]; }", "at the end"),
    ("a third number of its own, beside two that a called function gives", 0x128040, "push {r4, lr}; vldr s2, [r0, #8]; vldr s1, [r0, #4]; vldr s0, [r0]; bl f_110E40; pop {r4, pc}",
     "float func_00110E40(float, float), *albw_s012_get(void); float F(float *p) { float z = p[2], x = func_00110E40(p[0], p[1]); albw_s012_get()[2] = z; return x; }",
     "float func_00110E40(float, float); float F(float *p) { return func_00110E40(p[0], p[1]); }", "result s2"),
    ("who takes the third one", 0x128080, "push {r4, lr}; mov r4, r0; bl f_128040; vstr s1, [r4, #12]; vstr s2, [r4, #16]; pop {r4, pc}",
     "float func_00128040(float *), *albw_s012_get(void); void F(float *p) { func_00128040(p); float *v = albw_s012_get(); p[3] = v[1]; p[4] = v[2]; }",
     "float func_00128040(float *), *albw_s012_get(void); void F(float *p) { func_00128040(p); float *v = albw_s012_get(); p[3] = v[1]; p[4] = v[1]; }", "at the end"),
    ("a zero written over a zero, a seven in ours, and then a not-a-number is compared", 0x1280C0,
     "ldrb r1, [r0, #1]; cmp r1, #0; bxne lr; strb r1, [r0, #1]; ldr r2, =0x7FC00000; vmov s0, r2; vcmp.f32 s0, s0; vmrs APSR_nzcv, fpscr; bx lr",
     "void F(volatile char *p) { if (p[1] == 0) p[1] = 0; }", "void F(volatile char *p) { if (p[1] == 0) p[1] = 7; }", "at the end"),
    ("the same before a place that is none", 0x128100, "ldrb r1, [r0, #1]; cmp r1, #0; bxne lr; strb r1, [r0, #1]; mov r2, #0x30000000; ldr r3, [r2]; bx lr",
     "void F(volatile char *p) { if (p[1] == 0) { p[1] = 0; *(volatile int *)0x30000000; } }", "void F(volatile char *p) { if (p[1] == 0) { p[1] = 7; *(volatile int *)0x30000000; } }", "kept before"),
    ("a byte that is stored for one answer only, asked about a not-a-number, and then a call that touches no memory", 0x128140,
     "push {r4, lr}; ldr r2, [r0, #8]; and r2, r2, #1; vmov s0, r2; vcvt.f32.s32 s0, s0; vdiv.f32 s0, s0, s0; vcmpe.f32 s0, #0; vmrs APSR_nzcv, fpscr; movgt r1, #1; strbgt r1, [r0, #4];"
     "bl f_110980; pop {r4, pc}",
     "int func_00110980(int); void F(int *p) { float n = p[2] & 1; if (!(n / n <= 0)) ((char *)p)[4] = 1; func_00110980((int)p); }",
     "int func_00110980(int); void F(int *p) { float n = p[2] & 1; if (!(n / n <= 0)) ((char *)p)[4] = 2; func_00110980((int)p); }", "at the end"),
    ("a number that a function keeps after a call that leaves it alone", 0x128180, "push {r4, lr}; mov r4, r0; bl f_110200; vstr s0, [r4, #4]; pop {r4, pc}",
     "void func_00110200(void *); void F(float *p, float v) { func_00110200(p); p[1] = v; }", "void func_00110200(void *); void F(float *p, float v) { func_00110200(p); p[1] = v + 1; }", "at the end"),
    ("who gives it another one", 0x1281C0, "push {r4, lr}; mov r1, #0x3F800000; vmov s0, r1; bl f_128180; pop {r4, pc}",
     "void func_00128180(float *, float); void F(float *p) { func_00128180(p, 1.0f); }", "void func_00128180(float *, float); void F(float *p) { func_00128180(p, 2.1f); }", "argument 2 (s0)"),
    ("three numbers, the second one as it was, which ours forgets", 0x128200, "vadd.f32 s0, s0, s0; vadd.f32 s2, s2, s2; bx lr",
     "float F(float a, float b, float c) { float *albw_s012_get(void); float *v = albw_s012_get(); v[1] = b; v[2] = c + c; return a + a; }",
     "float F(float a, float b, float c) { float *albw_s012_get(void); float *v = albw_s012_get(); v[2] = c + c; return a + a; }", "result s1"),
    ("who takes the second of them", 0x128240, "push {r4, lr}; mov r4, r0; vldr s0, [r0]; vldr s1, [r0, #4]; vldr s2, [r0, #8]; bl f_128200; vstr s1, [r4, #12]; pop {r4, pc}",
     "float func_00128200(float, float, float), *albw_s012_get(void); void F(float *p) { func_00128200(p[0], p[1], p[2]); p[3] = albw_s012_get()[1]; }",
     "float func_00128200(float, float, float), *albw_s012_get(void); void F(float *p) { func_00128200(p[0], p[1], p[2]); p[3] = albw_s012_get()[2]; }", "at the end"),
    ("a float that only the code reads into which a function jumps", 0x128280, "cmp r1, #0; beq f_111280 + 4; bx lr",
     "void F(float *p, int n, float v) { if (n == 0) *p = v * v; }", "void F(float *p, int n) { if (n == 0) *p = 0; }", "at the end"),
    ("the same with a byte beside it that both write", 0x1282C0,
     "ldrb r1, [r0, #1]; cmp r1, #0; bxne lr; ldrb r2, [r0, #8]; strb r2, [r0]; strb r1, [r0, #1]; ldr r2, =0x7FC00000; vmov s0, r2; vcmp.f32 s0, s0; vmrs APSR_nzcv, fpscr; bx lr",
     "void F(volatile char *p) { if (p[1] == 0) { p[0] = p[8]; p[1] = 0; } }", "void F(volatile char *p) { if (p[1] == 0) { p[0] = p[8]; p[1] = 7; } }", "at the end"),
    ("and before a place that is none", 0x128300,
     "ldrb r1, [r0, #1]; cmp r1, #0; bxne lr; ldrb r2, [r0, #8]; strb r2, [r0]; strb r1, [r0, #1]; mov r2, #0x30000000; ldr r3, [r2]; bx lr",
     "void F(volatile char *p) { if (p[1] == 0) { p[0] = p[8]; p[1] = 0; *(volatile int *)0x30000000; } }",
     "void F(volatile char *p) { if (p[1] == 0) { p[0] = p[8]; p[1] = 7; *(volatile int *)0x30000000; } }", "kept before"),
    ("another number for a call that touches no memory, whose result no whole number can hold", TOO_BIG,
     "push {r4, lr}; mov r4, r0; mov r1, #0x50000000; vmov s0, r1; bl f_1112C0; vcvt.s32.f32 s0, s0; vmov r0, s0; str r0, [r4]; pop {r4, pc}",
     "float func_001112C0(float); void F(int *p) { *p = (int)func_001112C0(8589934592.0f); }", "float func_001112C0(float); void F(int *p) { *p = (int)func_001112C0(1.0f); }", "argument 1 (s0)"),
    ("one with the same lowest byte for a number that the called function gives back as it was", 0x128380,
     "push {r4, lr}; mov r4, r0; vldr s0, [r0]; mov r1, #0x3F800000; vmov s1, r1; bl f_1110C0; vstr s0, [r4, #8]; vstr s1, [r4, #12]; pop {r4, pc}",
     "float func_001110C0(float, float), *albw_s012_get(void); void F(float *p) { p[2] = func_001110C0(p[0], 1.0f); p[3] = albw_s012_get()[1]; }",
     "float func_001110C0(float, float), *albw_s012_get(void); void F(float *p) { p[2] = func_001110C0(p[0], 2.0f); p[3] = albw_s012_get()[1]; }", "argument 2 (s1)"),
    ("a float that the code takes into which one of two ways jumps, and the function called on the other", 0x1283C0,
     "cmp r1, #0; beq f_111280; push {r4, lr}; bl f_111280; pop {r4, pc}",
     "void func_00111280(float *, float); void F(float *p, int n, float v) { if (n) func_00111280(p, v); else p[1] = v * v; }",
     "void func_00111280(float *, float); void F(float *p, int n, float v) { if (n) func_00111280(p, v); else p[1] = v; }", "the game calls func_00111280"),
    ("a zero over a zero after a call, where the game writes a one, and neither comes to its end", 0x128400,
     "ldrb r1, [r0]; tst r1, #1; bxeq lr; push {r4, lr}; mov r4, r0; mov r1, #0; strb r1, [r4, #1]; add r0, r4, #8; bl f_110200; mov r1, #1; strb r1, [r4, #1]; mov r3, #0x40000;"
     "1: subs r3, r3, #1; bne 1b; pop {r4, pc}",
     "void func_00110200(void *); void F(volatile char *p) { if (!(p[0] & 1)) return; p[1] = 0; func_00110200((void *)(p + 8)); p[1] = 1; for (volatile int i = 0; i < 1000000; i++); }",
     "void func_00110200(void *); void F(volatile char *p) { if (!(p[0] & 1)) return; p[1] = 0; func_00110200((void *)(p + 8)); p[1] = 0; for (volatile int i = 0; i < 1000000; i++); }",
     "kept before"),
    ("a called function's code inside, a hundred times: more than ours may run in one stretch otherwise", 0x128440,
     "push {r4, r5, r6, lr}; mov r4, r0; mov r5, #100; 1: mov r0, r4; bl f_128480; subs r5, r5, #1; bne 1b; pop {r4, r5, r6, pc}",
     "static void in(int *p) { for (int i = 2896; i; i--) __asm__ volatile(\"\"); ++*p; } void F(int *p) { for (int k = 100; k; k--) in(p); }",
     "static void in(int *p) { for (int i = 2896; i; i--) __asm__ volatile(\"\"); ++*p; } void F(int *p) { for (int k = 100 - (*p & 1); k; k--) in(p); }", "at the end"),
    ("that function itself", 0x128480, "mov r3, #2896; 1: subs r3, r3, #1; bne 1b; ldr r2, [r0]; add r2, r2, #1; str r2, [r0]; bx lr",
     "void F(int *p) { for (int i = 2896; i; i--) __asm__ volatile(\"\"); ++*p; }", "void F(int *p) { for (int i = 2896; i; i--) __asm__ volatile(\"\"); *p += 2; }", "at the end"),
    ("a hundred times that function's code, and for some numbers a loop without an end that writes until the list of accesses is full", 0x1284C0,
     "push {r4, r5, r6, lr}; mov r4, r0; mov r5, #100; 1: mov r0, r4; bl f_128480; subs r5, r5, #1; bne 1b; pop {r4, r5, r6, pc}",
     "static void in(int *p) { for (int i = 2896; i; i--) __asm__ volatile(\"\"); ++*p; } void F(int *p) { for (int k = 100; k; k--) in(p); }",
     "void func_00110300(int); static void in(int *p) { for (int i = 2896; i; i--) __asm__ volatile(\"\"); ++*p; }"
     "void F(int *p) { if (*p & 1) for (int k = 600; k; k--) func_00110300(0); if (*p & 1) for (;;) { for (int i = 0; i < 300000; i++) ((volatile int *)p)[1] = i; func_00110300(0); } for (int k = 100; k; k--) in(p); }", "does not come to an end"),
    ("the same with calls of an empty function", 0x128500,
     "push {r4, r5, r6, lr}; mov r4, r0; mov r5, #30; 1: mov r0, r4; bl f_128480; subs r5, r5, #1; bne 1b; pop {r4, r5, r6, pc}",
     "static void in(int *p) { for (int i = 2896; i; i--) __asm__ volatile(\"\"); ++*p; } void F(int *p) { for (int k = 30; k; k--) in(p); }",
     "void func_00110300(int); static void in(int *p) { for (int i = 2896; i; i--) __asm__ volatile(\"\"); ++*p; }"
     "void F(int *p) { if (*p & 1) for (;;) func_00110300(0); for (int k = 30; k; k--) in(p); }", "does not come to an end"),
    ("two thousand calls of an empty function, which the game's linker has left out", 0x128540,
     "ldr r1, [r0]; mov r2, #2000; 1: subs r2, r2, #1; bne 1b; add r1, r1, #1; str r1, [r0]; bx lr",
     "void func_00110300(int); void F(int *p) { for (int k = 2000; k; k--) func_00110300(0); ++*p; }",
     "void func_00110300(int); void F(int *p) { for (int k = 2000; k; k--) func_00110300(0); *p += 2; }", "at the end"),
    ("four bytes for each word that the game writes: more accesses than the list of the game's side has room for", 0x128680,
     "push {r4, r5, r6, lr}; mov r4, r0; mov r5, #9; 1: mov r0, r5; mov r1, r5; mov r2, r5; mov r3, r5; mov r6, #1904; 2: stm r4, {r0, r1, r2, r3}; subs r6, r6, #1; bne 2b;"
     "bl f_110300; subs r5, r5, #1; bne 1b; pop {r4, r5, r6, pc}",
     "void func_00110300(int); void F(volatile char *p) { for (int k = 9; k; k--) { for (int i = 1904; i; i--) for (int j = 0; j < 16; j++) p[j] = j & 3 ? 0 : k; func_00110300(k); } }",
     "void func_00110300(int); void F(volatile char *p) { for (int k = 9; k; k--) { for (int i = 1904; i; i--) for (int j = 0; j < 16; j++) p[j] = j & 3 ? 0 : k; func_00110300(k); } p[12] = 2; }", "at the end"),
    ("the port's own message for some numbers, where the game goes on", 0x128580, "ldr r1, [r0]; add r1, r1, #1; str r1, [r0]; bx lr", "void F(int *p) { ++*p; }",
     "void abort(void); void F(int *p) { if (*p & 1) abort(); ++*p; }", "ours stops on purpose"),
    ("a system call of the 3DS for some numbers", 0x128640, "ldr r1, [r0]; add r1, r1, #1; str r1, [r0]; bx lr", "void F(int *p) { ++*p; }",
     "void software_interrupt(unsigned); void F(int *p) { if (*p & 1) software_interrupt(0x28); ++*p; }", "ours comes to the system call 28"),
    ("a write to the last word there could be, for some numbers", 0x1285C0, "ldr r1, [r0]; add r1, r1, #1; str r1, [r0]; bx lr", "void F(int *p) { ++*p; }",
     "void F(int *p) { if (*p & 1) *(volatile int *)0xFFFFFFFC = 1; ++*p; }", "ours uses FFFFFFFC"),
    ("a division by 0 with the helper for whole numbers, whose answer is 0", 0x128600, "push {r4, lr}; mov r4, r0; ldr r0, [r4]; mov r1, #0; bl f_1104E4; str r0, [r4, #4]; pop {r4, pc}",
     "int func_001104E4(int, int); void F(int *p) { p[1] = func_001104E4(*p, 0); }", "int func_001104E4(int, int); void F(int *p) { p[1] = func_001104E4(*p, 0) + 1; }", "at the end"),
    # one function checked, and then others that call it
    ("a function that goes on in the next one, which ours calls", 0x127F00, "add r0, r0, #4", "void func_00127F04(float *, float); void F(float *p, float v) { func_00127F04(p + 1, v); }",
     "void func_00127F04(float *, float); void F(float *p, float v) { func_00127F04(p + 2, v); }", "argument 1 (r0)"),
    ("the next one", 0x127F04, "vstr s0, [r0]; bx lr", "void F(float *p, float v) { *p = v; }", "void F(float *p, float v) { *p = v + 1; }", "at the end"),
    ("who gives the first one another number", 0x127F40, "push {r4, lr}; mov r1, #0x3F800000; vmov s0, r1; bl f_127F00; pop {r4, pc}",
     "void func_00127F00(float *, float); void F(float *p) { func_00127F00(p, 1.0f); }", "void func_00127F00(float *, float); void F(float *p) { func_00127F00(p, 2.1f); }", "argument 2 (s0)"),
    ("another second number in a function that is only called through a pointer", 0x127A00, "push {r4, lr}; vldr s0, [r0]; mov r1, #0x3F800000; vmov s1, r1; bl f_110E40; pop {r4, pc}",
     "float func_00110E40(float, float); float F(float *p) { return func_00110E40(p[0], 1.0f); }", "float func_00110E40(float, float); float F(float *p) { return func_00110E40(p[0], 2.0f); }",
     "argument 2 (s1)"),
    ("who calls it", 0x127A40, "push {r4, lr}; mov r4, r0; ldr r1, =f_127A00; blx r1; vstr s1, [r4, #4]; pop {r4, pc}",
     "float func_00127A00(float *), *albw_s012_get(void); void F(float *p) { ((float (*)(float *))func_00127A00)(p); p[1] = albw_s012_get()[1]; }",
     "float func_00127A00(float *), *albw_s012_get(void); void F(float *p) { ((float (*)(float *))func_00127A00)(p); p[1] = albw_s012_get()[2]; }", "at the end"),
    ("one local that the text has split in two, the second one named by another local", 0x127A80,
     "push {r4, lr}; sub sp, sp, #16; mov r4, r0; add r1, sp, #4; str r1, [sp, #8]; mov r0, sp; add r1, sp, #8; bl f_110FC0; str r0, [r4]; add sp, sp, #16; pop {r4, pc}",
     "int func_00110FC0(int *, int **); void F(int *p) { int x[2], *q = x + 1; *p = func_00110FC0(x, &q); }",
     "int func_00110FC0(int *, int **); void F(int *p) { int x[2], y = 0, *q = &y; *p = func_00110FC0(x, &q); }", "not together in ours"),
    ("a second number that a function has ready before it calls another one", 0x127AC0, "push {r4, lr}; mov r4, r0; vldr s1, [r0, #4]; bl f_110200; vldr s0, [r4]; pop {r4, pc}",
     "void func_00110200(void *); float *albw_s012_get(void); float F(float *p) { float y = p[1]; func_00110200(p); albw_s012_get()[1] = y; return p[0]; }",
     "void func_00110200(void *); float F(float *p) { func_00110200(p); return p[0]; }", "result s1"),
    ("who takes both", 0x127B00, "push {r4, lr}; mov r4, r0; bl f_127AC0; vstr s0, [r4, #8]; vstr s1, [r4, #12]; pop {r4, pc}",
     "float func_00127AC0(float *), *albw_s012_get(void); void F(float *p) { p[2] = func_00127AC0(p); p[3] = albw_s012_get()[1]; }",
     "float func_00127AC0(float *), *albw_s012_get(void); void F(float *p) { p[2] = func_00127AC0(p); p[3] = albw_s012_get()[2]; }", "at the end"),
    ("three floats, of which a caller takes the last one on the shorter of two ways", 0x127B40, "vldr s2, [r0, #8]; vldr s1, [r0, #4]; vldr s0, [r0]; bx lr",
     "float F(float *p) { float *albw_s012_get(void); float *v = albw_s012_get(); v[1] = p[1]; v[2] = p[2]; return p[0]; }", "float F(float *p) { return p[0]; }", "result s2"),
    ("who takes it there", 0x127B80,
     "push {r4, lr}; mov r4, r0; bl f_127B40; ldr r1, [r4, #12]; cmp r1, #0; beq 9f; mov r0, r4; bl f_110200;"
     + "".join("ldr r1, [r4, #%d]; add r1, r1, #1; str r1, [r4, #%d]; " % (32 + 4 * k, 32 + 4 * k) for k in range(24)) + "pop {r4, pc}; 9: vstr s2, [r4, #16]; pop {r4, pc}",
     "float func_00127B40(float *), *albw_s012_get(void); void func_00110200(void *); void F(int *p) { func_00127B40((float *)p); if (p[3]) { func_00110200(p); for (int i = 8; i < 32; i++) p[i]++; }"
     " else ((float *)p)[4] = albw_s012_get()[2]; }",
     "float func_00127B40(float *), *albw_s012_get(void); void func_00110200(void *); void F(int *p) { func_00127B40((float *)p); if (p[3]) { func_00110200(p); for (int i = 8; i < 32; i++) p[i]++; }"
     " else ((float *)p)[4] = albw_s012_get()[1]; }", "at the end"),
    ("two words, of the second of which a caller keeps a part", 0x127540, "mov r0, #7; mov r1, #256; bx lr", "long long F(void) { return 256LL << 32 | 7; }", "int F(void) { return 7; }", "r1 = 00000100"),
    ("who keeps that part", 0x127580, "push {r4, lr}; mov r4, r0; bl f_127540; bic r1, r1, #255; str r0, [r4, #4]; str r1, [r4, #8]; pop {r4, pc}",
     "long long func_00127540(void); void F(int *p) { long long v = func_00127540(); p[1] = v; p[2] = (int)(v >> 32) & ~255; }",
     "long long func_00127540(void); void F(int *p) { long long v = func_00127540(); p[1] = v; p[2] = (int)(v >> 32) | 255; }", "at the end"),
    ("three floats, of which a caller takes the last one only", 0x1275C0, "vldr s2, [r0, #8]; vldr s1, [r0, #4]; vldr s0, [r0]; bx lr",
     "float F(float *p) { float *albw_s012_get(void); float *v = albw_s012_get(); v[1] = p[1]; v[2] = p[2]; return p[0]; }", "float F(float *p) { return p[0]; }", "result s2"),
    ("who takes it", 0x127600, "push {r4, lr}; mov r4, r0; bl f_1275C0; vstr s2, [r4, #16]; pop {r4, pc}",
     "float func_001275C0(float *), *albw_s012_get(void); void F(float *p) { func_001275C0(p); p[4] = albw_s012_get()[2]; }",
     "float func_001275C0(float *), *albw_s012_get(void); void F(float *p) { func_001275C0(p); p[4] = albw_s012_get()[1]; }", "at the end"),
    # results that are only handed on, or called
    ("a whole number given as a float, which one function hands on and the next one keeps", 0x127640, "ldr r0, [r0]; add r0, r0, #1; bx lr",
     "int F(int *p) { return *p + 1; }", "float F(int *p) { return *p + 1; }", "ours gives a float"),
    ("who hands it on", 0x127680, "push {r4, lr}; bl f_127640; pop {r4, pc}", "int func_00127640(int *); int F(int *p) { return func_00127640(p); }",
     "int func_00127640(int *); int F(int *p) { return func_00127640(p) + 1; }", "result r0"),
    ("who keeps it", 0x1276C0, "push {r4, lr}; mov r4, r0; bl f_127680; str r0, [r4, #4]; pop {r4, pc}", "int func_00127680(int *); void F(int *p) { p[1] = func_00127680(p); }",
     "int func_00127680(int *); void F(int *p) { p[1] = func_00127680(p) + 1; }", "at the end"),
    ("the address of a function, cut to a short", 0x127700, "ldr r0, =0x00130000; bx lr", "int F(void) { return 0x130000; }", "unsigned short F(void) { return (unsigned short)0x130000; }",
     "result r0"),
    ("who calls it", 0x127740, "push {r4, lr}; mov r4, r0; bl f_127700; blx r0; mov r1, #3; str r1, [r4]; pop {r4, pc}",
     "int func_00127700(void); void F(int *p) { ((void (*)(void))func_00127700())(); *p = 3; }", "int func_00127700(void); void F(int *p) { ((void (*)(void))func_00127700())(); *p = 4; }", "at the end"),
    # arguments that are easily missed
    ("a number lost by which the called function only shifts", 0x1286C0, "push {r4, lr}; mov r4, r0; mov r1, #3; bl f_111340; str r0, [r4, #4]; pop {r4, pc}",
     "int func_00111340(); void F(int *p) { p[1] = func_00111340(p, 3); }", "int func_00111340(); void F(int *p) { p[1] = func_00111340(p); }", "argument 2 (r1)"),
    ("an argument lost that the called function reads back from the stack", 0x128700, "push {r4, lr}; mov r1, #2; ldr r2, [r0, #8]; bl f_111380; pop {r4, pc}",
     "void func_00111380(); void F(int *p) { func_00111380(p, 2, p[2]); }", "void func_00111380(); void F(int *p) { func_00111380(p, 2); }", "argument 3 (r2)"),
    ("the same where the called function hands it on to that one", 0x128740, "push {r4, lr}; mov r1, #2; ldr r2, [r0, #8]; bl f_1113C0; pop {r4, pc}",
     "void func_001113C0(); void F(int *p) { func_001113C0(p, 2, p[2]); }", "void func_001113C0(); void F(int *p) { func_001113C0(p, 2); }", "argument 3 (r2)"),
    ("a parameter that nobody knows of, read back from the stack and handed on", 0x128840,
     "push {r0, r1, r4, lr}; sub sp, sp, #8; mov r4, r0; bl f_110200; ldr r0, [r4, #4]; cmp r0, #0; addeq sp, sp, #8; popeq {r2, r3, r4, pc}; ldr r1, [sp, #12]; mov r0, r4;"
     "bl f_110240; add sp, sp, #8; pop {r2, r3, r4, pc}",
     "void func_00110200(int *), func_00110240(int, unsigned); void F(int *p, unsigned v) { func_00110200(p); if (p[1]) func_00110240((int)p, v); }",
     "void func_00110200(int *), func_00110240(int, unsigned); void F(int *p) { func_00110200(p); if (p[1]) func_00110240((int)p, 0); }", "(what it has got in r1)"),
    ("an argument lost that the called function hands on through a pointer", 0x128880, "push {r4, lr}; ldr r1, [r0, #4]; bl f_111440; pop {r4, pc}",
     "void func_00111440(); void F(int *p) { func_00111440(p, p[1]); }", "void func_00111440(); void F(int *p) { func_00111440(p); }", "argument 2 (r1)"),
    ("an argument lost at a call through a pointer that the function has only got", 0x128900,
     "push {r4, r5, r6, lr}; mov r4, r0; mov r5, r1; ldr r2, [r0]; ldr r2, [r2, #0x10]; blx r2; str r5, [r4, #8]; pop {r4, r5, r6, pc}",
     "typedef int code(); void F(int *p, int v) { (**(code **)(*p + 0x10))(p, v); p[2] = v; }", "typedef int code(); void F(int *p, int v) { (**(code **)(*p + 0x10))(p); p[2] = v; }",
     "r1 = "),
    ("a jump through a pointer with what the function has got still in place", 0x128D00, "ldr r2, [r0]; ldr r2, [r2, #0x10]; bx r2",
     "typedef int code(); void F(int *p, int v) { (**(code **)(*p + 0x10))(p, v); }", "typedef int code(); void F(int *p, int v) { (**(code **)(*p + 0x10))(p, v + 1); }", "r1 = "),
    ("the same for one that it keeps on the stack", 0x128A40,
     "push {r2, r4, r5, lr}; mov r4, r0; mov r5, r1; ldr r0, [r0]; ldr r3, [r0, #0x10]; mov r0, r4; blx r3; ldr r1, [sp]; add r1, r1, r5; str r1, [r4, #8]; pop {r2, r4, r5, pc}",
     "typedef int code(); void F(int *p, int v, int w) { (**(code **)(*p + 0x10))(p, v, w); p[2] = v + w; }",
     "typedef int code(); void F(int *p, int v, int w) { (**(code **)(*p + 0x10))(p, v); p[2] = v + w; }", "r2 = "),
    ("the last of three that it has only got", 0x128A80, "push {r4, lr}; ldr ip, [r0]; ldr ip, [ip, #0x10]; blx ip; mov r0, #0; pop {r4, pc}",
     "typedef int code(); int F(int *p, int v, int w, int x) { (**(code **)(*p + 0x10))(p, v, w, x); return 0; }",
     "typedef int code(); int F(int *p, int v, int w, int x) { (**(code **)(*p + 0x10))(p, v, w); return 0; }", "r3 = "),
    ("one that it has used before", 0x128940,
     "push {r4, lr}; mov r4, r0; ldr r1, [r0, #4]; cmp r1, #0; popeq {r4, pc}; ldr r2, [r0]; ldr r2, [r2, #0x10]; blx r2; mov r1, #1; str r1, [r4, #8]; pop {r4, pc}",
     "typedef int code(); void F(int *p) { int v = p[1]; if (v) { (**(code **)(*p + 0x10))(p, v); p[2] = 1; } }",
     "typedef int code(); void F(int *p) { int v = p[1]; if (v) { (**(code **)(*p + 0x10))(p); p[2] = 1; } }", "r1 = "),
    ("what an earlier call has left in such a register", 0x128980,
     "push {r4, lr}; mov r4, r0; bl f_110200; ldr r2, [r4, #4]; mov r0, r4; ldr r2, [r2, #0x10]; blx r2; mov r1, #1; str r1, [r4, #8]; pop {r4, pc}",
     "typedef int code(); void func_00110200(int *); void F(int *p) { func_00110200(p); (**(code **)(p[1] + 0x10))(p); p[2] = 1; }",
     "typedef int code(); void func_00110200(int *); void F(int *p) { func_00110200(p); (**(code **)(p[1] + 0x10))(p); p[2] = 2; }", "at the end"),
    ("a register of which another argument of such a call is made just before", 0x1289C0,
     "push {r4, lr}; mov r4, r0; ldr r3, [r0, #4]; ldr r2, [r0, #8]; ldr r0, [r0]; uxth r1, r3; ldr ip, [r0, #0x10]; mov r0, r4; blx ip; mov r1, #1; str r1, [r4, #12]; pop {r4, pc}",
     "typedef int code(); void F(int *p) { (**(code **)(*p + 0x10))(p, (unsigned short)p[1], p[2]); p[3] = 1; }",
     "typedef int code(); void F(int *p) { (**(code **)(*p + 0x10))(p, (unsigned short)p[1]); p[3] = 1; }", "r2 = "),
    ("the object of such a call, which stood in another register until its table of functions was read", 0x128A00,
     "push {r4, lr}; mov r4, r0; ldr r1, [r0, #4]; ldr r2, [r1]; mov r0, r1; ldr r2, [r2]; blx r2; mov r1, #1; str r1, [r4, #8]; pop {r4, pc}",
     "typedef int code(); void F(int *p) { int *q = (int *)p[1]; (**(code **)*q)(q); p[2] = 1; }", "typedef int code(); void F(int *p) { int *q = (int *)p[1]; (**(code **)*q)(q); p[2] = 2; }",
     "at the end"),
    ("a register that only helps to put another argument of a call through a pointer into place", 0x1288C0,
     "push {r4, lr}; movs r3, r0; ldr r0, [r0, #8]; mov r2, r1; ldr r1, [r0]; ldr ip, [r1]; mov r1, r3; blx ip; pop {r4, pc}",
     "typedef int code(); int F(int *p, int a) { int *q = (int *)p[2]; (**(code **)*q)(q, p, a); return 0; }",
     "typedef int code(); int F(int *p, int a) { int *q = (int *)p[2]; (**(code **)*q)(q, p); return 0; }", "r2 = "),
    ("an argument lost that the called function takes off the stack", 0x128AC0, "push {r4, lr}; mov r1, #2; ldr r2, [r0, #8]; bl f_111480; pop {r4, pc}",
     "void func_00111480(); void F(int *p) { func_00111480(p, 2, p[2]); }", "void func_00111480(); void F(int *p) { func_00111480(p, 2); }", "argument 3 (r2)"),
    ("one that has pushed a register to make room for a byte, where our text gives it another", 0x128B00,
     "push {r4, lr}; ldr r3, [r0, #8]; ldrb r1, [r0, #4]; bl f_1114C0; pop {r4, pc}",
     "void func_001114C0(int *, unsigned char, int, int); void F(int *p) { func_001114C0(p, *(unsigned char *)(p + 1), 1, 2); }",
     "void func_001114C0(int *, unsigned char, int, int); void F(int *p) { func_001114C0(p, *(unsigned char *)(p + 2), 1, 2); }", "argument 2 (r1)"),
    ("a parameter of ours for which nothing in the called function's code speaks", 0x128B40, "push {r4, lr}; mov r1, #5; str r1, [r0, #4]; bl f_111500; pop {r4, pc}",
     "void func_00111500(int *, int); void F(int *p) { p[1] = 5; func_00111500(p, 7); }", "void func_00111500(int *, int); void F(int *p) { p[1] = 6; func_00111500(p, 7); }",
     "game 00000005 ours 00000006"),
    ("two arguments that are the same number, one of them copied from the other though the number still stood elsewhere", 0x128B80,
     "push {r4, lr}; ldr ip, [r0, #4]; mov r2, ip; str r1, [r0, #8]; mov r1, r2; ldr r3, [r0]; ldr r3, [r3, #0x10]; blx r3; mov r0, #0; pop {r4, pc}",
     "typedef int code(); int F(int *p, int v) { int x = p[1]; p[2] = v; (**(code **)(*p + 0x10))(p, x, x); return 0; }",
     "typedef int code(); int F(int *p, int v) { int x = p[1]; p[2] = v; (**(code **)(*p + 0x10))(p, x); return 0; }", "r2 = "),
    ("the same though its place was free, behind the named ones", 0x128BC0, "push {r4, lr}; ldr ip, [r0, #4]; mov r2, ip; mov ip, #3; str ip, [r0, #8]; mov r1, r2; bl f_110600; pop {r4, pc}",
     "void func_00110600(int *, char *, ...); void F(int *p) { int x = p[1]; p[2] = 3; func_00110600(p, (char *)x, x); }",
     "void func_00110600(int *, char *, ...); void F(int *p) { int x = p[1]; p[2] = 3; func_00110600(p, (char *)x, p[3]); }", "r2 = "),
    ("the same where only an instruction that never runs has used its place", 0x128E80,
     "push {r4, lr}; ldr ip, [r0, #4]; mov r2, ip; mov ip, #3; str ip, [r0, #8]; cmp ip, #4; beq 1f; addeq r1, r1, #1; mov r1, r2; ldr r3, [r0]; ldr r3, [r3, #0x10]; blx r3;"
     "1: mov r0, #0; pop {r4, pc}",
     "typedef int code(); int F(int *p) { int x = p[1]; p[2] = 3; (**(code **)(*p + 0x10))(p, x, x); return 0; }",
     "typedef int code(); int F(int *p) { int x = p[1]; p[2] = 3; (**(code **)(*p + 0x10))(p, x); return 0; }", "r2 = "),
    ("the same though the number is gone and its place was in use, where the called function is known to take both", 0x128D40,
     "push {r4, lr}; ldr ip, [r0, #4]; mov r2, ip; str r1, [r0, #8]; mov ip, #3; str ip, [r0, #12]; mov r1, r2; bl f_110600; pop {r4, pc}",
     "void func_00110600(int *, char *, ...); void F(int *p, int v) { int x = p[1]; p[2] = v; p[3] = 3; func_00110600(p, (char *)x, x); }",
     "void func_00110600(int *, char *, ...); void F(int *p, int v) { int x = p[1]; p[2] = v; p[3] = 3; func_00110600(p, (char *)x, p[3]); }", "r2 = "),
    ("one that is copied only sometimes", 0x128C00,
     "push {r4, lr}; ldr r1, [r0, #4]; mov r2, r0; cmp r1, #0; ldr r0, [r0, #8]; moveq r1, r2; ldr r3, [r0]; ldr r3, [r3, #0x10]; blx r3; mov r0, #0; pop {r4, pc}",
     "typedef int code(); int F(int *p) { int *q = (int *)p[2], v = p[1]; if (!v) v = (int)p; (**(code **)(*q + 0x10))(q, v, p); return 0; }",
     "typedef int code(); int F(int *p) { int *q = (int *)p[2], v = p[1]; if (!v) v = (int)p; (**(code **)(*q + 0x10))(q, v); return 0; }", "r2 = "),
    ("a double behind the named ones lost that ours has in a local of its own", 0x128C40,
     "push {r4, lr}; sub sp, sp, #8; vldr s0, [r0, #4]; vcvt.f64.f32 d0, s0; vstr d0, [sp]; mov r2, #7; mov r1, r0; bl f_110640; add sp, sp, #8; pop {r4, pc}",
     "void func_00110640(int *, char *, ...); void F(int *p) { volatile double d = (double)*(float *)(p + 1); func_00110640(p, (char *)p, 7, d); }",
     "void func_00110640(int *, char *, ...); void F(int *p) { volatile double d = (double)*(float *)(p + 1); func_00110640(p, (char *)p, 7); }", "on the stack"),
    ("a double behind named ones of which the called function does not use the last", 0x128D80,
     "push {r4, lr}; sub sp, sp, #8; vldr s0, [r0, #4]; vcvt.f64.f32 d0, s0; vstr d0, [sp]; mov r2, #7; mov r1, r0; bl f_1115C0; add sp, sp, #8; pop {r4, pc}",
     "void func_001115C0(int *, char *, int, ...); void F(int *p) { func_001115C0(p, (char *)p, 7, (double)*(float *)(p + 1)); }",
     "void func_001115C0(int *, char *, int, ...); void F(int *p) { func_001115C0(p, (char *)p, 7, (double)*(float *)(p + 2)); }", "on the stack"),
    ("a number of 64 bits that one call gives and the next, through a pointer, gets", 0x128DC0,
     "push {r3, r4, r5, lr}; mov r5, r0; ldr r4, [r0, #8]; bl f_111580; mov r2, #3; str r2, [r5, #12]; mov r3, #4; str r3, [r5, #16]; mov ip, #5; str ip, [sp]; blx r4; mov r0, #0; pop {r3, r4, r5, pc}",
     "typedef int code(); long long func_00111580(int *); int F(int *p) { code *f = (code *)p[2]; long long v = func_00111580(p); p[3] = 3; p[4] = 4; f(v, 3, 4, 5); return 0; }",
     "typedef int code(); long long func_00111580(int *); int F(int *p) { code *f = (code *)p[2]; long long v = func_00111580(p); p[3] = 3; p[4] = 4; f(v, 3, 4, 6); return 0; }", "on the stack"),
    ("the last of five, a 0, lost in a function with a big local", 0x128E00,
     "push {r4, lr}; sub sp, sp, #8; sub sp, sp, #0x6000; mov r4, #0; str r4, [sp]; str r1, [sp, #0x100]; mov r1, #1; mov r2, #2; mov r3, #3; ldr ip, [r0]; ldr ip, [ip, #0x10]; blx ip;"
     "mov r0, #0; add sp, sp, #0x6000; add sp, sp, #8; pop {r4, pc}",
     "typedef int code(); int F(int *p, int v) { volatile int a[0x1800] __attribute__((uninitialized)); a[v & 1023] = v; (**(code **)(*p + 0x10))(p, 1, 2, 3, 0); return 0; }",
     "typedef int code(); int F(int *p, int v) { volatile int a[0x1800] __attribute__((uninitialized)); a[v & 1023] = v; (**(code **)(*p + 0x10))(p, 1, 2, 3); return 0; }", "on the stack"),
    ("an argument whose lowest byte the called function writes over", 0x128E40, "push {r4, lr}; ldr r1, [r0, #4]; mov r2, #0x300; bl f_111540; pop {r4, pc}",
     "void func_00111540(int *, int, int); void F(int *p) { func_00111540(p, p[1], 0x300); }", "void func_00111540(int *, int, int); void F(int *p) { func_00111540(p, p[1], 0x700); }",
     "argument 3 (r2)"),
    ("locals at the end of the stack that are no arguments of a call through a pointer", 0x128EC0,
     "push {r4, r5, r6, lr}; sub sp, sp, #8; ldr r1, [r0]; ldr r2, [r0, #4]; stm sp, {r1, r2}; mov r5, sp; mov r4, #0; 1: ldr r0, [r5, r4, lsl #2]; ldr r1, [r0]; ldr r1, [r1, #0x10];"
     "blx r1; add r4, r4, #1; cmp r4, #2; blt 1b; add sp, sp, #8; pop {r4, r5, r6, pc}",
     "typedef int code(); void F(int *p) { int *volatile a[2] = {(int *)p[0], (int *)p[1]}; for (int i = 0; i < 2; i++) { int *q = a[i]; (**(code **)(*q + 0x10))(q); } }",
     "typedef int code(); void F(int *p) { int *volatile a[2] = {(int *)p[0], (int *)p[1]}; for (int i = 0; i < 2; i++) { int *q = a[i]; (**(code **)(*q + 0x14))(q); } }", "call 0"),
    ("the last of five lost, which shares its place on the stack with a local", 0x128F00,
     "push {r4, lr}; sub sp, sp, #8; mov r4, r0; mov r1, sp; bl f_110400; mov r1, #9; str r1, [sp]; mov r1, #1; mov r2, #2; mov r3, #3; mov r0, r4; ldr ip, [r0]; ldr ip, [ip, #0x10];"
     "blx ip; mov r0, #0; add sp, sp, #8; pop {r4, pc}",
     "int func_00110400(int *, int *); typedef int code(); int F(int *p) { int v; func_00110400(p, &v); (**(code **)(*p + 0x10))(p, 1, 2, 3, 9); return 0; }",
     "int func_00110400(int *, int *); typedef int code(); int F(int *p) { int v; func_00110400(p, &v); (**(code **)(*p + 0x10))(p, 1, 2, 3); return 0; }", "on the stack"),
    ("the last of five lost that ours has in a local of its own", 0x128CC0,
     "push {r4, lr}; sub sp, sp, #8; ldr ip, [r0]; ldr ip, [ip, #0x10]; mov r1, #1; str r1, [r0, #4]; mov r2, #2; str r2, [r0, #8]; mov r3, #9; str r3, [sp]; mov r3, #4; blx ip;"
     "mov r0, #0; add sp, sp, #8; pop {r4, pc}",
     "typedef int code(); int F(int *p) { code *f = *(code **)(*p + 0x10); p[1] = 1; p[2] = 2; volatile int v = 9; f(p, 1, 2, 4, v); return 0; }",
     "typedef int code(); int F(int *p) { code *f = *(code **)(*p + 0x10); p[1] = 1; p[2] = 2; volatile int v = 9; f(p, 1, 2, 4); return 0; }", "on the stack"),
    ("numbers that look like what the checker leaves on our stack where nobody has written", 0x128C80,
     "push {r4, lr}; ldr r1, =0x0DEC0001; ldr r2, =0x0F000000; mov r3, #7; ldr ip, [r0]; ldr ip, [ip, #0x10]; blx ip; mov r0, #0; pop {r4, pc}",
     "typedef int code(); int F(int *p) { (**(code **)(*p + 0x10))(p, 0x0DEC0001, 0x0F000000, 7); return 0; }",
     "typedef int code(); int F(int *p) { (**(code **)(*p + 0x10))(p, 0x0DEC0001, 0x0F000000, 8); return 0; }", "r3 = "),
    ("one that takes two registers to make room only, where our text gives it two numbers that the game does not", 0x128780,
     "push {r4, lr}; ldr r2, [r0, #4]; ldr r3, [r0, #8]; add r1, r2, r3; bl f_111400; pop {r4, pc}",
     "void func_00111400(int *, int, int, int); void F(int *p) { func_00111400(p, p[1] + p[2], 1, 2); }",
     "void func_00111400(int *, int, int, int); void F(int *p) { func_00111400(p, p[1] - p[2], 1, 2); }", "argument 2 (r1)"),
    ("an argument lost at a call through a pointer that ours has in a local of its own", 0x1287C0,
     "push {r4, lr}; mov r4, r0; add r0, r0, #32; mov r1, #5; mov r2, #6; bl f_110100; ldr r1, [r4, #4]; ldr r3, [r4]; mov r0, r4; ldr r3, [r3, #0x10]; blx r3;"
     "mov r1, #1; str r1, [r4, #8]; pop {r4, pc}",
     "int func_00110100(int, int, int); typedef int code(); void F(int *p) { func_00110100((int)(p + 8), 5, 6); volatile int v = p[1]; (**(code **)(*p + 0x10))(p, v); p[2] = 1; }",
     "int func_00110100(int, int, int); typedef int code(); void F(int *p) { func_00110100((int)(p + 8), 5, 6); volatile int v = p[1]; (**(code **)(*p + 0x10))(p); p[2] = 1; }",
     "is not among ours"),
]
# what the table of the registers that a function takes leaves out: the checker has to find it in the code
LESS = {0x111340: ["r0"], 0x111380: ["r0"], 0x1113C0: ["r0"], 0x111400: ["r0", "r1"], 0x128840: ["r0"], 0x111440: ["r0"], 0x111480: ["r0"], 0x1114C0: ["r0", "r1"],
        0x111500: ["r0"], 0x128C40: ["r0"], 0x111540: ["r0", "r1"], 0x1115C0: ["r0"], 0x128D80: ["r0"]}
# what a function may write of what it gets in r<n>, as distances: none, some, or nobody knows (it keeps the address)
MAY = {(0x110100, 0): range(8), (0x110240, 0): [8], (0x110140, 0): [], (0x110400, 1): range(4), (0x110800, 0): range(8), (0x1102C0, 0): [], (0x110880, 1): range(4),
       (0x110940, 0): None, (0x110940, 1): [], (0x110A80, 1): None}
# a yes or no in al that no adapter makes a whole register (wrong), and one that says so itself
BARE = 0x124700
CASES.append(("a yes or no with something left above it", BARE, "ldr r0, [r0]; cmp r0, #3; movgt r0, #1; movle r0, #0; bx lr", "int F(int *p) { return *p > 3; }",
              "_Bool F(int *p) { return *p > 3; }", "result r0"))
# (0 / 0: which way a not-a-number goes nobody asks, but what is written after it must not hide that it was)
CASES.append(("a number that is written again when a not-a-number is compared", 0x124780, "ldr r1, [r0]; sub r1, r1, #1; str r1, [r0]; ldr r2, [r0, #4]; and r2, r2, #1;"
              "vmov s0, r2; vcvt.f32.s32 s0, s0; vdiv.f32 s0, s0, s0; vldr s1, [r0, #12]; vcmpe.f32 s0, s1; vmrs APSR_nzcv, fpscr; movlo r1, #5; strlo r1, [r0]; bx lr",
              "void F(int *p) { float n = p[1] & 1; p[0] = p[0] - 1; if (!(n / n >= ((float *)p)[3])) p[0] = 5; }",
              "void F(int *p) { float n = p[1] & 1; p[0] = p[0] - 2; if (!(n / n >= ((float *)p)[3])) p[0] = 5; }", "at the end"))
CASES.append(("who asks for it", 0x124740, "push {r4, lr}; mov r4, r0; bl f_124700; cmp r0, #0; movne r1, #1; moveq r1, #2; str r1, [r4, #4]; pop {r4, pc}",
              "int func_00124700(int *); void F(int *p) { p[1] = func_00124700(p) ? 1 : 2; }", "int func_00124700(int *); void F(int *p) { p[1] = func_00124700(p) ? 1 : 3; }", "at the end"))
CASES.append(("a walk through a list whose links lie somewhere inside the objects", 0x124680,
              "push {r4, r5, lr}; ldr r1, [r0, #4]; ldr ip, [r0, #12]; sub r2, r0, ip; sub r3, r1, ip; mov r4, #0; 1: cmp r3, r2; beq 2f; ldr r5, [r3, #0x30]; add r4, r4, r5;"
              "add r1, r3, ip; ldr r1, [r1, #4]; sub r3, r1, ip; b 1b; 2: str r4, [r0, #0x20]; pop {r4, r5, pc}",
              "void F(int *p) { int s = 0; for (int q = p[1] - p[3]; q != (int)p - p[3]; q = *(int *)(q + p[3] + 4) - p[3]) s += *(int *)(q + 0x30); p[8] = s; }",
              "void F(int *p) { int s = 0; for (int q = p[1] - p[3]; q != (int)p - p[3]; q = *(int *)(q + p[3] + 4) - p[3]) s += *(int *)(q + 0x34); p[8] = s; }", "at the end"))
# a condition that never holds
LAST_WAY = 0x124600
CASES.append(("a condition that only looks as if it could go two ways", LAST_WAY, "ldr r1, [r0]; and r1, r1, #3; cmp r1, #4; moveq r1, #9; str r1, [r0, #4]; bx lr",
              "void F(int *p) { p[1] = p[0] & 3; }", "void F(int *p) { p[1] = p[0] & 7; }", "at the end"))
MATCHED = {0x122800, 0x124D00}                                                           # texts that do not come from the converter
ALONE = 0x125AC0                                                                          # the one wrong version that is found where it is called only: its caller is the next case
ODD = {0x122700: "differs (yes or no)", 0x122C00: "no clear run", 0x123BC0: "differs (wide shift)", 0x124380: "no clear run", 0x126400: "no clear run", TWO_STEPS: "no clear run",
       OWN_FIRST: "no clear run", BYTE_LATER: "no clear run", HALVES: "no clear run", BEFORE_CALL: "no clear run", TOO_BIG: "no clear run"}    # what the checker says of the right version, if not "same"
TARGET = {0x120900: "ldr r1, [r0]; add r1, r1, #1; str r1, [r0]; bx lr", 0x120940: "mov r0, r0; mov r0, #1; vldreq s0, [r1]; vldrne s0, [r1]; vstr s0, [r1]; bx lr",
          0x120980: "cmp r0, #0; vldrne s0, [r1]; bgt 1f; blt 1f; vldr s0, [r1, #4]; 1: vstr s0, [r1]; bx lr",         # (what is less than 0 is not 0)
          0x111200: "push {r4, lr}; bl f_110140; b f_111240 + 4", 0x111240: "push {r4, lr}; pop {r4, pc}",             # (the way out that two functions share)
          0x1209E0: "cmp r0, #0; beq 1f; vldr s0, [r1]; 1: vstr s0, [r1]; bx lr",              # (stores what is left in s0)
          0x1209C0: "mov r1, #0", 0x1209C4: "vpush {d0}; add sp, sp, #8; vstr s0, [r0]; bx lr"}                        # (the next function makes room with what it does not need)


def run(cmd, **kw):
    r = subprocess.run(cmd, capture_output=True, text=True, **kw)
    if r.returncode:
        sys.exit("side_by_side_test: %s\n%s" % (" ".join(cmd[:6]), r.stderr))


def program(tmp):
    """the made-up game's program"""
    fns = {**CALLED, **TARGET, APART[0]: APART[1], OPEN[0]: OPEN[1], **{a: x[0] for a, x in {**TWICE, **MOMENTS}.items()}, **{c[1]: c[2] for c in CASES}, 0x130000: "bx lr"}      # (the last one goes on to the end of the program)
    out = [".syntax unified", ".arch armv6k", ".fpu vfpv2", ".arm", ".text"]
    for a in sorted(fns):
        out += [".org 0x%X" % (a - TEXT), "f_%X:" % a, fns[a].replace(";", "\n"), ".ltorg"]
    with open(tmp + "/p.s", "w") as f:
        f.write("\n".join(out) + "\n")
    run(["clang", "--target=armv6k-none-eabi", "-mfloat-abi=hard", "-c", tmp + "/p.s", "-o", tmp + "/p.o"])
    run(["ld.lld", "-Ttext=0x%X" % TEXT, "-e", "0", "-o", tmp + "/p.elf", tmp + "/p.o"])
    run(["llvm-objcopy", "-O", "binary", "-j", ".text", tmp + "/p.elf", tmp + "/p.bin"])
    with open(tmp + "/p.bin", "rb") as f:
        code = f.read()
    return fns, code + bytes(DATA_END - TEXT - len(code))


def tree(tmp, fns, code, which):
    """a checkout as the checker reads it, with the right (3) or the wrong (4) texts"""
    t = tmp + "/tree%d" % which
    for d in ("decomp/src/ghidra_fallback", "decomp/src/src", "native/robust/tools", "build/rom", "build/decomp/ghidra_fallback", "build/decomp/src",
              "build/decomp/shared/include", "build/decomp/obj/ghidra_fallback", "build/decomp/obj/src", "build/nobj/native", "tools"):
        os.makedirs(t + "/" + d)
    for d in ("runtime", "sdk", "core", "framework", "hot", "route", "game", "gameplay", "compilefix"):
        os.makedirs(t + "/native/" + d)
    write = lambda p, x: open(t + "/" + p, "w").write(x if isinstance(x, str) else json.dumps(x))
    write("decomp/eu_usa_map.json", {"%08X" % a: {"eu": "%08X" % a} for a in fns})
    write("native/extra_functions.json", {})
    write("native/returns_this.json", [])
    write("native/albw_native.h", "")
    write("native/robust/tools/livein3.json", {"%08X" % a: {"final": ["r0", "r1"][:1 + (a in MATCHED)]} for a in (*MATCHED, 0x120D80, 0x120DC0)}
          | {"%08X" % a: {"final": l, "amb": ["r1", "r2", "r3"] * (a in (0x111440, 0x111500))} for a, l in LESS.items()})
    write("build/aliases.txt", "")
    texts = {c[1]: re.sub(r"\bF\(", "func_%08X(" % c[1], c[which]) for c in CASES}
    write("build/boolret.s", "".join("  call func_%08X__bool\n  mov%sbl %%al, %%eax\n" % (a, "s" if "signed char func_%08X(" % a in c and "unsigned" not in c else "z")
                                     for a, c in texts.items() if a != BARE and re.search(r"(_Bool|char) func_%08X\(" % a, c)))
    with open(t + "/build/rom/eu_code.bin", "wb") as f:
        f.write(code)
    os.symlink(os.path.join(ROOT, "tools", "indirect_args_scan.py"), t + "/tools/indirect_args_scan.py")
    for l in CALLED_C.strip().split("\n"):                                     # (one a line, the first name in it is its own)
        texts[int(re.search(r"func_([0-9A-F]{8})", l)[1], 16)] = l
    texts.update({0x130000: "void func_00130000(void) { }", **{a: x[1] for a, x in TWICE.items()}, **{a: x[which - 2] for a, x in MOMENTS.items()}})
    assert set(CALLED) - set(texts) == {0x1104E4, 0x1107C0, 0x10E3C4}
    texts.update({0x120900: "void func_00120900(int *p) { *p = *p + 1; }", APART[0]: APART[2], OPEN[0]: OPEN[2]})
    jobs, todo = [], []
    for a, c in sorted(texts.items()):
        rel = ("src" if a in MATCHED else "ghidra_fallback") + "/func_%08X.c" % a
        jobs.append([rel, ["%08X" % a]])
        write("decomp/src/" + rel, c + "\n")
        write("build/decomp/" + rel, c + "\n")
        todo.append(["clang", "--target=i686-linux-gnu", "-c", "-O1", "-w", "-ffunction-sections", "-fwrapv", "-msse2", "-mfpmath=sse", "-ffp-contract=off",
                     "-ftrivial-auto-var-init=zero", "-std=gnu11", "-Wno-error=implicit-function-declaration", t + "/build/decomp/" + rel, "-o",
                     t + "/build/decomp/obj/" + rel + ".final.o"])
    with concurrent.futures.ThreadPoolExecutor(8) as ex:
        list(ex.map(run, todo))
    write("native/gameplay/albw_twice.c", "void func_00110200(int *); void albw_twice(int *p) { func_00110200(p); func_00110200(p); }\n")
    os.makedirs(t + "/build/nobj/native/gameplay")
    run(todo[0][:-3] + [t + "/native/gameplay/albw_twice.c", "-o", t + "/build/nobj/native/gameplay/albw_twice.o"])
    gone = "func_%08X" % CASES[0][1]                                            # a native file that is there no more leaves its object behind, which nobody links
    write("gone.c", "void %s(void) { }\n" % gone)
    run(todo[0][:-3] + [t + "/gone.c", "-o", t + "/build/nobj/native/gameplay/%s.o" % gone])
    write("decomp/jobs.json", jobs)
    write("build/decomp/report.json", {"objects": [t + "/build/decomp/obj/" + r + ".final.o" for r, _ in jobs]})
    return t


def command(t, tmp, k=0, n=1):
    """does the command say what it could not check, and does one known difference hide no other; every nth of these tests from the kth on"""
    import side_by_side
    none, bad = tmp + "/none", 0
    os.makedirs(none, exist_ok=True)
    side_by_side.KNOWN = tmp + "/known.txt"
    with open(none + "/seven.c", "w") as f:
        f.write("int func_00110980(int); void func_00127100(int p) { func_00110980(p); __asm__ volatile(\"movl $7, %%eax\" : : : \"eax\"); }")
    run(["clang", "--target=i686-linux-gnu", "-c", "-O1", "-w", none + "/seven.c", "-o", none + "/seven.o"])
    at = " | at the end \\w+ \\(r0\\+%s\\): game 0000000. ours | a reason"
    some = (
            ("", "00123C40", 1, "ours 00000003"),
            ("00123C40" + at % "4", "00123C40", 1, "ours 00000004"),                                             # the other one is left
            ("00123C40" + at % "[48]", "00123C40", 0, "known, "),
            ("00123C80 | call 0 func_00110240 .* game 00000005 ours 00000007 | a reason", "00123C80", 1, "game 00000006 ours 00000008"),
            ("* | func_00110240 .* argument 2 | a reason", "00123C80", 0, "00123C80 known"),
            ("00124480 | func_00110100 .* argument 1 | a reason", "00124480", 1, "ours 00000006"),                 # its result goes straight to its place
            ("00124480 | func_00110100 .* argument 1|at the end \\w+ \\(r0\\+C\\): | a reason", "00124480", 0, "00124480 known"),
            ("00124500 | calls 0 and 1 the other way round | a reason", "00124500", 0, "00124500 known"),        # a call that ours leaves out
            ("00124580 | at the end .*: game 00000001 ours 00000002 | a reason", "00124580", 0, "00124580 known"),   # more differences than are listed
            ("live 00124500 | calls 0 and 1 the other way round | a reason", "00124500", 1, "00124500 differs"),       # holds on the running game's memory only
            ("00123C40 | at the end | when a == r0 + 4 | a reason", "00123C40", 1, "ours 00000004"), ("00123C40 | at the end | when a - r0 in (4, 8) | a reason", "00123C40", 0, "00123C40 known"),
            ("00127180 | at the end .*r0\\+8 | when 5E-42 < f(w(r0 + 4)) < 6E-42 and abs(f(w(r0 + 4)) - f(0x1000)) < 0.5 | such an input", "00127180", 0, "00127180 known"),
            ("00127180 | at the end .*r0\\+8 | when f(w(r0 + 4)) > 6E-42 | such an input", "00127180", 1, "00127180 differs"),
            ("00123C40 | at the end | when o == g + 2 | a reason", "00123C40", 0, "00123C40 known"), ("00123C40 | at the end | when o == g + 1 | a reason", "00123C40", 1, "ours 00000003"),
            ("00123C40 | at the end | when o == | a reason", "00123C40", "known.txt:1", ""),
            ("001271C0 | ours does not come to an end, before call 0 func_00110200 | a reason", "001271C0", 0, "001271C0 known"),         # what ours does until it is stuck
            ("00127180 | at the end .*r0\\+8 | when w(r0 + 4) == 0x1000 | such an input", "00127180", 0, "00127180 known"),         # what the function began with
            ("00127180 | at the end .*r0\\+8 | when w(r0 + 4) == 0x1001 | such an input", "00127180", 1, "00127180 differs"),
            ("00127180 | at the end .*r0\\+8 | when b(r0 + 5) == 16 and h(w(r0 + 12) + 2) != 0x10000 and r1 != 0xBAD2041 + g | such an input", "00127180", 0, "00127180 known"),
            ("00128640 | ^(\\[edge\\] )?ours comes to the system call 28, which stops the port | a reason", "00128640", 0, "00128640 known"),
            ("00128640 | ^(\\[edge\\] )?ours comes to the system call 29, which stops the port | a reason", "00128640", 1, "the system call 28"),
            ("00125D00 | at the end .*: game 00000001 ours 00000002 | a reason", "00125D00", 1, "ours 00000003"),     # the hundredth
            ("00125D40 | at the end .*: game 00000001 ours 00000002 | a reason", "00125D40", 1, "[shift by 32 or more] at the end"),       # one of another kind
            ("00125D80 | the game calls func_00110240 \\(EU 125D8C\\) | a reason", "00125D80", 1, "the game calls func_00110240 (EU 125D98), ours ends after 1 calls"),
            ("00125D80 | the game calls func_00110240 | a reason", "00125D80", 0, "00125D80 known"),              # calls that ours leaves out have happened all the same
            ("00125DC0 | game func_00110200, ours func_00110240 | a reason", "00125DC0", 1, "ours 00000006"),      # another function in place of one
            ("00125E80 | game func_00110200, ours func_00110240 | a reason", "00125E80", 1, "ours 00000006"),      # and one more before it
            ("00125EC0 | game func_00110200, ours func_00110240 | a reason", "00125EC0", 1, "ours 00000006"),      # and one that is left out before another
            ("00125EC0 | game func_00110200, ours func_00110240 | end | an input that the game has not", "00125EC0", 0, "00125EC0 known"),
            ("00125D80 | the game calls func_00110240 .* after 0 | end | such an input", "00125D80", 0, "00125D80 known"),
            ("00127000 | game func_00110200, ours func_00110240 | a reason", "00127000", 1, "ours 00000009"),      # what ours writes after a call that it makes in place of another
            ("00126E40 | game func_00110200, ours func_00110240 | a reason", "00126E40", 1, "(a local): game 00000000 ours 00000001"),      # the number that that one had left there
            # (its second call comes later after all, with another number: it is not left out)
            ("00126E80 | calls 0 and 1 the other way round|kept before | a reason", "00126E80", 1, "argument 2 (r1): game 00000005 ours 00000007"),
            ("00126EC0 | one more call: func_00110240 | end | such an input", "00126EC0", 1, "game 00000007 ours"),       # what the game wrote before it ended
            ("00126F40 | calls 0 and 1 the other way round | end | such an input", "00126F40", 1, "game 00000007 ours 00000008"),       # before the first of two calls
            ("00126F00 | argument 2 | end | such an input", "00126F00", 1, "game 00000700 ours 00000805"),        # and one byte of which is written again later
            ("00127040 | one more call: func_00110240 | a reason", "00127040", 1, "game 00000007 ours 00000008"),  # and before one that is known to be one too many
            ("00127080 | one more call: func_00110240 | a reason", "00127080", 0, "00127080 known"),
            ("001270C0 | game func_00110200, ours func_00110240 | end | such an input", "001270C0", 1, "game 00000007 ours 00000008"),       # an end is none for what was before
            ("00123C40 | at the end | when o == g + 2", "00123C40", "known.txt:1", ""), ("00123C40 | at the end | end", "00123C40", "known.txt:1", ""),
            ("00123C40 | at the end | when o == g, | a reason", "00123C40", "known.txt:1", ""), ("00123C40 | at the end | when w | a reason", "00123C40", "known.txt:1", ""),
            ("00123C40 | at the end | when o - g | a reason", "00123C40", "known.txt:1", ""), ("00123C40 | at the end | when g == 1 or g in (2) | a reason", "00123C40", "known.txt:1", ""), ("00123C40 | at the end | when o - g in (2, 3) | a reason", "00123C40", 0, "00123C40 known"),
            ("00123C40 | at the end | when o == g.real | a reason", "00123C40", "known.txt:1", ""), ("00123C40 | at the end | when 1 << g | a reason", "00123C40", "known.txt:1", ""),
            ("00123C40" + at % "[48]", "00123C40 --trace 1", 0, "no run differs"), ("", "00123C40 --trace 1", 1, "ours 00000003"),
            ("", "00127100", 0, "00127100 same"), ("", "00127100 --object " + none + "/seven.o", 1, "ours has no result"),                     # what the object that is given leaves
            ("", "%08X" % APART[0], 2, "not tested, or not on all moments: %08X" % APART[0]), ("", "%08X" % OPEN[0], 2, "without names"),
            ("", "00199999", 2, ""), ("", "native/none", 2, ""), ("", "00123C40 --seeds 0", 2, ""),
            ("", "00123C40 --jobs -1", 2, ""), ("", "00123C40 --object " + none + "/x.o", 2, ""), ("", "00123C40 --source " + none, 2, ""), ("", "00123C40 --down 2", 2, "with --live"),
            ("", "00123C40,00123C80 --trace 1", 2, "one function"), ("", "00123C40 --match x", 2, "with --trace"))
    for rules, args, want, says in some[k::n]:
        with open(side_by_side.KNOWN, "w") as f:
            f.write(rules + "\n")
        out = io.StringIO()
        with contextlib.redirect_stdout(out), contextlib.redirect_stderr(out):
            try:
                got = side_by_side.main(args.split() + ["--tree", t, "--cache", tmp + "/cache"])
            except SystemExit as e:
                got = want if isinstance(e.code, str) and str(want) in e.code else e.code
        if got != want or says not in out.getvalue():
            bad += 1
            print("FAIL: side_by_side.py %s with '%s': status %s (not %s)\n%s" % (args, rules, got, want, out.getvalue()[-600:]))
    return bad


# functions for the memory of a running game: (ARM code, our C, the C with a mistake)
ANY, OUTER, INNER, INMOST, SEEN, THREAD, BYTE = 0x126000, 0x126040, 0x126080, 0x1260C0, 0x126100, 0x126140, 0x126180
STOPS, BOTH, ONE, OTHER, FIRST, SECOND, SENDS, WIDE = 0x127200, 0x127240, 0x127280, 0x1272C0, 0x127300, 0x127340, 0x127380, 0x1273C0
LONG, SLOW, GAP, BRINGS, HANDS = 0x127400, 0x127440, 0x127480, 0x1274C0, 0x128800
MOMENTS = {
    ANY: ("str r1, [r0]; bx lr", "void func_00126000(int *p, int v) { *p = v; }", "void func_00126000(int *p, int v) { *p = v == 0x12345678 ? 9 : v; }"),
    OUTER: ("push {r4, lr}; bl f_126080; pop {r4, pc}",) + ("void func_00126080(int *, int); void func_00126040(int *p, int v) { func_00126080(p, v); }",) * 2,
    INNER: ("push {r4, lr}; cmp r1, #0; popeq {r4, pc}; bl f_1260C0; pop {r4, pc}",) + ("void func_001260C0(int *); void func_00126080(int *p, int v) { if (v) func_001260C0(p); }",) * 2,
    INMOST: ("mov r1, #7; str r1, [r0]; bx lr", "void func_001260C0(int *p) { *p = 7; }", "void func_001260C0(int *p) { *p = 8; }"),
    SEEN: ("push {r4, lr}; mov r4, r0; mov r1, #9; str r1, [r0, #4]; bl f_110A40; mov r1, #0; str r1, [r4, #4]; pop {r4, pc}",
           "void func_00110A40(int *); void func_00126100(int *p) { p[1] = 9; func_00110A40(p); p[1] = 0; }", "void func_00110A40(int *); void func_00126100(int *p) { func_00110A40(p); p[1] = 0; }"),
    THREAD: ("mrc p15, #0, r1, c13, c0, #3; str r1, [r0]; bx lr",) + ("unsigned albw_tls(void); void func_00126140(unsigned *p) { *p = albw_tls(); }",) * 2,
    BYTE: ("push {r4, lr}; ldr r2, [r0]; ldrsb r1, [r0, #4]; blx r2; pop {r4, pc}", "typedef int code(); void func_00126180(int *p) { (*(code *)*p)(p, *(signed char *)(p + 1)); }",
           "typedef int code(); void func_00126180(int *p) { (*(code *)*p)(p, *(unsigned char *)(p + 1)); }"),
    HANDS: ("push {r4, lr}; mov r4, r0; ldr r2, [r0]; blx r2; mov r1, #1; str r1, [r4, #12]; pop {r4, pc}", "typedef int code(); void func_00128800(int *p, int v) { (*(code *)*p)(p, v); p[3] = 1; }",
            "typedef int code(); void func_00128800(int *p, int v) { (*(code *)*p)(p); p[3] = 1; }"),
    STOPS: ("mov r1, #7; str r1, [r0]; mov r2, #0x70000000; ldr r3, [r2]; bx lr", "void func_00127200(int *p) { *p = 7; *(volatile int *)0x70000000; }",
            "void func_00127200(int *p) { *(volatile int *)0x70000000; }"),
    BOTH: ("push {r4, lr}; mov r4, r0; str r1, [r0, #4]; bl f_127280; mov r0, r4; bl f_1272C0; pop {r4, pc}",
           "void func_00127280(int *), func_001272C0(int *); void func_00127240(int *p, int v) { p[1] = v; func_00127280(p); func_001272C0(p); }",
           "void func_00127280(int *), func_001272C0(int *); void func_00127240(int *p, int v) { p[1] = v == 0x12345678 ? 9 : v; func_00127280(p); func_001272C0(p); }"),
    ONE: ("mov r1, #1; str r1, [r0]; bx lr",) + ("void func_00127280(int *p) { *p = 1; }",) * 2, OTHER: ("mov r1, #2; str r1, [r0]; bx lr",) + ("void func_001272C0(int *p) { *p = 2; }",) * 2,
    FIRST: ("push {r4, lr}; mov r4, r0; mov r1, #3; bl f_126000; mov r0, r4; ldr r1, =0x12345678; bl f_126000; pop {r4, pc}",)
           + ("void func_00126000(int *, int); void func_00127300(int *p) { func_00126000(p, 3); func_00126000(p, 0x12345678); }",) * 2,
    SECOND: ("push {r4, lr}; mov r4, r0; ldr r1, =0x12345678; bl f_126000; mov r0, r4; mov r1, #3; bl f_126000; pop {r4, pc}",)
            + ("void func_00126000(int *, int); void func_00127340(int *p) { func_00126000(p, 0x12345678); func_00126000(p, 3); }",) * 2,
    SENDS: ("push {r4, lr}; ldr r1, [r0]; bl f_1273C0; pop {r4, pc}", "void func_001273C0(int *, unsigned); void func_00127380(int *p) { func_001273C0(p, p[0] & 255); }",
            "void func_001273C0(int *, unsigned); void func_00127380(int *p) { func_001273C0(p, p[0] & 127); }"),
    WIDE: ("mov r2, #0x20000000; mov r3, #800; 1: ldr ip, [r2]; add r2, r2, #0x10000; subs r3, r3, #1; bne 1b; strb r1, [r0, #8]; bx lr",)
          + ("void func_001273C0(int *p, unsigned v) { for (int i = 0; i < 800; i++) *(volatile int *)(0x20000000 + 0x10000 * i); ((char *)p)[8] = v; }",) * 2,
    LONG: ("mov r3, #17408; 1: subs r3, r3, #1; bne 1b; mov r2, #0x20000000; ldr r2, [r2]; mov r3, #17408; 2: subs r3, r3, #1; bne 2b; str r2, [r0]; bx lr",)
          + ("void func_00127400(int *p) { *p = *(volatile int *)0x20000000; }",) * 2,
    SLOW: ("mov r2, #0x20000000; ldr r2, [r2]; str r2, [r0]; bx lr",)
          + ("void func_00127440(int *p) { for (volatile int i = 0; i < 60000; i++); int v = *(volatile int *)0x20000000; for (volatile int i = 0; i < 60000; i++); *p = v; }",) * 2,
    GAP: ("push {r4, lr}; mov r4, r0; mov r1, #7; str r1, [r0]; bl f_1274C0; ldr r1, =0x20001000; ldr r1, [r1]; str r1, [r4, #4]; pop {r4, pc}",
          "void func_001274C0(int *); void func_00127480(int *p) { *p = 7; func_001274C0(p); p[1] = *(volatile int *)0x20001000; }",
          "void func_001274C0(int *); void func_00127480(int *p) { func_001274C0(p); p[1] = *(volatile int *)0x20001000; }"),
    BRINGS: ("mov r2, #0x20000000; ldr r2, [r2]; str r2, [r0, #8]; bx lr",) + ("void func_001274C0(int *p) { p[2] = *(volatile int *)0x20000000; }",) * 2}


def page(*words):
    return struct.pack("<%dI" % len(words), *words).ljust(4096, b"\0")


def folder(path, names, shots, more=()):
    """A folder as capture.py writes it. shots: [(function, the word at 45000000, what it gets after that address)]; more: other pages that are there"""
    os.makedirs(path)
    with open(path + "/pages.bin", "wb") as f:
        f.write(page(0))
        for _, word, *_ in shots:
            f.write(page(word, 0xF0))
    for n, _ in enumerate(shots):
        with open("%s/%d.map" % (path, n), "wb") as f:
            f.write(b"".join(struct.pack("<2I", a, k) for a, k in ((0x45000000, n + 1), (0x58010000, 0), *((a, 0) for a in more))))
    for name, what in ("names", names), ("shots", [{"func": "%08X" % f, "hit": 1, "stack": [0x08048000, 0x45000000, *some] + [0] * (62 - len(some)), "tls": 0x58010000, "map": "%d.map" % n}
                                                   for n, (f, _, *some) in enumerate(shots)]):
        with open("%s/%s.json" % (path, name), "w") as f:
            json.dump(what, f)
    return path


def walks(t, tmp, wrong, names):
    """Moments of a running game: is every one of them checked, every function that runs in one got to, and is said what could not be checked"""
    import side_by_side
    from sbs import check, live
    d, bad = tmp + "/walks%d/" % wrong, 0
    any_two = folder(d + "any", names, [(ANY, 0, 3), (ANY, 0, 0x12345678)])
    far = folder(d + "far", names, [(ANY, 0, 0x12345678)], [0x20000000 + 0x100000 * i for i in range(20)])
    way_down = folder(d + "way", names, [(OUTER, 0, 0), (OUTER, 0, 1), (OUTER, 0, 0)])
    singles = folder(d + "one", names, [(SEEN, 0), (THREAD, 0), (BYTE, 0x08049001)])
    other = d + "other.o"
    with open(d + "other.c", "w") as f:
        f.write(MOMENTS[ANY][2])
    run(["clang", "--target=i686-linux-gnu", "-c", "-O1", "-w", d + "other.c", "-o", other])

    def say(what, args, want, *says):
        nonlocal bad
        out = io.StringIO()
        with contextlib.redirect_stdout(out), contextlib.redirect_stderr(out):
            try:
                got = side_by_side.main([*args.split(), "--tree", t, "--cache", tmp + "/cache", "--jobs", "1"])
            except SystemExit as e:
                got = e.code
        if got != want or any(x not in out.getvalue() for x in says):
            bad += 1
            print("FAIL: %s: status %s (not %d)\n%s" % (what, got, want, out.getvalue()[-900:]))
    say("the second of two moments", "%08X --live %s" % (ANY, any_two), wrong, *["any:1"] * wrong)
    say("a page behind 20 others", "%08X --live %s" % (ANY, far), wrong)
    # (one that looks at 800 places of the game's memory: the first run has to bring them in, which is nothing that the function did)
    say("a function that reads far and wide", "%08X --live %s --down 1 -v" % (SENDS, folder(d + "wide", names, [(SENDS, 0x123456F8)], [0x20000000 + 0x10000 * i for i in range(800)])), wrong,
        "001273C0 same", *["argument 2 (r1)"] * wrong or ["00127380 same"])
    say("a function that only one of three moments gets to", "%08X --live %s --down 2" % (OUTER, way_down), wrong, "3 functions", *["at way:1>00126040.0>00126080.0"] * wrong)
    say("a page that ours has not used yet", "%08X --live %s --budget 1" % (SEEN, singles), wrong, *["reads 45000004 (r0+4): game 00000009"] * wrong)
    say("the thread's block", "%08X --live %s" % (THREAD, singles), 0, "same")
    say("where the upper bits differ", "%08X --live %s" % (BYTE, singles), wrong, *["differs (upper bits)", "at one:2"] * wrong)
    say("the same, shown in full", "%08X --live %s --at one:2 --trace 1" % (BYTE, singles), wrong, *["(upper bits)"] * wrong)
    say("an argument that is only handed on at a call through a pointer, which is known there", "%08X --live %s" % (HANDS, folder(d + "hands", names, [(HANDS, 0x08049002, 6)])), wrong, *["func_00110240", "argument 2 (r1)"] * wrong)
    say("a number kept before a place that is none, where ours has kept nothing", "%08X --live %s" % (STOPS, folder(d + "stops", names, [(STOPS, 0)])), wrong, *["game 00000007"] * wrong)
    # (a function called reads the page before that place: the memory comes in blocks, but a gap in one is a gap)
    say("a place that is none, beside a page that is there", "%08X --live %s" % (GAP, folder(d + "gap", names, [(GAP, 0)], [0x20000000])), wrong, *["game 00000007"] * wrong)
    # a checker that ends once, at the second function that a moment gets to: that place is tried again, and no other takes its share
    real = check.Checker.check
    for u, dies, words in (BOTH, OTHER, (0x12345678, 3)), (BOTH, OTHER, (3, 0x12345678)), (FIRST, ANY, (0,)), (SECOND, ANY, (0,)):
        fails, seen = "%sdies%X%X" % (d, u, words[0]), []

        def ends(self, usa, *a):
            seen.append(usa)
            if usa == dies and (dies == OTHER or seen.count(ANY) == 2) and not os.path.exists(fails):
                open(fails, "w").close()
                os._exit(3)
            return real(self, usa, *a)
        check.Checker.check = ends
        say("a checker that ends on the way down from %X" % u, "%08X --live %s --down 2" % (u, folder("%sdown%X%X" % (d, u, words[0]), names, [(u, 0, v) for v in words])), wrong)
    check.Checker.check = real
    # and one that ends again before it gets back to that place
    below = live.below

    def ends(self, usa, *a):
        if usa == INMOST and not os.path.exists(d + "check"):
            open(d + "check", "w").close()
            os._exit(3)
        return real(self, usa, *a)

    def goes(c, u, *a):
        if os.path.exists(d + "check") and not os.path.exists(d + "below"):
            open(d + "below", "w").close()
            os._exit(3)
        return below(c, u, *a)
    check.Checker.check, live.below = ends, goes
    say("a checker that ends on the way down, and then once more before it is there again", "%08X --live %s --down 1" % (OUTER, folder(d + "again", names, [(OUTER, 0, 1)])), wrong,
        *["at again:0>00126040.0>00126080.0"] * wrong)
    check.Checker.check, live.below = real, below
    # what cannot be tested on any moment, one without its memory, and one with memory where the checker has its own
    for u, says in (APART[0], "3DS gives in registers"), (OPEN[0], "without names"):
        say("a function that cannot be tested, on two moments", "%08X --live %s" % (u, folder("%scannot%X" % (d, u), names, [(u, 0, 1), (u, 0, 2)])), 2, says)
    gone = folder(d + "gone", names, [(ANY, 0, 3)] * 3)
    os.remove(gone + "/1.map")
    say("a moment without its memory", "%08X --live %s" % (ANY, gone), 2, "this moment was not tested: gone:1")
    say("memory where the checker has its own", "%08X --live %s" % (ANY, folder(d + "same", names, [(ANY, 0, 3)], [0x10001000])), 2, "it has memory at 10001000")
    say("two folders of one name", "%08X --live %s,%s" % (ANY, any_two, folder(d + "x/any", names, [(ANY, 0, 3)])), 2, "two folders with the name any")
    if not wrong:
        say("the object given", "%08X --live %s --object %s" % (ANY, any_two, other), 1)
        # a checker that ends at the second moment: once, and every time
        real = check.Checker.check
        for often, want, says in (1, 0, "00126000 same"), (99, 2, "this moment was not tested: any:1"):
            fails = d + "fails%d" % often
            os.makedirs(fails)

            def ends(self, usa, *a):
                if live.way(self.t.live[usa][0]) == "any:1" and len(os.listdir(fails)) < often:
                    open(fails + "/%d" % len(os.listdir(fails)), "w").close()
                    os._exit(3)
                return real(self, usa, *a)
            check.Checker.check = ends
            say("a checker that ends %d times" % often, "%08X --live %s" % (ANY, any_two), want, says)
        check.Checker.check = real
        # a float that looks like an address of the port is none; a word is taken for one
        s = check.Session(t, tmp + "/cache", jobs=1, log=lambda *a: None, folder=folder(d + "looks", names, [(ANY, 0, 0x30100010, 0x30100010)]))
        sig = lambda kind: {"sret": False, "p": [["i", "", 0, 1, False, 0, ["r0"]], [kind, "", 0, 1, False, 4, ["s0" if kind == "f" else "r1"]]]}
        regs, floats, _ = s.moments[ANY][0]().entry(ANY, sig("f"))
        if (floats[0], s.moments[ANY][0]().entry(ANY, sig("i"))[0][1]) != (0x30100010, 0x6FF010):
            bad += 1
            print("FAIL: a float that looks like an address: %X" % floats[0])
        # a page that is used for the first time does not give the code more time, on neither side
        s = check.Session(t, tmp + "/cache", jobs=1, log=lambda *a: None, folder=folder(d + "long", names, [(LONG, 0), (SLOW, 0)], [0x20000000]))
        for u, side in (LONG, "the game's side"), (SLOW, "ours"):
            c = check.Checker(s.t, s.worlds)
            (f, entry, sig, _), m = c.prepare(u), s.moments[u][0]()
            c.usa, got = u, []
            c.explore(f, sig, None)
            for cpu in c.game, c.ours:
                cpu.seed(m)
            for _ in range(2):
                run_ = c.game.run(f, m.entry(u, sig), {}, (), False)
                c.now = run_, m.entry(u, sig), ()
                got.append(run_.status if u == LONG else c.side(entry, sig, run_, c.now[1], False)[0])
                c.game.restore()
            if got[0] != got[1] or got[0] == "ok":
                bad += 1
                print("FAIL: %s with a page that is used for the first time: %s, and then %s" % (side, *got))
    return bad


def taken(d):
    """Does a folder of capture.py stay whole when one that wrote into it was stopped half-way? (Apart from the others: an ordinary user may not read the
    memory of a process that has made an emulator, engine.no_dumps. capture.py makes none)"""
    from sbs import capture, live
    raw = ctypes.create_string_buffer(3 * 4096)
    at = ctypes.addressof(raw) + 4095 & -4096
    real, capture.names = capture.names, lambda program: {}

    def take(byte, close=True):
        ctypes.memset(at, byte, 4096)
        t = capture.Taker(os.getpid(), d)
        t.spaces = lambda: [(at, at + 4096)]
        t.shots_at = at
        t.take("%08X" % ANY, 1, at, 0)
        t.close() if close else t.pages.close()
    try:
        take(1)
        take(2, False)
        take(3)
    finally:
        capture.names = real
    with open(d + "/shots.json") as f:
        n = len(json.load(f))
    size = os.path.getsize(d + "/pages.bin")
    with open(d + "/pages.bin", "rb") as f:
        last = f.read()[-1]
    short = 0
    with open(d + "/pages.bin", "ab") as f:
        f.truncate(4096)
    try:
        s = live.Store(d)
        s.pages(s.shots[1])
    except ValueError:
        short = 1
    if (n, size, last, short) != (2, 8192, 3, 1):
        print("FAIL: a folder with moments after one was stopped half-way: %d moments, %d bytes, the last page %d; one without its pages: %s" % (n, size, last, short))
        return 1
    return 0


def moment(t, tmp, wrong):
    """The same on memory of a running game that is made up here as well: an object at 45000000 with addresses as the port has them, of a word of the
    game's data, of a function and of another object. Are they followed, and the function called from there checked as well (--down)? And does a local
    whose address a function hands on go along with it?"""
    import side_by_side
    from sbs import capture, check, live
    d = tmp + "/live%d" % wrong
    os.makedirs(d)
    with open(d + "/x.s", "w") as f:
        f.write('.section .albw_ro,"a"\n.long func_00110200\n.section .albw_rw,"aw"\n.zero 64\n.section .albw_zi,"aw",@nobits\n.zero 64\n.text\nnop\n.globl func_00110200\n'
                '.type func_00110200,@function\nfunc_00110200: ret\n.globl func_00110240\n.type func_00110240,@function\nfunc_00110240: ret\n')
    run(["clang", "--target=i686-linux-gnu", "-c", d + "/x.s", "-o", d + "/x.o"])
    run(["ld.lld", "-m", "elf_i386", "-Ttext=0x8049000", "--section-start=.albw_ro=0x30000000", "--section-start=.albw_rw=0x30100000", "--section-start=.albw_zi=0x30200000",
         "-e", "0", "-o", d + "/albw", d + "/x.o"])
    names = capture.names(d + "/albw")
    with open(d + "/names.json", "w") as f:
        json.dump(names, f)
    data = {0x30100000: page(0, 0, 0, 0, 77), 0x45000000: page(0x30100010, 0x08049001, 0x45001020, 5), 0x45001000: bytes(32) + page(41)[:-32], 0x58010000: page(0)}
    with open(d + "/pages.bin", "wb") as f:
        f.write(b"".join(data.values()))
    with open(d + "/m.map", "wb") as f:
        f.write(b"".join(struct.pack("<2I", a, k) for k, a in enumerate(data)))
    with open(d + "/shots.json", "w") as f:
        json.dump([{"func": "%08X" % a, "hit": 1, "stack": [0x08048000, 0x45000000] + [0] * 62, "tls": 0x58010000, "map": "m.map"} for a in (LIVE, 0x120400, 0x124500, TEXT_OF_ITS_OWN)], f)
    out = io.StringIO()
    with contextlib.redirect_stdout(out), contextlib.redirect_stderr(out):
        got = side_by_side.main(["%08X,00120400" % LIVE, "--live", d, "--down", "1", "--tree", t, "--cache", tmp + "/cache", "--jobs", "1"])
    says = ["at the end 4500000C (r0+C): game 0000004D ours 006FF010 (before 00000005)", "\n        at live1:0\n"] if wrong else ["4 functions", "00110200 same", "00110140 same"]
    if got != wrong or any(x not in out.getvalue() for x in says):
        print("FAIL: on the memory of a running game%s: status %d\n%s" % (" with a mistake" * wrong, got, out.getvalue()[-900:]))
        return 1
    s = check.Session(t, tmp + "/cache", jobs=1, log=lambda *a: None, folder=d)
    c = check.Checker(s.t, s.worlds)
    (to, m), = live.below(c, 0x120400, s.moments[0x120400][0](), lambda u, n: True)
    at, way = m.given[0][0], live.way(m)
    u, same = live.go(c, s.moments, way)
    with contextlib.redirect_stdout(out), contextlib.redirect_stderr(out):
        got = side_by_side.main(["%08X" % to, "--live", d, "--at", way, "--tree", t, "--cache", tmp + "/cache", "--jobs", "1"])
    if way != "live%d:1>00120400.0" % wrong or (u, same.given, same.over) != (to, m.given, m.over) or got:
        print("FAIL: back to %s: %08X, status %d\n%s" % (way, u, got, out.getvalue()[-600:]))
        return 1
    for n, (which, called) in enumerate(live.below(c, 0x124500, s.moments[0x124500][0](), lambda u, n: True)):
        if live.way(called) != "live%d:2>00124500.%d" % (wrong, n) or live.go(c, s.moments, live.way(called))[0] != which:
            print("FAIL: %s does not lead to call %d" % (live.way(called), n))
            return 1
    (_, first), (_, later) = live.below(c, TEXT_OF_ITS_OWN, s.moments[TEXT_OF_ITS_OWN][0](), lambda u, n: True)
    text = first.given[0][1]
    if c.g.code[text - TEXT:text - TEXT + 5] != b"text\0" or later.page(0x45000000)[:4] != struct.pack("<I", text):
        print("FAIL: the address of a text in its caller's code: %08X" % text)
        return 1
    whole, alone = c.g.fn(0x110340), live.extent(c, 0x110340)
    if alone.end != 0x110344 or whole.end == 0x110344 or [len(c.sites.graph(f).ops) > 1 for f in (whole, alone, whole)] != [True, False, True]:
        print("FAIL: a function that runs on into another one is that alone, for the calls it makes, and both are kept apart")
        return 1
    if to != 0x110140 or not live.FRAMES <= at < live.FRAMES + 0x4000000 or m.page(at & -4096)[at & 4095:][:12] != struct.pack("<3I", 0x6FF010, 0x110200, 0x45001020):
        print("FAIL: a local that a call gets on the memory of a running game: %X at %X" % (to, at))
        return 1
    return walks(t, tmp, wrong, names)


# differences as the report has them that no line of known.txt may explain, whatever its function: a line has to say where, or what about the two numbers. (Behind
# a "[shift by 32 or more]" it may take all: that says already which runs it is about, those in which a count is one that the game has not)
ANYTHING = ("ours does not come to an end", "ours stops on purpose", "ours stops on purpose, behind call 2 func_00123498 (EU 3ABC00), before call 3 func_00123458 (EU 3ABC04)", "ours uses 00000000, where nothing is", "ours uses 12345678, where nothing is, before call 3 func_00123458 (EU 3ABC04)", "ours writes past a local", "ours writes past a local, behind call 3 func_00123458 (EU 3ABC04)",
            "ours has no result; the game gives r0 = 00000001, and 3 of 3 callers read it", "ours makes one more call: func_00123458 (r0 = 45001000)", "the game calls func_00123458 (EU 3ABC04), ours ends after 1 calls",
            "call 1 (EU 3ABC04): game func_00123458, ours func_00123498", "calls 1 and 2 the other way round: the game calls func_00123458 (EU 3ABC04), then func_00123498 (EU 3ABC14)",
            "call 1 func_00123458 (EU 3ABC04) argument 2 (r1): game 00000006 ours 00000004", "call 1 func_00123458 (EU 3ABC04) reads 45001044 (r0+44): game 00000007 ours 00000008",
            "call 1 through a pointer (EU 3ABC04): r1 = 00000006 is not among ours (45001000 00000004)", "call 1 func_00123458 (EU 3ABC04) reads 7FE2FF44 (a local): game 00000007 ours 00000008",
            "at the end 4500100C (r0+C): game 00000007 ours 00000008 (before 00000000)", "at the end 45001344: game 00000007 ours 00000008 (before 00000000)",
            "kept before the game's run goes astray 45001344: game 00000007 ours 00000008")


# and none for every function at once (a line for one function may: the game's code of it has the same one)
EVERYWHERE = tuple("ours comes to the system call %X, which stops the port%s" % (n, where) for n in range(256) for where in ("", ", before call 3 func_00123458 (EU 3ABC04)"))


class Beginning:
    """something that a function may begin with, for the conditions of known.txt: usual words in its registers and wherever it looks, others for each n"""

    def __init__(self, n):
        word = lambda *where: random.Random("%s %s" % (n, where)).choice((0, 1, 2, 7, 0x100, 0x10004010, 0x3F800000, 0xFFFFFFFF))
        byte = lambda a: word(a & ~3) >> 8 * (a & 3) & 255
        self.names = {"%s%d" % (k, i): word(k, i) for k in "rsk" for i in range(16)}
        self.names.update({k: lambda a, size=size: sum(byte(a + i) << 8 * i for i in range(size)) for k, size in (("w", 4), ("h", 2), ("b", 1))})


def known_lines(path=None):
    """Is every line of tools/sbs/known.txt about something: how many are not. One with a condition on what the function began with may fit any difference, but not whatever that is"""
    import side_by_side
    starts, bad, calls = [Beginning(n) for n in range(300)], 0, {}
    with open(path or side_by_side.KNOWN) as f:                                # the calls that the lines name, as the report has them
        for l in f:
            for u in re.findall(r"[0-9A-F]{8}", l.split("|")[0]) if "|" in l and l[0] != "#" else ():
                calls.setdefault(int(u, 16), set()).update(re.sub(r"\\", "", c) for c in re.findall(r"func_[0-9A-F]{8} \\\(EU [0-9A-F]+\\\)", l.split("|", 1)[1]))
    for live in (False, True):
        for u, rules in side_by_side.known(path or side_by_side.KNOWN, live).items():
            for says, why, _ in rules:
                fits = lambda t: says(t) or all(says(t, s) for s in starts)
                loose = [t for t in (ANYTHING if u else ANYTHING + EVERYWHERE) for mark in ("", "[edge] ", "[wild] ", "[yes or no] ") if fits(mark + t)]
                # (two answers, and another one than the game's)
                some = [t for t in ("result r0: game 00000001 ours 00000000", "result r0: game 00000000 ours 00000001", "result r0: game 00000000 ours 00123456") if fits(t)]
                loose += some if len(some) > 1 else []
                # (a local that a call reads: whichever it is, and another number there, which has the same lower half)
                for c in sorted(calls.get(int(u, 16), ()) if u else ()):
                    for g, o in (("3F800000", "40000000"), ("3F80FFFF", "4000FFFF")):
                        some = ["call 1 %s reads 7FE2FF%s (a local): game %s ours %s" % (c, a, g, o) for a in ("24", "84")]
                        loose += some if all(map(fits, some)) else []
                if loose:
                    bad += 1
                    if not path:
                        print("FAIL: known.txt, %s: '%s' would also explain: %s" % (u or "*", why[:60], loose[0]))
    return bad


def again(t, tmp):
    """are signatures read again when a header has changed, and when a source could not be compiled before"""
    from sbs import signatures
    rel, seen = "build/decomp/ghidra_fallback/func_00120000.c", []
    head, src = t + "/native/albw_native.h", t + "/" + rel
    for h, c in (("typedef int num;\n", "void func_00120000(num p) { }\n"), ("typedef float num;\n", None), ("typedef float num;\n", "#include \"new.h\"\n"), (None, None)):
        for p, x in ((head, h), (src, c)):
            if x is not None:
                with open(p, "w") as f:
                    f.write(x)
        if h is None:
            with open(os.path.dirname(src) + "/new.h", "w") as f:
                f.write("void func_00120000(short p) { }\n")
        sig = signatures.load(t, tmp + "/again.json", 2, [src]).get(rel, {})
        seen.append([(p[0], p[2]) for p in sig["func_00120000"]["p"]] if sig else None)
    ok = seen == [[("i", 0)], [("f", 0)], None, [("i", 2)]]
    if not ok:
        print("FAIL: signatures after changes: %s" % seen)
    return ok


def other_program(t, tmp):
    """what is known of the callers belongs to the program: with another one, in which who asks for SAYS_TWO keeps the answer, that has to be 2 again"""
    import side_by_side
    out, got = io.StringIO(), []
    for word in (0x13A01001, 0x11A01000):                                      # movne r1, #1; movne r1, r0
        with open(t + "/build/rom/eu_code.bin", "r+b") as f:
            f.seek(0x125640 + 16 - TEXT)
            f.write(struct.pack("<I", word))
        with contextlib.redirect_stdout(out), contextlib.redirect_stderr(out):
            got.append(side_by_side.main(["%08X" % SAYS_TWO, "--tree", t, "--cache", tmp + "/cache"]))
    if got != [0, 1]:
        print("FAIL: what is known of the callers is that of another program: %s\n%s" % (got, out.getvalue()[-600:]))
    return got != [0, 1]


def cases(t, tmp, fns, which):
    """all functions, right (3) or with their mistakes (4), and what one of them leaves behind"""
    from sbs import check, gamecpu, pccpu, program, reading, world
    bad = 0
    s = check.Session(t, tmp + "/cache", seeds=3, log=lambda *a: None, more=2)
    res = s.check([c[1] for c in CASES] + [APART[0]], budget=60)
    if "3DS gives in registers" not in res["%08X" % APART[0]].get("untested", ""):
        sys.exit("FAIL: a structure of one word as the result: %s" % res["%08X" % APART[0]])
    if which == 3 and "round" not in res["%08X" % MOVED]["soft"]:
        sys.exit("FAIL: a product that is another in the last bit was not seen")
    hidden = check.grade(res["%08X" % UNSET[1]])
    s.t.fill([UNSET[1]], 1)
    res.update(s.check([UNSET[1]], budget=60))
    if hidden != "same":
        bad += 1
        print("FAIL %s: %s without --unset" % (UNSET[0], hidden))
    c = check.Checker(s.t, s.worlds)
    for name, a, *_ in CASES:                                          # what one function leaves behind would mislead the next
        c.check(a, 5)
        c.forget()
        if any(bytes(x).strip(b"\0") for x in (c.game.e.index, c.game.e.fload, c.game.e.count, c.game.e.writes, c.game.e.does)):
            sys.exit("FAIL %s: marks of its instructions are left" % name)
        if any(bytes(cpu.uc.mem_read(at, 0x4000)).strip(b"\0") for cpu, at in ((c.game, gamecpu.COPIES), (c.ours, c.ours.code), (c.ours, c.ours.data))):
            sys.exit("FAIL %s: some of its code is left, which a jump to nowhere could get to" % name)
        for cpu in (c.game, c.ours):
            if any(bytes(cpu.uc.mem_read(at, n)) != cpu.world.region(at, n) for at, n in cpu.world.regions):
                sys.exit("FAIL %s: something that it wrote is left" % name)
    c.maybe, c.jumps, c.again = [], [], False                          # (and what a made-up result of a call puts into an object)
    f, _, sig, _ = c.prepare(STUCK)
    c.game.run(f, c.inputs(c.game.world, STUCK, STUCK, sig), {("w", (STUCK + 20, 0), world.HEAP + 0x5040): 7}, (), False)
    c.game.restore()
    c.forget()
    if bytes(c.game.uc.mem_read(world.HEAP + 0x5000, 0x1000)) != c.game.world.page(world.HEAP + 0x5000):
        sys.exit("FAIL: what a call should have left is still there")
    start = check.Start(c.g, c.game.world, c.game.run(f, c.inputs(c.game.world, STUCK, STUCK, sig), {}, (), False), c.inputs(c.game.world, STUCK, STUCK, sig))
    c.game.restore()
    if start.read(0x110100, 4) != c.g.word(0x110100):
        sys.exit("FAIL: what a condition reads of the program is not what the program has")
    a = world.HEAP + 0x5040                                            # (what ours has written goes on top of what the run began with, not of the made-up memory as it was)
    c.now = c.game.run(f, c.inputs(c.game.world, STUCK, STUCK, sig), {("m", a, 4): 0x12345678}, (), False), c.inputs(c.game.world, STUCK, STUCK, sig), ()
    c.ours.e.begin()
    c.ours.given = [(a + 1, b"\x07", 0)]
    had = c.held({a})
    c.game.restore()
    if had != {a: [(0x12340778, {1})]}:
        sys.exit("FAIL: what a word was after a write to one of its bytes: %s" % had)
    sets = [c.g.sets(a) for a in (0x110F80, 0x110F00, 0x110200, 0x110E40)]
    if sets != [program.ANY_REGISTER, 3, 2, 1 << 17]:
        sys.exit("FAIL: which registers a call may write: %s" % ["%X" % x for x in sets])
    some = [c.sites.gives(c.g.fn(0x110B00), n) for n in (0, 3)]        # (what is known at the end of one's depth is not all)
    two = [c.sites.args(c.g.fn(0x125A80), 0x125A88, named) for named in (False, True)]
    after = [sorted(reading.After(c.g).look(a - TEXT >> 2)[0]) for a in (0x1256CC, 0x1255D0, 0x120940)]
    if c.sites.taken(0x121080, "r1") != (0, 1) or c.sites.taken(0x125AC0, "r1") or c.sites.taken(0x121080, "r0"):
        sys.exit("FAIL: what the callers can give: %s" % (c.sites.taken(0x121080, "r1"),))
    if some != [None, (-128, 127)] or two != [["r0"], ["r0", "r1"]] or NAMED not in c.g.pointed() or SAYS_TWO in c.g.pointed() or after != [[0, 7, 8], [2], [1]]:
        sys.exit("FAIL: what is kept of the code: %s, %s, whom a table names, or what is read behind a call: %s" % (some, two, after))
    c.g.part(0x110244)                                                 # (as the check of a function does that jumps there)
    c.prepare(0x1283C0, None, (), (0x111280,))
    c.forget()
    # where one ends for the text that calls the next one; code without a name, and code that has got one since; what a function takes with code of another one inside
    some = [(c.g.fn(0x127F00, {0x127F04}).end, c.g.fn(0x127F00).end), 0x110184 in c.g.end, c.g.sets(0x111080), c.g.sets(0x111300), c.takes]
    if some != [(0x127F04, 0x127F40), True, 5, program.ANY_REGISTER, {"s0"}]:
        sys.exit("FAIL: what is known of a function depends on who has asked before: %s" % some)
    for order in ((0x111000, 0x111040), (0x111040, 0x111000)):         # (two that jump to each other)
        a = reading.After(c.g)
        some = {t: a.takes(t) for t in order}
        if some != {0x111000: [0, 1, 3], 0x111040: [0, 1, 3]}:
            sys.exit("FAIL: what two functions that jump to each other take: %s" % some)
    some = [c.sites.comes_from(c.g.fn(a), 0x120904, 1) for a in (0x110200, 0x120900)]                          # (asked of another function first: it knows nothing of it)
    if some != [[], [("load", 0x120900, 0)]]:
        sys.exit("FAIL: where a register comes from depends on who has asked before: %s" % some)
    was, some = reading.NOT_SET, []                                    # (a number that a function reads without having set it is no result of the one before)
    for reading.NOT_SET in ({}, {0x1209E4: 2}):
        some.append(2 in reading.After(c.g).look(0x1209E0 - TEXT >> 2)[0])
    reading.NOT_SET = was
    c.g.part(0x111244)
    some += [sorted(reading.After(c.g).look(a - TEXT >> 2)[0]) for a in (0x120980, 0x1209C0)] + [2 in reading.After(c.g).look(0x111208 - TEXT >> 2)[1]]
    if some != [True, False, [0, 1, 8], [0, 2, 7, 8], True]:
        sys.exit("FAIL: what is read behind a call: %s" % some)
    some = [reading.uses(x)[:2] for x in (0xEEB80BC0, 0xEEB70AC0, 0xEEBD0BC0, 0xEEB70BC0)]                    # (vcvt: d0 of s0, two kinds; s0 of d0)
    if some != [([2], [2, 3])] * 2 + [([2, 3], [2])] * 2:
        sys.exit("FAIL: which registers a conversion between a double and a single one reads and writes: %s" % some)
    for (a, n), want in MAY.items():
        got = c.game.may_write(a, n)
        if got != (None if want is None else frozenset(want)):
            sys.exit("FAIL: %X may write %s of what it gets in r%d, not %s" % (a, got if got is None else sorted(got), n, want))
    seed, used, s.t.seeds = c.game.seed, [], 1
    c.game.seed = lambda w: used.append(w.seed) or seed(w)
    for a, n in (CASES[0][1], 1), (LAST_WAY, 3):                       # further made-up memories only while there are ways to see, two for nothing
        used.clear()
        c.check(a, 60)
        c.forget()
        if sorted(set(used)) != list(range(n)):
            sys.exit("FAIL: memories %s for %X, not %d" % (used, a, n))
    c.game.seed, s.t.seeds = seed, 3
    e = c.game.e                                                       # a run may write to any number of pages, and the next one knows nothing of them
    e.begin()
    e.z.quiet = 1
    for n in range(9000):
        e.hk.hk_write(None, 0, ctypes.c_uint64(n << 12), 4, ctypes.c_int64(0), ctypes.byref(e.z))
    many, e.z.quiet = len(e.written()), 0
    e.begin()
    if many != 9000 or any(e.pagemap):
        sys.exit("FAIL: %d of 9000 pages that were written, or some of them are left" % many)
    for cpu in (c.game, c.ours):                                       # (so would what a run wrote over its caller's locals)
        places = cpu.own_stack[1] + 0x100, gamecpu.RET + 0xF40, world.HEAP + 0x40
        before = [bytes(cpu.uc.mem_read(a, 4)) for a in places]
        for a in places:
            cpu.patch(a, 4, 0x12345678)
        cpu.restore()
        if [bytes(cpu.uc.mem_read(a, 4)) for a in places] != before:
            sys.exit("FAIL: something that a run wrote is left")
    for tiny in (True, False):                                         # a tiny number that ours only moves; not-a-numbers of both processors
        c.ours.tiny = tiny
        got = [c.ours.same(*q) for q in ((12, 0, 0, 6), (12, 0, 0, 2), (0x7FC00000, 0xFFFFFFFF, 0, 1), (0x7FC00000, 0xFFFFFFFF, 0, 2), (0x7FC00000, 0xFFFFFFFF))]
        if got != ["tiny" if tiny else None, None, "nan", None, None]:
            sys.exit("FAIL: tiny numbers or not-a-numbers")
    c.ours.uc.mem_write(pccpu.STUBS + 0x200, b"left")                  # (and a vector that a called function gave back)
    c.check(CASES[0][1], 1)
    if bytes(c.ours.uc.mem_read(pccpu.STUBS + 0x200, 4)) == b"left":
        sys.exit("FAIL: the vector of an earlier call is left")
    for name, a, *_, says in CASES:
        r = res["%08X" % a]
        g = check.grade(r)
        ok = g == ODD.get(a, "same") if which == 3 else g == "same" if a == ALONE else g == "differs" and any(says in w for w in r["why"])
        if not ok:
            bad += 1
            print("FAIL %s, %s: %s %s" % (name, "right" if which == 3 else "with the mistake", g, r.get("untested") or r["why"][:3] or r["part"]))
    return bad


def parts(tmp, fns, trees):
    """[(name, a part of the test, which gives the number of its failures)]: they can run at the same time, each has a folder of its own"""
    def part(name, which, test, copy=False):
        def go():
            d = tmp + "/" + name
            shutil.copytree(tmp + "/cache%d" % which, d + "/cache")
            return test(shutil.copytree(trees[which], d + "/tree%d" % which, symlinks=True) if copy else trees[which], d)
        return name, go
    return ([part("cases%d" % w, w, lambda t, d, w=w: cases(t, d, fns, w)) for w in (4, 3)] + [part("moments%d" % w, w, lambda t, d, w=w: moment(t, d, w - 3)) for w in (3, 4)]
            + [part("command%d" % k, 4, lambda t, d, k=k: command(t, d, k, 3)) for k in range(3)]
            + [part("again", 4, lambda t, d: not again(t, d), True), part("other", 3, other_program, True), part("taken", 4, lambda t, d: taken(d + "/live"))])


def made(tmp):
    """(the functions of the made-up game, {3 | 4: its checkout with the right or the wrong texts}), what the checker reads from it is in tmp/cache3 and tmp/cache4"""
    from sbs import check
    fns, code = program(tmp)
    with concurrent.futures.ThreadPoolExecutor(2) as ex:
        trees = dict(zip((3, 4), ex.map(lambda w: tree(tmp, fns, code, w), (3, 4))))
    for w, t in trees.items():
        check.Session(t, tmp + "/cache%d" % w, log=lambda *a: None)
    return fns, trees


def together(some):
    """how many of these parts fail, each in a process of its own"""
    ctx, todo, running, bad = multiprocessing.get_context("fork"), list(some), [], 0
    while todo or running:
        while todo and len(running) < max(2, os.cpu_count() or 2):
            name, go = todo.pop(0)
            q = ctx.Process(target=lambda go=go: sys.exit(int(bool(go()))))
            sys.stdout.flush()
            q.start()
            running.append((name, q))
        multiprocessing.connection.wait([q.sentinel for _, q in running])
        for name, q in [x for x in running if not x[1].is_alive()]:
            q.join()
            running.remove((name, q))
            if q.exitcode:
                bad += 1
                print("FAIL: %s%s" % (name, " ended with %d" % q.exitcode if q.exitcode != 1 else ""))
    return bad


def main():
    try:
        import capstone  # noqa: F401
        import unicorn  # noqa: F401
    except ImportError as e:
        print("side_by_side_test: skipped (%s; pip install unicorn capstone)" % e)
        return int(os.environ.get("ALBW_SBS_REQUIRED") == "1")
    from sbs import pccpu
    pccpu.EXACT["albw_exact"] = 0x110100
    bad = known_lines()
    with tempfile.TemporaryDirectory(prefix="sbs_test.") as tmp:
        for line, want in [(".*", 1), (".* | when r0 >= 0", 1), (".* | when w(r0 + 0x20) == 0", 0), (".* | when o == g|3", 0), (".* | when o != g and r1 >= 0", 1), (".* | when w(r0) & 255 == b(r0)", 1),
                           (".* | when h(r0 + 2) << 16 == w(r0) & 0xFFFF0000", 1), ("at the end \\w+ \\(r0\\+C\\)", 1), ("system call 28", 0), ("* | system call 28", 1), ("* | system call 23, ", 1),
                           ("* | system call 7F, which stops the port, before call 3", 1), ("* | system call 100", 0),
                           ("func_00110200 \\(EU 123C44\\) reads \\w+ \\(a local\\): game \\w{4}(\\w{4}) ours \\w{4}\\1$", 1), ("func_00110200 \\(EU 123C44\\) reads \\w+ \\(a local\\): game \\w{4}FFFF ours", 1),
                           ("func_00110200 \\(EU 123C44\\) reads 7FE2FF84 \\(a local\\): game \\w{4}(\\w{4}) ours \\w{4}\\1$", 0)]:
            with open(tmp + "/lines.txt", "w") as f:
                f.write("%s%s | a reason\n" % ("" if line[0] == "*" else "00123C40 | ", line))
            if bool(known_lines(tmp + "/lines.txt")) != want:
                sys.exit("FAIL: is the line '%s' about something" % line)
        bad += together(parts(tmp, *made(tmp)))
    if bad:
        return 1
    print("side_by_side_test: %d functions, right and with a mistake: every mistake found (one only where the function is called), every right one the same (%d that go astray or ask on purpose: as they should)"
          % (len(CASES), len(ODD)))
    return 0


if __name__ == "__main__":
    sys.exit(main())
