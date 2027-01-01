/* Checks for corrections of BOOT_LOG 250 (converted texts beside the game's code), expected values from the EU disassembly:
 *   004FA174: the direction in which something flies that is hit. The reactions 5, 0xB, 0xD, 0x13 and 0x15..0x1C have none, 0, 0, 0
 *            (EU 4FA200 vldr s0, 0 ; 4FA204 vstr s0, [sp, #0x14]), not 0, 1, 0;
 *   004F8EA8: reaction 3 to a hit of kind 0 puts all of the direction into the record, +0xC..+0x14 (EU 4F9124..4F9138);
 *   003CFBC0: the date of a message box is made from the time, 64 bits (EU 3CFD40 ldrd r0, r1, [sp] ; 3CFD44 strd r0, r1, [sp, #0x68]).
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
#define NEVER(f) int f(void) { CHECK(!#f); return 0; }                                     /* belongs to other ways through */
#define NOTHING(f) int f(void) { poison(); return 0; }
#define ALL(a) uint32_t a
static uint32_t w(const void *p) { return (uint32_t)(uintptr_t)p; }
#define F(o, off) (*(float *)(uintptr_t)((o) + (off)))
#define U(o, off) (*(uint32_t *)(uintptr_t)((o) + (off)))
#define B(o, off) (*(uint8_t *)(uintptr_t)((o) + (off)))
static uint32_t mem(void) { return w(lowalloc(0x4000)); }
static float vector[3];                                                                    /* s0 to s2 (native/runtime/vec3ret.c) */
float *albw_s012_get(void) { return vector; }
static void give(float x, float y, float z) { vector[0] = x; vector[1] = y; vector[2] = z; }

/* ---- the direction by the reaction */
float func_004FA174(uint32_t from, uint32_t hit, int reaction, uint32_t byte, uint32_t to, int kind, int more);
ALL(DAT_004fa4fc); ALL(DAT_004fa500) = 0x3F800000; ALL(DAT_004fa504); ALL(DAT_004fa508); ALL(DAT_004fa50c); ALL(DAT_004fa5e8);
NEVER(func_00115C54) NEVER(func_00115D70) NEVER(func_004D80A4) NEVER(func_004FA420)
static void none(void) {
    static const int REACTION[] = {5, 0xB, 0xD, 0x13, 0x15, 0x16, 0x17, 0x18, 0x19, 0x1A, 0x1B, 0x1C};
    uint32_t link_at = mem(); DAT_004fa504 = link_at; U(link_at, 0) = mem();
    for (unsigned i = 0; i < sizeof REACTION / sizeof *REACTION; i++) {
        give(7, 8, 9); poison(); float x = func_004FA174(mem(), mem(), REACTION[i], 1, mem(), 2, 3);
        CASE(REACTION[i], x == 0 && vector[0] == 0 && vector[1] == 0 && vector[2] == 0);
    }
}

/* ---- what the enemy gets to know of it */
int func_004F8EA8(uint32_t enemy, uint32_t reaction, uint32_t to);
ALL(DAT_004f91e8); ALL(DAT_004f91ec) = 0x3F800000; ALL(DAT_004f91f0); ALL(DAT_004f91f4); ALL(DAT_004f91f8); ALL(DAT_004f93a0); ALL(DAT_004f93a4); ALL(DAT_004f93a8);
ALL(DAT_004f93ac);
static uint32_t enemy, hit, told; static int asked;
int func_00542AE4(uint32_t o, uint32_t reaction) { CHECK(o == U(enemy, 0x510) && reaction == 3); poison(); return 1; }
int func_004F5494(uint32_t record) { for (uint32_t o = 0; o < 0x44; o += 4) U(record, o) = POISON; poison(); return (int)record; }
NEVER(func_002ABDE8) NEVER(func_004F5390)
static int is(uint32_t v, float x, float y, float z) { return fabsf(F(v, 0) - x) < 1e-5f && fabsf(F(v, 4) - y) < 1e-5f && fabsf(F(v, 8) - z) < 1e-5f; }
/* its virtual functions +0x58 (gives a direction back) and +0x5C (the reaction in the end) */
static float direction(uint32_t who, uint32_t reaction, uint32_t record) {
    CHECK(who == enemy && reaction == 3); told = record; asked++;
    CHECK(is(record + 0xC, 0.6f, 0, -0.8f)); poison(); give(0, 0.8f, 0.6f); return 0;
}
static int in_the_end(uint32_t who, uint32_t reaction, uint32_t record) {
    CHECK(who == enemy && reaction == 3 && record == told && is(record + 0xC, 0, 0.8f, 0.6f)); poison(); return 0x21;
}
static void record(void) {
    uint32_t table = mem();
    enemy = mem(); hit = mem(); U(enemy, 0) = table; U(table, 0x58) = w((const void *)direction); U(table, 0x5C) = w((const void *)in_the_end);
    U(enemy, 0x510) = mem(); U(enemy, 0x43C) = hit; B(hit, 0x21) = 1; DAT_004f91e8 = mem(); DAT_004f91f0 = mem(); U(DAT_004f91f0, 0) = mem();
    uint32_t to = mem(); F(enemy, 0x3D0) = 3; F(enemy, 0x3D4) = 1; F(enemy, 0x3D8) = 0; F(to, 4) = 5; F(to, 8) = 4;      /* 3, 0, -4 from there, of length 1 */
    asked = 0; poison(); CHECK(func_004F8EA8(enemy, 3, to) == 0 && asked == 1);
}

/* ---- a box of messages gets a date */
int func_003CFBC0(uint32_t box, uint32_t name, uint32_t kind);
ALL(DAT_003cfd7c); ALL(DAT_003cfd80); ALL(DAT_003cfd84); static int dated;
int func_00563ED4(uint32_t box, uint32_t head, uint32_t name) { CHECK(box && name == 5); U(head, 8) = 6; poison(); return 0; }
int func_003D35F8(uint32_t time) { U(time, 0) = 0x89ABCDEF; U(time, 4) = 0x1234567; poison(); return 0; }
int func_00564398(uint32_t date, uint32_t time) {
    CHECK(U(time, 0) == 0x89ABCDEF && U(time, 4) == 0x1234567); for (int i = 0; i < 3; i++) U(date, 4 * i) = 0x100u + i; dated++; poison(); return 0;
}
int func_00110D44(uint32_t to, uint32_t from, uint32_t size) { CHECK(size == 0x60); memcpy((void *)(uintptr_t)to, (void *)(uintptr_t)from, size); poison(); return 0; }
NOTHING(func_0010C0C0) NOTHING(func_0010C160) NOTHING(func_003CEBE4) NOTHING(func_003CECD4) NOTHING(func_003D0040) NEVER(func_003CEAF8) NEVER(func_003CFDB4)
static void date(void) {
    uint32_t box = mem(); DAT_003cfd7c = mem(); DAT_003cfd80 = mem(); dated = 0; poison();
    CHECK(func_003CFBC0(box, 5, 6) == 0 && dated == 1 && U(box, 0x1D0) == 0x100 && U(box, 0x1D4) == 0x101 && U(box, 0x1D8) == 0x102 && B(DAT_003cfd80, 0) == 1);
}

static void *all(void *unused) { (void)unused; none(); record(); date(); return NULL; }
int main(void) {
    pthread_attr_t a; pthread_t t; void *stack = lowalloc(0x100000);                       /* (locals' addresses are words of the texts) */
    setvbuf(stdout, NULL, _IONBF, 0);
    pthread_attr_init(&a);
    if (pthread_attr_setstack(&a, stack, 0x100000) || pthread_create(&t, &a, all, NULL)) { perror("found_19"); return 1; }
    pthread_join(t, NULL);
    printf("found_19: %s\n", fails ? "FAILED" : "ok");
    return fails != 0;
}
