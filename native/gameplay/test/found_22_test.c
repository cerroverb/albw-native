/* Checks for corrections of BOOT_LOG 250 (converted texts beside the game's code), expected values from the EU disassembly:
 *   0064268C: makes the painting of a "wall walker" (Link as a painting in a wall) anew: it looks for room to the right, then to the left.
 *            It gives back in s0 how much of the painting does not fit; the text gave back the number 0 at all its ways out:
 *            - a search finds no face: 1 (EU 6434E8 vmov.f32 s0, s25 with s25 = [642A38]);
 *            - more than 0.12 does not fit and the walker was pushed before (+0x78 is not 0), or it may not be pushed: that much
 *              (EU 642948 bgt 6434EC with s0 = [sp, #0x68] ; 643994 vmov s0, r0);
 *            - the walker was pushed to the other side, and there is no room for that: that much;
 *            - all of it fits: 0 (EU 6439F4 vmoveq.f32 s0, s24).
 *            Without it Link did not stay on the other side of the fissure behind Sahasrahla's house (GitHub #223).
 * poison() (poison.h) makes a lost result a known wrong value. On -m64 the text goes through tools/ptr32.py --native, as
 * tools/link64.sh does it, and runs on a stack below 4 GiB. */
#include <math.h>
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
#define NOTHING(f) int f(void) { poison(); return 0; }
#define F(o, off) (*(float *)(uintptr_t)((o) + (off)))
#define U(o, off) (*(uint32_t *)(uintptr_t)((o) + (off)))
#define B(o, off) (*(uint8_t *)(uintptr_t)((o) + (off)))
static uint32_t mem(void) { return (uint32_t)(uintptr_t)lowalloc(0x4000); }
static void v3(uint32_t o, float x, float y, float z) { F(o, 0) = x; F(o, 4) = y; F(o, 8) = z; }
static int near(float a, float b) { return fabsf(a - b) < 1e-3f; }

float func_0064268C(uint32_t walker, int stay, int flag, float right, float left);
uint32_t DAT_00642a2c, DAT_00642a30 = 0x3DE147AE, DAT_00642a34, DAT_00642a38 = 0x3F800000, DAT_00642a3c = 0x3BA3D70A,
         DAT_00642a40 = 0xBF800000, DAT_00642a44 = 0x3DF5C28F, DAT_00642a48, DAT_00643d48 = 0x3B3C, DAT_00643d4c = 0x3A83126F;
uint32_t DAT_006442fc, DAT_00644300, DAT_00644304, DAT_00644308, DAT_0064430c, DAT_00644310, DAT_00644314, DAT_00644318, DAT_0064431c,
         DAT_00645584, DAT_00645588, DAT_0064558c, DAT_00645590, DAT_00645594, DAT_00645598, DAT_0064559c, DAT_006455a0, DAT_006455a4,
         DAT_006455a8, DAT_006455ac, DAT_006455b0, DAT_0064781c, DAT_00647820, DAT_00647824, DAT_00648984, DAT_00648988, DAT_00649ac8,
         DAT_00649acc;                                                                     /* (only used when the flag is set) */

static uint32_t walker, wall;
static float leaves[8];                                                                    /* what each search leaves; below 0: no face */
static char calls[9];                                                                      /* where the searches went */
static int search(uint32_t self, uint32_t out, uint32_t in, int way) {
    int n = strlen(calls) & 7; float rest = leaves[n];
    CHECK(self == walker && U(in, 0) == wall && F(in, 0x10) == way && F(in, 0x2C) > 0);
    calls[n] = way > 0 ? 'R' : 'L';
    F(out, 0) = rest; v3(out + 4, F(in, 4) + way * (F(in, 0x2C) - rest), F(in, 8), F(in, 12)); U(out, 0x20) = rest < 0 ? 0 : wall;
    poison(); return 1;
}
int func_0064CB28(uint32_t self, uint32_t out, uint32_t in) { return search(self, out, in, 1); }
int func_0064E9F4(uint32_t self, uint32_t out, uint32_t in) { return search(self, out, in, -1); }
int func_001FE680(uint32_t out) { memset((void *)(uintptr_t)out, 0, 0x30); poison(); return (int)out; }
NOTHING(func_00100118) NOTHING(func_0049F5FC) NOTHING(func_004A17A4)
NEVER(func_00100174) NEVER(func_0010B3EC) NEVER(func_0010F1DC) NEVER(func_001FE514) NEVER(func_0048C258) NEVER(func_004A17E4)
NEVER(func_00649E18) NEVER(func_0064B4A0) NEVER(func_0068906C)

static void rest(void) {
    static const struct { float pushed; int stay; float leaves[5]; const char *calls; float result, x; } T[] = {
        {0, 1, {-1}, "R", 1, 0}, {0, 1, {0, -1}, "RL", 1, 0},                              /* no face, to the right or to the left */
        {0.1f, 1, {0.2f}, "R", 0.2f, 0}, {0.1f, 1, {0, 0.2f}, "RL", 0.2f, 0},              /* pushed before */
        {0, 1, {0, 0.2f}, "RL", 0.2f, 0},                                                  /* may not be pushed to the right */
        {0, 1, {0.2f, 0.15f}, "RL", 0.15f, -0.05f}, {0, 0, {0, 0.2f, 0.15f}, "RLR", 0.15f, 0.05f}, /* pushed, no room there */
        {0, 0, {0, 0.2f, 0, 0, 0.3f}, "RLRRL", 0.3f, 0.2f},                                /* pushed to the right, then all again */
        {0, 1, {0, 0}, "RL", 0, 0}, {0, 1, {0.2f, 0, 0}, "RLL", 0, -0.2f}};                /* all of it fits */
    for (unsigned i = 0; i < sizeof T / sizeof *T; i++) {
        walker = mem(); wall = mem(); DAT_00642a34 = mem();
        memset(calls, 0, sizeof calls); memcpy(leaves, T[i].leaves, sizeof T[i].leaves);
        U(walker, 0) = mem(); U(walker, 0x28) = wall; v3(walker + 0x48, 1, 0, 0); F(walker, 0x78) = T[i].pushed;
        U(walker, 0xA8) = U(walker, 0x1DF4) = 0x30; U(walker, 0xAC) = mem(); U(walker, 0x1DF8) = mem(); B(walker, 0x3DC0) = 5;
        poison(); float result = func_0064268C(walker, T[i].stay, 0, 0.5f, 0.45f);
        CASE(i, near(result, T[i].result));
        CASE(i, !strcmp(calls, T[i].calls) && near(F(walker, 0x30), T[i].x) && near(F(walker, 0x78), T[i].pushed + T[i].x));
        CASE(i, B(walker, 0x3DC0) == (strlen(T[i].calls) > 3 ? 0 : 5));            /* 0: from the start again */
    }
}

static void *all(void *unused) { (void)unused; rest(); return NULL; }
int main(void) {
    pthread_attr_t a; pthread_t t; void *stack = lowalloc(0x100000);                       /* (locals' addresses are words of the texts) */
    setvbuf(stdout, NULL, _IONBF, 0);
    pthread_attr_init(&a);
    if (pthread_attr_setstack(&a, stack, 0x100000) || pthread_create(&t, &a, all, NULL)) { perror("found_22"); return 1; }
    pthread_join(t, NULL);
    printf("found_22: %s\n", fails ? "FAILED" : "ok");
    return fails != 0;
}
