/* Checks for calls that had lost what the ARM code only passes on, or gets back, through registers (BOOT_LOG 243):
 *   seven state machines of Shadow Link (003B1998, 003B2F7C, 003B4108, 003B7F94, 003BEF58, 003C3BC4, 00428F60): whether a change
 *   of state is allowed, vtable +0x13C, is asked with (this, state, force); r1 and r2 are the caller's own (EU 003B1990 ..)
 *   002B193C (EU 002B1918), an enemy is launched by the final blow: its virtual +0x68 takes (enemy, id, direction, frames*),
 *   returns a factor in s0 and may change the frames (EU 002B1970, 002B1988, 002B1994)
 * On x86-64 the old texts of the first group ask with the right values all the same (what the caller passed is still in its
 * registers, as on the ARM); 003B7F94 fails there too, for the new state it did not give to the handler. Expected values from
 * the EU disassembly. poison() (poison.h) makes a missing argument a known wrong value. On -m64 the texts go through
 * tools/ptr32.py --native, as tools/link64.sh does it, and run on a stack below 4 GiB. */
#include <math.h>
#include <pthread.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include "lowmem.h"
#include "poison.h"

static int fails;
#define CHECK(c) do { if (!(c)) { printf("FAIL %s:%d %s\n", __FILE__, __LINE__, #c); fails++; } } while (0)
static uint32_t w(const void *p) { return (uint32_t)(uintptr_t)p; }
#define F(o, off) (*(float *)(uintptr_t)((o) + (off)))
#define U(o, off) (*(uint32_t *)(uintptr_t)((o) + (off)))
#define S(o, off) (*(int16_t *)(uintptr_t)((o) + (off)))
#define B(o, off) (*(uint8_t *)(uintptr_t)((o) + (off)))
static uint32_t mem(void) { return w(lowalloc(0x2000)); }
#define NEVER(name) int name(void) { CHECK(0); return 0; }

/* ---- Shadow Link's changes of state */
uint32_t func_003B1998(uint32_t self, uint32_t state, uint32_t force); uint32_t func_003B2F7C(uint32_t self, uint32_t state, uint32_t force);
uint32_t func_003B4108(uint32_t self, uint32_t state, uint32_t force); uint32_t func_003B7F94(uint32_t self, uint32_t state, uint32_t force);
uint32_t func_003BEF58(uint32_t self, uint32_t state, uint32_t force); uint32_t func_003C3BC4(uint32_t self, uint32_t state, uint32_t force);
uint32_t func_00428F60(uint32_t self, uint32_t state, uint32_t force);
uint32_t DAT_003b1ad4, DAT_003b30b8, DAT_003b4244, DAT_003b81c4, DAT_003bf094, DAT_003c3d00, DAT_004290a0;
static uint32_t asked[3], allow, left[2], entered; static int nasked, nleft, nentered;
static uint32_t may(uint32_t self, uint32_t state, uint32_t force) { asked[0] = self; asked[1] = state; asked[2] = force; nasked++; poison(); return allow; }
static uint32_t leave(uint32_t obj, uint32_t state) { left[0] = obj; left[1] = state; nleft++; poison(); return 0; }
static uint32_t enter(uint32_t obj) { entered = obj; nentered++; poison(); return 0; }
long long func_003B0D50(uint32_t self, short *state) { (void)self; (void)state; poison(); return 0; }
int func_00543170(int a) { (void)a; poison(); return 0; }
int func_0058A7D4(void) { return 0x5A7D4; }
uint32_t func_00111A64(uint32_t *random) { (void)random; poison(); return 0; }
NEVER(func_0010BEB4)
static void shadow(void) {
    static uint32_t (*const M[])(uint32_t, uint32_t, uint32_t) = {
        func_003B1998, func_003B2F7C, func_003B4108, func_003BEF58, func_003C3BC4, func_00428F60, func_003B7F94};
    static const uint32_t T[][2] = {{5, 0}, {3, 1}, {2, 0}, {6, 1}};
    uint32_t vt = mem(); U(vt, 0x13C) = w(may);
    for (unsigned m = 0; m < sizeof M / sizeof *M; m++) for (unsigned i = 0; i < 4; i++) for (allow = 0; allow < 2; allow++) {
        uint32_t self = mem(), obj = mem(), in = mem(), out = mem(), state = T[i][0], force = T[i][1], got = state;
        U(self, 0) = vt; U(self, 0x48) = mem(); B(self, 0x70) = 1; B(self, 0x71) = 9; U(self, 0x6C) = 77;
        U(self, 0x80) = obj; U(self, 0x84) = in; U(self, 0x8C) = out; U(out, 1 * 8) = w(leave); U(out, 1 * 8 + 4) = 0x10 << 1;
        if (M[m] == func_003B7F94 && state == 5) got = 10;                                       /* EU 3B7F9C..3B7FA4 */
        U(in, got * 8) = w(enter); U(in, got * 8 + 4) = 0x20 << 1;
        nasked = nleft = nentered = 0; poison();
        uint32_t r = M[m](self, state, force);
        CHECK(nasked == 1 && asked[0] == self && asked[1] == state && asked[2] == force);
        if (!allow) CHECK(r == 0 && nleft == 0 && nentered == 0 && B(self, 0x70) == 1 && B(self, 0x71) == 9 && U(self, 0x6C) == 77);
        else {
            CHECK(r == 1 && B(self, 0x70) == got && B(self, 0x71) == 1 && U(self, 0x6C) == 0);
            CHECK(nleft == 1 && left[0] == obj + 0x10 && left[1] == got); CHECK(nentered == 1 && entered == obj + 0x20);
        }
    }
}

/* ---- the final blow */
void func_002B193C(uint32_t self, int id, float strength);
float fRam002b1d4c = 0.45f, DAT_002b1d50 = 0, DAT_002b1d54 = 1, DAT_002b1d64 = -0.7f, DAT_002b1d6c = 4;
uint32_t DAT_002b1d58 = 0x3D4CCCCD, DAT_002b1d5c = 0x5C, DAT_002b1d60 = 0x3F3504F3, DAT_002b1d68 = 0x40800000, DAT_002b1d70 = 0x3E800000, DAT_002b1d74 = 0x82C;
static uint32_t enemy, dir, frames_in, frames_out; static float factor; static int id_, nvt;
static float s012[3];
float *albw_s012_get(void) { return s012; }
static float answer(uint32_t e, int id, uint32_t d, uint32_t *frames) {
    enemy = e; id_ = id; dir = d; nvt++;
    if ((uintptr_t)frames - (uintptr_t)__builtin_frame_address(0) >= 0x400) { CHECK(!"the pointer to the frames is missing"); return factor; }
    frames_in = *frames; if (frames_out != ~0u) *frames = frames_out;
    return factor;
}
int func_002AE780(int a) { (void)a; poison(); return 0; }
float func_004FBF58(uint32_t e) { (void)e; s012[0] = 0.6f; s012[1] = 0; s012[2] = -0.8f; poison(); return 0.6f; }
float func_004F944C(void) { return 0.25f; }
int func_002ABEC8(int *a, int b) { (void)a; (void)b; return 0; }
int func_004904CC(float a, float b) { (void)a; (void)b; return 0; }
int func_004905E0(float a) { (void)a; return 0; }
uint64_t func_0058AB74(int a) { (void)a; return 0; }
float func_0058AA40(int a) { (void)a; return 0; }
int func_002ADFE4(int a, int b, uint8_t c, uint32_t d, int e) { (void)a; (void)b; (void)c; (void)d; (void)e; return 0; }
int func_002AB2D8(uint16_t *a, int b) { (void)a; (void)b; return 0; }
float func_004FB2F0(int a, float b) { (void)a; return b; }
int func_004FABDC(int a, uint32_t b, uint32_t c, int d) { (void)a; (void)b; (void)c; (void)d; return 0; }   /* its animation */
NEVER(func_004F9728)
static void launch(void) {
    static const struct { int id; float strength, factor; uint32_t before, after; float k, speed; uint32_t frames; } T[] = {
        {0x10, 1, 1, 20, ~0u, 0.2f, 0.2f, 20}, {0x0F, 0.65f, 1, 15, ~0u, 0.32f, 1 * 0.65f * 0.32f, 15},
        {0x11, 1.05f, 0.5f, 30, 15, 0.2f, 0.5f * 1.05f * 0.2f, 15}, {0x12, 0.35f, 2, 8, 0, 1, 2 * 0.35f, 1}, {0x1E, 1, 3, 12, 40, 0.32f, 0.45f, 6}};
    for (unsigned i = 0; i < sizeof T / sizeof *T; i++) {
        uint32_t self = mem(), e = mem(), vt = mem(); U(e, 0) = vt; U(vt, 0x68) = w(answer); U(e, 0x40C) = mem(); U(self, 0x34) = e;
        B(self, 0x247) = (uint8_t)T[i].before; F(self, 0x24C) = T[i].k; factor = T[i].factor; frames_out = T[i].after; nvt = 0; frames_in = ~0u;
        poison(); func_002B193C(self, T[i].id, T[i].strength);
        CHECK(nvt == 1 && enemy == e && id_ == T[i].id && dir == self + 0xEC && frames_in == T[i].before);
        CHECK(fabsf(F(self, 0x3C) - 0.6f * T[i].speed) < 1e-6f && fabsf(F(self, 0x44) + 0.8f * T[i].speed) < 1e-6f);
        CHECK(U(self, 0x1F8) == T[i].frames && F(self, 0x1FC) == 1.0f / (float)T[i].frames);
    }
}

static void *all(void *arg) {
    int k = 0;
    shadow(); printf("  Shadow Link: %d failures\n", fails - k); k = fails;
    launch(); printf("  final blow: %d\n", fails - k);
    return arg;
}

int main(void) {
#if defined(__x86_64__)                                                       /* game code keeps stack addresses in words */
    pthread_attr_t low; pthread_t t;
    pthread_attr_init(&low);
    if (pthread_attr_setstack(&low, lowalloc(0x100000), 0x100000) || pthread_create(&t, &low, all, NULL)) return 2;
    pthread_join(t, NULL);
#else
    all(NULL);
#endif
    printf("forwarded_args_test: %s (%d failures)\n", fails ? "FAILED" : "ok", fails);
    return fails != 0;
}
