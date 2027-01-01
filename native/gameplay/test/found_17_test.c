/* Checks for corrections of BOOT_LOG 250 (converted texts beside the game's code), expected values from the EU disassembly:
 *   00649E18, 0064B4A0, 0064CB28, 0064E9F4: Link in a wall. A way along the face needs a start within 0.01 of the face's plane, on both
 *            sides of it (EU 64B6E0 vcmpe s0, -0.01 ; 64B6E8 blt ; 64B6F0 vcmpe s0, 0.01 ; 64B6F8 bhi, and the same in the others).
 * poison() (poison.h) makes a lost result a known wrong value. On -m64 the texts go through tools/ptr32.py --native, as
 * tools/link64.sh does it, and run on a stack below 4 GiB. */
#include <pthread.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include "lowmem.h"
#include "poison.h"

static int fails;
#define CASE(i, c) do { if (!(c)) { printf("FAIL %s:%d case %d: %s\n", __FILE__, __LINE__, (int)(i), #c); fails++; } } while (0)
#define CHECK(c) CASE(0, c)
#define NEVER(f) int f(void) { CHECK(!#f); return 0; }                                     /* belongs to other ways through */
static uint32_t w(const void *p) { return (uint32_t)(uintptr_t)p; }
#define F(o, off) (*(float *)(uintptr_t)((o) + (off)))
#define U(o, off) (*(uint32_t *)(uintptr_t)((o) + (off)))
#define B(o, off) (*(uint8_t *)(uintptr_t)((o) + (off)))
static uint32_t mem(void) { return w(lowalloc(0x4000)); }
static void v3(uint32_t o, float x, float y, float z) { F(o, 0) = x; F(o, 4) = y; F(o, 8) = z; }

/* ---- along a wall */
int func_00649E18(uint32_t walker, uint32_t result, uint32_t step), func_0064B4A0(uint32_t walker, uint32_t result, uint32_t step),
    func_0064CB28(uint32_t walker, uint32_t result, uint32_t step), func_0064E9F4(uint32_t walker, uint32_t result, uint32_t step);
#define ALL(a) uint32_t a
ALL(DAT_0064a1c0); ALL(DAT_0064a1c4); ALL(DAT_0064a1c8) = 0xBF800000; ALL(DAT_0064a1cc) = 0x3C23D70A; ALL(DAT_0064a1d0) = 0xBC23D70A; ALL(DAT_0064a1d4);
ALL(DAT_0064a1d8) = 0xFF7FFFFF; ALL(DAT_0064a830) = 0x3A83126F; ALL(DAT_0064a834) = 0xBA83126F; ALL(DAT_0064a838) = 0x3A83126F; ALL(DAT_0064a83c) = 0x3BA3D70A;
ALL(DAT_0064a840) = 0xBBA3D70A; ALL(DAT_0064b464) = 0xBF666666; ALL(DAT_0064b468); ALL(DAT_0064b46c) = 0xBA83126F; ALL(DAT_0064b470) = 0x38D1B717; ALL(DAT_0064b474);
ALL(DAT_0064b848); ALL(DAT_0064b84c); ALL(DAT_0064b850) = 0xBF800000; ALL(DAT_0064b854) = 0x3C23D70A; ALL(DAT_0064b858) = 0xBC23D70A; ALL(DAT_0064b85c);
ALL(DAT_0064b860) = 0xFF7FFFFF; ALL(DAT_0064beb8) = 0x3A83126F; ALL(DAT_0064bebc) = 0xBA83126F; ALL(DAT_0064bec0) = 0x3A83126F; ALL(DAT_0064bec4) = 0x3BA3D70A;
ALL(DAT_0064bec8) = 0xBBA3D70A; ALL(DAT_0064caec) = 0xBF666666; ALL(DAT_0064caf0); ALL(DAT_0064caf4) = 0xBA83126F; ALL(DAT_0064caf8) = 0x38D1B717; ALL(DAT_0064cafc);
ALL(DAT_0064cec8); ALL(DAT_0064cecc); ALL(DAT_0064ced0) = 0xBF800000; ALL(DAT_0064ced4) = 0x3C23D70A; ALL(DAT_0064ced8) = 0xBC23D70A; ALL(DAT_0064cedc);
ALL(DAT_0064cee0) = 0xFF7FFFFF; ALL(DAT_0064d3d4) = 0x3A83126F; ALL(DAT_0064d3d8) = 0x7F7FFFFF; ALL(DAT_0064d3dc) = 0x3F000000; ALL(DAT_0064d3e0) = 0xBA83126F;
ALL(DAT_0064d3e4) = 0x3A83126F; ALL(DAT_0064d7fc) = 0x3BA3D70A; ALL(DAT_0064d800) = 0xBBA3D70A; ALL(DAT_0064d804) = 0x3DCCCCCD; ALL(DAT_0064d808) = 0x0199999A;
ALL(DAT_0064e800); ALL(DAT_0064e804) = 0xBF666666; ALL(DAT_0064e808) = 0xBA83126F; ALL(DAT_0064e80c) = 0x38D1B717; ALL(DAT_0064e810); ALL(DAT_0064e814) = 0x3A83126F;
ALL(DAT_0064eda4); ALL(DAT_0064eda8); ALL(DAT_0064edac) = 0xBF800000; ALL(DAT_0064edb0) = 0x3C23D70A; ALL(DAT_0064edb4) = 0xBC23D70A; ALL(DAT_0064edb8);
ALL(DAT_0064edbc) = 0xFF7FFFFF; ALL(DAT_0064f2b0) = 0x3A83126F; ALL(DAT_0064f2b4) = 0x7F7FFFFF; ALL(DAT_0064f2b8) = 0x3F000000; ALL(DAT_0064f2bc) = 0xBA83126F;
ALL(DAT_0064f2c0) = 0x3A83126F; ALL(DAT_0064f6d8) = 0x3BA3D70A; ALL(DAT_0064f6dc) = 0xBBA3D70A; ALL(DAT_0064f6e0) = 0x3DCCCCCD; ALL(DAT_0064f6e4) = 0x0199999A;
ALL(DAT_00650720); ALL(DAT_00650724) = 0xBF666666; ALL(DAT_00650728) = 0xBA83126F; ALL(DAT_0065072c) = 0x38D1B717; ALL(DAT_00650730); ALL(DAT_00650734) = 0x3A83126F;
int func_00688AB0(uint32_t list) { memset((void *)(uintptr_t)list, 0, 16); poison(); return (int)list; }
static int outside;                                                                        /* no way out: nothing more is looked at */
#define MORE(f) int f(void) { CHECK(!outside); poison(); return 0; }
MORE(func_001FE680) MORE(func_00115E10) float func_00115DC8(uint32_t v) { CHECK(v && !outside); poison(); return 1; }
NEVER(func_0010F1DC) NEVER(func_0010F1F8) NEVER(func_001EA738) NEVER(func_0048C258) NEVER(func_0049F5FC) NEVER(func_004A17A4) NEVER(func_0063ADF4) NEVER(func_00650A24)
static void along(void) {
    static int (*const SEARCH[])(uint32_t, uint32_t, uint32_t) = {func_00649E18, func_0064B4A0, func_0064CB28, func_0064E9F4};
    static const struct { float before; int out; } T[] = {{0, 0}, {0.005f, 0}, {-0.005f, 0}, {0.5f, 1}, {-0.02f, 1}, {-0.5f, 1}, {-30, 1}};
    uint32_t *const ZERO[] = {&DAT_0064a1c0, &DAT_0064a1c4, &DAT_0064b468, &DAT_0064b848, &DAT_0064b84c, &DAT_0064caf0, &DAT_0064cec8, &DAT_0064cecc, &DAT_0064e800,
                              &DAT_0064eda4, &DAT_0064eda8, &DAT_00650720};
    for (unsigned i = 0; i < sizeof ZERO / sizeof *ZERO; i++) *ZERO[i] = mem();
    for (unsigned i = 0; i < 4 * sizeof T / sizeof *T; i++) {
        float before = T[i / 4].before;
        if (i % 4 >= 2 && !T[i / 4].out) continue;                                         /* (these two go on to things that are not here) */
        uint32_t walker = mem(), result = mem(), step = mem(), face = mem(), faces = mem();
        U(walker, 4) = mem(); B(walker, 0x3DC2) = 1; F(walker, 0x58) = 1;                  /* no other faces */
        F(face, 0x38) = 1; v3(face + 0x3C, 0, -1, 0); v3(face + 0x48, -1, 0, 0); v3(face + 0x54, 0.6f, 0.8f, 0); F(face, 0x68) = 8;
        U(step, 0) = face; v3(step + 4, 2, 2, before); v3(step + 0x10, 1, 0, 0); v3(step + 0x1C, 0, 1, 0); F(step, 0x2C) = 1; U(step, 0x30) = faces;
        U(result, 0x28) = 4; outside = T[i / 4].out; poison();
        int r = SEARCH[i % 4](walker, result, step);
        CASE(i, (r == 3) == outside && U(result, 0x28) == 5);                              /* 3: no way out */
    }
}

static void *all(void *unused) { (void)unused; along(); return NULL; }
int main(void) {
    pthread_attr_t a; pthread_t t; void *stack = lowalloc(0x100000);                       /* (locals' addresses are words of the texts) */
    setvbuf(stdout, NULL, _IONBF, 0);
    pthread_attr_init(&a);
    if (pthread_attr_setstack(&a, stack, 0x100000) || pthread_create(&t, &a, all, NULL)) { perror("found_17"); return 1; }
    pthread_join(t, NULL);
    printf("found_17: %s\n", fails ? "FAILED" : "ok");
    return fails != 0;
}
