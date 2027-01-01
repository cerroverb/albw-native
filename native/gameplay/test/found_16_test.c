/* Checks for corrections of BOOT_LOG 250 (converted texts beside the game's code), expected values from the EU disassembly:
 *   003778BC the hookshot holds something: Link pulls when the stick points away from it, however far away the thing is: the
 *            direction to it is a unit vector (EU 377BA0 vstr [sp] ; 377BB4 vstr [sp, #4] ; 377BB8 bl 00115C14 ; 377BE0 cmp r0, =-0.7 ; 377BE4 movhi).
 * poison() (poison.h) makes a lost result a known wrong value. On -m64 the texts go through tools/ptr32.py --native, as
 * tools/link64.sh does it, and run on a stack below 4 GiB. */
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
#define NEVER(f) int f(void) { CHECK(!#f); return 0; }                                     /* belongs to other states */
static uint32_t w(const void *p) { return (uint32_t)(uintptr_t)p; }
#define FN(f) w((void *)(f))
#define F(o, off) (*(float *)(uintptr_t)((o) + (off)))
#define U(o, off) (*(uint32_t *)(uintptr_t)((o) + (off)))
static uint32_t mem(void) { return w(lowalloc(0x2000)); }

/* ---- Link pulls with the hookshot */
int func_003778BC(uint32_t self, uint32_t state);
float DAT_00377c20 = 0, DAT_00377c24 = 0.3f, DAT_00377c34 = 1, DAT_00377c48 = -0.7f;
uint32_t DAT_00377c28, DAT_00377c2c, DAT_00377c30, DAT_00377c38, DAT_00377c3c, DAT_00377c40, DAT_00377c44, DAT_00378208, DAT_0037820c, DAT_00378210,
         DAT_00378214;
static uint32_t player, thing, body, input, move[2]; static int nmove;
int func_0052E5E4(uint32_t p, int item) { CHECK(p == player && item == 0xB); poison(); return 1; }
int func_0054CE38(uint32_t i) { CHECK(i == input); poison(); return 0; }
int func_0052FBA0(uint32_t all, uint32_t id) { CHECK(all == 0x1003DBBC && id == 77); poison(); return (int)thing; }
static int is_a(uint32_t t, uint32_t kind) { CHECK(t == thing && kind == DAT_00377c44); poison(); return 1; }
int func_004905E0(float share) { CHECK(share >= -1 && share <= 1); poison(); return 0; }
int func_0028D580(uint32_t part, int which, int a, int b, int c) {
    CHECK((part == body + 0x3C || part == body + 0x5C) && (a & 0xFF) == 1 && (b & 0xFF) == 1 && c == 6);
    move[part == body + 0x5C] = (uint32_t)which; nmove++; poison(); return 0;
}
NEVER(func_00100174) NEVER(func_00115C54) NEVER(func_0018EF30) NEVER(func_001DCE44) NEVER(func_001E8618) NEVER(func_002D3C34) NEVER(func_002D55D0)
NEVER(func_002D55E8) NEVER(func_002D56A8) NEVER(func_002D5A38) NEVER(func_003AE624) NEVER(func_0051D2CC) NEVER(func_0052E620) NEVER(func_0052FE18)
NEVER(func_0053ED3C) NEVER(func_0053EDD8) NEVER(func_0054CDD4)
static void pull(void) {
    static const float FAR[] = {0.25f, 1, 5}, STICK[][2] = {{1, 0}, {0, 1}, {-0.6f, 0.8f}, {-0.8f, 0.6f}, {-1, 0}, {-0.8f, -0.6f}};
    DAT_00377c28 = mem(); U(DAT_00377c28, 0) = 0x10000000; DAT_00377c2c = mem(); U(DAT_00377c2c, 0) = 1; DAT_00377c44 = mem();
    thing = mem(); U(thing, 0) = mem(); U(U(thing, 0), 0) = FN(is_a); player = mem(); body = mem(); input = mem(); U(input, 0x14) = mem();
    for (int i = 0; i < 36; i++) {
        const float *stick = STICK[i % 6]; float far_ = FAR[i / 6 % 3]; int turned = i >= 18;     /* turned: the thing lies upwards, not to the right */
        uint32_t self = mem(), at = mem(); int away = i % 6 >= 3;                          /* the stick's share away from it is over 0.7 */
        U(self, 0x28) = player; U(self, 0x30) = at; U(self, 0x48) = input; U(self, 0x4C) = body; U(self, 0x74) = 77; U(self, 0x78) = 3;
        F(at, 0) = 10; F(at, 8) = -4; F(input, 0x24) = 1; F(thing, 0x478) = 1;             /* (it moves, so the frames are counted) */
        F(thing, 0x3D0) = 10 + (turned ? 0 : far_); F(thing, 0x3D8) = -4 - (turned ? far_ : 0);
        F(U(input, 0x14), 0x118) = stick[turned]; F(U(input, 0x14), 0x11C) = stick[!turned]; nmove = 0; poison();
        func_003778BC(self, 0x4F);
        CASE(i, nmove == 2 && move[0] == (away ? 0x61u : 0x5Eu) && move[1] == move[0] && U(self, 0x78) == (away ? 4u : 0u));
    }
}

static void *all(void *unused) { (void)unused; pull(); return NULL; }
int main(void) {
    pthread_attr_t a; pthread_t t; void *stack = lowalloc(0x100000);                       /* (locals' addresses are words of the texts) */
    pthread_attr_init(&a);
    if (pthread_attr_setstack(&a, stack, 0x100000) || pthread_create(&t, &a, all, NULL)) { perror("found_16"); return 1; }
    pthread_join(t, NULL);
    printf("found_16: %s\n", fails ? "FAILED" : "ok");
    return fails != 0;
}
