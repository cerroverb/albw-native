/* Checks for corrections of BOOT_LOG 250, found on the memory of the running game; expected values from the EU disassembly:
 *   the type check of 60 classes gives back 1 for the class's own type, else what the class above it says (EU 51D764: cmp r0, r4 ;
 *            moveq r0, #1 ; blne ... ; pop {r4, pc}): printed as `void`, tools/void_typecheck_fix.py;
 *   00298DA0: an actor's function +0x34 gives back whether it is ready, 0 or 1 (EU 298DB8 cmp r0, #0 ; beq to the end ; mov r0, #1);
 *   004EDD4C: do two shapes touch? The test gets no place to write to when nobody asks where (EU 4EDDFC..4EDE34);
 *   004BA6BC: the angles of a rolling pot, multiplied in the game's order (EU 4BAC44..4BAC58), below 0 as well (vcvt.s32.f32).
 * poison() (poison.h) makes a lost argument a known wrong value. On -m64 the texts go through tools/ptr32.py --native, as
 * tools/link64.sh does it, and run on a stack below 4 GiB. */
#include <pthread.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include "lowmem.h"
#include "poison.h"

static int fails;
#define CASE(i, c) do { if (!(c)) { printf("FAIL %s:%d case %x: %s\n", __FILE__, __LINE__, (unsigned)(i), #c); fails++; } } while (0)
#define CHECK(c) CASE(0, c)
#define NEVER(f) int f(void) { CHECK(!#f); return 0; }                                     /* belongs to other ways through */
#define NOTHING(f) int f(void) { poison(); return 0; }
#define ALL(a) uint32_t a
static uint32_t w(const void *p) { return (uint32_t)(uintptr_t)p; }
#define F(o, off) (*(float *)(uintptr_t)((o) + (off)))
#define U(o, off) (*(uint32_t *)(uintptr_t)((o) + (off)))
#define B(o, off) (*(uint8_t *)(uintptr_t)((o) + (off)))
static uint32_t mem(void) { return w(lowalloc(0x4000)); }

/* ---- type checks: (function, its literals: made already? the type, the type's table; the class above) */
#define CLASSES(X) \
    X(0051D74C, 0051d778, 0051d77c, 0051d780, 00261EB0) \
    X(0051D7AC, 0051d7d8, 0051d7dc, 0051d7e0, 001ACF30) \
    X(0051DC90, 0051dcbc, 0051dcc0, 0051dcc4, 00261EB0) \
    X(0051DCF0, 0051dd1c, 0051dd20, 0051dd24, 00263C30) \
    X(0051E2A0, 0051e2cc, 0051e2d0, 0051e2d4, 0026C108) \
    X(00524574, 005245a0, 005245a4, 005245a8, 00325B1C) \
    X(00524778, 005247a4, 005247a8, 005247ac, 0060DDA0) \
    X(00525100, 0052512c, 00525130, 00525134, 00610AB4) \
    X(00525A7C, 00525aa8, 00525aac, 00525ab0, 001E4908) \
    X(0052ADB8, 0052ade4, 0052ade8, 0052adec, 001E41C4) \
    X(0052D8F0, 0052d91c, 0052d920, 0052d924, 001E4908) \
    X(00531600, 0053162c, 00531630, 00531634, 00201234) \
    X(00531908, 00531934, 00531938, 0053193c, 00263C30) \
    X(00531AD8, 00531b04, 00531b08, 00531b0c, 00201234) \
    X(00531B38, 00531b64, 00531b68, 00531b6c, 00201234) \
    X(00533C74, 00533ca0, 00533ca4, 00533ca8, 001E5578) \
    X(0053A1E4, 0053a210, 0053a214, 0053a218, 001ACF30) \
    X(0053B77C, 0053b7a8, 0053b7ac, 0053b7b0, 002796B8) \
    X(0053D188, 0053d1b4, 0053d1b8, 0053d1bc, 00652970) \
    X(00542368, 00542394, 00542398, 0054239c, 0021DD80) \
    X(00542A34, 00542a60, 00542a64, 00542a68, 001ACF30) \
    X(00543424, 00543450, 00543454, 00543458, 002FC030) \
    X(00544340, 0054436c, 00544370, 00544374, 002796B8) \
    X(00548B18, 00548b44, 00548b48, 00548b4c, 003816CC) \
    X(00549438, 00549464, 00549468, 0054946c, 002FC030) \
    X(00549C60, 00549c8c, 00549c90, 00549c94, 001E5578) \
    X(00549EA4, 00549ed0, 00549ed4, 00549ed8, 001E5578) \
    X(0054A644, 0054a670, 0054a674, 0054a678, 001E41C4) \
    X(00550274, 005502a0, 005502a4, 005502a8, 001ACF30) \
    X(0055221C, 00552248, 0055224c, 00552250, 00628810) \
    X(00555318, 00555344, 00555348, 0055534c, 001E5578) \
    X(005561CC, 005561f8, 005561fc, 00556200, 0062A730) \
    X(00558B24, 00558b50, 00558b54, 00558b58, 0062B7FC) \
    X(00558BF0, 00558c1c, 00558c20, 00558c24, 0062C884) \
    X(00559AA8, 00559ad4, 00559ad8, 00559adc, 0034B7A0) \
    X(0055AE7C, 0055aea8, 0055aeac, 0055aeb0, 006304C8) \
    X(0055CE74, 0055cea0, 0055cea4, 0055cea8, 00631550) \
    X(0055DC00, 0055dc2c, 0055dc30, 0055dc34, 003816CC) \
    X(0055ECC0, 0055ecec, 0055ecf0, 0055ecf4, 001E5578) \
    X(0055EDD8, 0055ee04, 0055ee08, 0055ee0c, 003389CC) \
    X(0055F618, 0055f644, 0055f648, 0055f64c, 003389CC) \
    X(0055F678, 0055f6a4, 0055f6a8, 0055f6ac, 003389CC) \
    X(0055FE28, 0055fe54, 0055fe58, 0055fe5c, 003389CC) \
    X(0056020C, 00560238, 0056023c, 00560240, 003389CC) \
    X(0056026C, 00560298, 0056029c, 005602a0, 003389CC) \
    X(005768B0, 005768dc, 005768e0, 005768e4, 004B9748) \
    X(005795E4, 00579610, 00579614, 00579618, 004B9748) \
    X(0057C8E0, 0057c90c, 0057c910, 0057c914, 004B9748) \
    X(0057C940, 0057c96c, 0057c970, 0057c974, 004B9748) \
    X(0057D058, 0057d084, 0057d088, 0057d08c, 004B9748) \
    X(00582F18, 00582f44, 00582f48, 00582f4c, 0022EDDC) \
    X(00583BEC, 00583c18, 00583c1c, 00583c20, 001E6B34) \
    X(00584978, 005849a4, 005849a8, 005849ac, 0026C108) \
    X(005849D8, 00584a04, 00584a08, 00584a0c, 001ACF30) \
    X(0058A108, 0058a134, 0058a138, 0058a13c, 00201234) \
    X(0058AECC, 0058aef8, 0058aefc, 0058af00, 00201234) \
    X(0058B344, 0058b370, 0058b374, 0058b378, 0021DD80) \
    X(0058B64C, 0058b678, 0058b67c, 0058b680, 0022EDDC) \
    X(0068F0F8, 0068f124, 0068f128, 0068f12c, 002197D8) \
    X(0068F158, 0068f184, 0068f188, 0068f18c, 002197D8)
#define ABOVE(X) \
    X(001ACF30) X(001E41C4) X(001E4908) X(001E5578) X(001E6B34) X(00201234) X(002197D8) X(0021DD80) X(0022EDDC) X(00261EB0) \
    X(00263C30) X(0026C108) X(002796B8) X(002FC030) X(00325B1C) X(003389CC) X(0034B7A0) X(003816CC) X(004B9748) X(0060DDA0) \
    X(00610AB4) X(00628810) X(0062A730) X(0062B7FC) X(0062C884) X(006304C8) X(00631550) X(00652970)
static uint32_t asked, for_type; static int says, first;
#define X(b) int func_##b(uint32_t type) { asked = 0x##b; for_type = type; poison(); return says; }
ABOVE(X)
#undef X
int func_00100174(uint32_t made) { CHECK((U(made, 0) & 1) == 0); U(made, 0) |= 1; first++; poison(); return 1; }
#define X(f, made, own, table, b) ALL(DAT_##made); ALL(DAT_##own); ALL(DAT_##table) = 0x##f; int func_##f(uint32_t object, uint32_t type);
CLASSES(X)
#undef X
static void type_check(uint32_t f, int (*check)(uint32_t, uint32_t), uint32_t *made, uint32_t *own, uint32_t above) {
    uint32_t object = mem(), other = mem();
    *made = mem(); *own = mem(); first = 0;
    for (int turn = 0; turn < 2; turn++) {
        asked = 0; poison(); CASE(f, check(object, *own) == 1 && asked == 0);
        CASE(f, first == 1 && U(*own, 0) == f);                                            /* made once, with its table */
        for (says = 0; says < 2; says++) {
            asked = 0; poison(); CASE(f, check(object, other) == says && asked == above && for_type == other);
        }
    }
}
static void type_checks(void) {
#define X(f, made, own, table, b) type_check(0x##f, func_##f, &DAT_##made, &DAT_##own, 0x##b);
    CLASSES(X)
#undef X
}

/* ---- is the actor ready */
int func_00298DA0(uint32_t actor);
ALL(DAT_00298dd0); static uint32_t actor; static int there, may;
int func_00589030(uint32_t list, uint32_t who) { CHECK(list == 7 && who == 8); poison(); return there; }
int func_00588BF0(uint32_t who, uint32_t zero) { CHECK(who == actor && zero == 0); poison(); return may; }
static void ready(void) {
    DAT_00298dd0 = mem(); U(DAT_00298dd0, 0) = 7;
    for (int i = 0; i < 8; i++) {                                                          /* known already, there, may */
        int yes = i != 0;
        actor = mem(); U(actor, 0x2CC) = 8; B(actor, 0x34B) = i & 1; there = i >> 1 & 1; may = i >> 2 & 1; poison();
        CASE(i, func_00298DA0(actor) == yes && B(actor, 0x34A) == yes && B(actor, 0x354) == yes);
        CASE(i, B(actor, 0x34B) == (i & 1 || there));
    }
}

/* ---- do two shapes touch */
int func_004EDD4C(uint32_t one, uint32_t told, uint32_t two);
ALL(DAT_004ede70); ALL(DAT_004ede74); static uint32_t one, two, place; static int touch, tests, tells;
static int test(uint32_t who, uint32_t where, uint32_t other) {
    CHECK(who == one && other == two); place = where; tests++; poison(); return touch;
}
int func_00589DFC(uint32_t who, uint32_t other) { CHECK(who == one && other == two); poison(); return 1; }
int func_004EDEFC(uint32_t who, uint32_t told, uint32_t where, uint32_t other) {
    CHECK(who == one && other == two && where == place && told == (tells & 1 ? 0x1234u : 0u));
    tests += 0x10; poison(); return 9;
}
static void shapes(void) {
    for (int i = 0; i < 16; i++) {                                                         /* who asks (3), do they touch */
        uint32_t table = mem(), box = mem(); one = mem(); two = mem();
        U(one, 0) = table; U(table, 0x18) = w((const void *)test); U(one, 0x10) = box; U(two, 0x1C) = mem();   /* boxes 0..0: they meet */
        tells = i; U(one, 0x1C) = i >> 1 & 1; U(two, 4) = i >> 2 & 1; touch = i >> 3; tests = 0; place = 1; poison();
        int r = func_004EDD4C(one, i & 1 ? 0x1234 : 0, two);
        CASE(i, r == (touch ? 9 : 0) && tests == (touch ? 0x11 : 1));
        CASE(i, (place != 0) == ((i & 7) != 0) && place != 1 && place != POISON);
    }
}

/* ---- a pot rolls */
int func_004BA6BC(uint32_t pots);
ALL(DAT_004baa6c); ALL(DAT_004baa78); ALL(DAT_004baa7c); ALL(DAT_004baa80); ALL(DAT_004baa90); ALL(DAT_004baa94) = 0x7FFFFFFF;
ALL(DAT_004baa98); ALL(DAT_004baaa8); ALL(DAT_004baaac); ALL(DAT_004baab4) = 1; ALL(DAT_004baab8); ALL(DAT_004baedc); ALL(DAT_004baee0);
ALL(DAT_004baee4); ALL(DAT_004baee8); ALL(DAT_004baef0); ALL(puRam004baef4); ALL(data_006F5988); char s_SE_Pot_ROLL_004baa9c[4];
float DAT_004baa70, DAT_004baa74, DAT_004baa84, DAT_004baa88, DAT_004baa8c, DAT_004baab0 = 0x1p-24f, DAT_004baeec;
static uint32_t model; static int turned, side;
int func_00491E80(uint32_t matrix, int x, int y, int z) {
    CHECK(matrix == model + 0x80 && y == 5 + 6); CASE(x, x == side * 13369673); CASE(z, z == side * 2914124); turned++; poison(); return 0;
}
int func_004CEAF0(uint32_t m) { CHECK(m == model); poison(); return 0; }
NOTHING(func_0034CA24) NOTHING(func_001512B4)
NEVER(func_0014DBF4) NEVER(func_0014E2A0) NEVER(func_0014EC00) NEVER(func_00150CD0) NEVER(func_00151148) NEVER(func_001E4BE4)
NEVER(func_002DFFF4) NEVER(func_003521F0) NEVER(func_004A8304) NEVER(func_004A9120) NEVER(func_004CF478)
NEVER(func_00556B54) NEVER(func_00588BE4)
static void pot(void) {
    uint32_t pots = mem(), p = mem(), list = mem(), at = mem(), sine = mem(); model = mem();
    DAT_004baa6c = mem(); DAT_004baa98 = mem(); DAT_004baaa8 = mem(); DAT_004baaac = mem(); DAT_004baab8 = sine; DAT_004baedc = mem();
    U(DAT_004baedc, 0) = 1193046471; DAT_004baee0 = mem(); DAT_004baef0 = mem();
    U(pots, 0x620) = 1; U(pots, 0x624) = p; U(pots, 0x478) = 1; U(pots, 0x480) = list; U(list, 0) = at; U(at, 0x20) = 6;
    B(p, 0) = 3; U(p, 4) = 5; U(p, 8) = model; U(model, 0x164) = 0x20000;                  /* it rolls, nobody touches it */
    F(p, 0xF4) = 0.037f; U(p, 0xF8) = 0x10345678; U(p, 0xFC) = 0x20000000;                 /* how fast, two angles */
    F(sine, 0x100) = 0.20806866884231567f; F(sine, 0x104) = 0.023898957297205925f;
    F(sine, 0x108) = 0.9781142473220825f; F(sine, 0x10C) = -0.005390714388340712f; F(sine, 0x200) = 0.31f;
    turned = 0; side = 1; poison(); func_004BA6BC(pots);
    CHECK(turned == 1 && F(p, 0xF4) == 0.037f);
    U(p, 0xFC) = 0x20000000; F(sine, 0x200) = -0.31f; side = -1; poison(); func_004BA6BC(pots); CHECK(turned == 2);      /* and back */
}

static void *all(void *unused) { (void)unused; type_checks(); ready(); shapes(); pot(); return NULL; }
int main(void) {
    pthread_attr_t a; pthread_t t; void *stack = lowalloc(0x100000);                       /* (locals' addresses are words of the texts) */
    setvbuf(stdout, NULL, _IONBF, 0);
    pthread_attr_init(&a);
    if (pthread_attr_setstack(&a, stack, 0x100000) || pthread_create(&t, &a, all, NULL)) { perror("found_23"); return 1; }
    pthread_join(t, NULL);
    printf("found_23: %s\n", fails ? "FAILED" : "ok");
    return fails != 0;
}
