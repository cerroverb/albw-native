/* Checks for corrections of BOOT_LOG 250 (converted texts beside the game's code), expected values from the EU disassembly:
 *   00241554, 002CA184, 004F3DBC: 0016898C, which starts an animation, gets the frames to blend over, 10, at +0x54 and a byte 0 at +0x58
 *            (EU 24169C str ip, [sp, #0x58] ; 2416A0 strb r5, [sp, #0x5c], the block being at sp+4; 2CA290; 4F40C4);
 *   004D7538: a tree asks for its own number, +0x2CC, among the things that Link has run into (EU 4D7924 ldr r1, [sl, #0x2cc]);
 *   00364A34: the two colours of the model of Link, frozen: FF804080, FFFFCC93 (EU 365768..365780, 365798..3657AC);
 *   002E11AC: +0x1C, which says whether the box has a point yet, is a whole number: 80000000 is not 0 (EU 2E1190 cmp r3, #0);
 *   0012615C: a root is a float before anything is calculated with it (EU 1261DC vsqrt.f32 ; 1261E4 vmul.f32).
 * poison() (poison.h) makes a lost result a known wrong value. On -m64 the texts go through tools/ptr32.py --native, as
 * tools/link64.sh does it, and run on a stack below 4 GiB. */
#include <math.h>
#include <pthread.h>
#include <setjmp.h>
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
#define TEXT(s) char s[] = "";
static uint32_t w(const void *p) { return (uint32_t)(uintptr_t)p; }
#define F(o, off) (*(float *)(uintptr_t)((o) + (off)))
#define U(o, off) (*(uint32_t *)(uintptr_t)((o) + (off)))
#define B(o, off) (*(uint8_t *)(uintptr_t)((o) + (off)))
static uint32_t mem(void) { return w(lowalloc(0x4000)); }
static jmp_buf enough;                                                                     /* the rest of the function is not looked at */

/* ---- the first animation of a switch or statue */
uint32_t func_00241554(uint32_t self, uint32_t from), func_002CA184(uint32_t self, uint32_t from), func_004F3DBC(uint32_t self, uint32_t from);
ALL(DAT_00241954); ALL(DAT_00241958); ALL(DAT_0024195c); ALL(DAT_00241960) = 0x3F800000; ALL(DAT_00241964); ALL(DAT_00241968) = 0xBF800000; ALL(DAT_0024196c);
ALL(DAT_00241970); ALL(DAT_00241974); ALL(DAT_00241984); ALL(DAT_00241c9c);
ALL(DAT_002ca554); ALL(DAT_002ca558); ALL(DAT_002ca55c); ALL(DAT_002ca560) = 0x3F800000; ALL(DAT_002ca564); ALL(DAT_002ca568) = 0xBF800000; ALL(DAT_002ca56c);
ALL(DAT_002ca570); ALL(DAT_002ca574); ALL(DAT_002ca584); ALL(DAT_002ca8b0);
ALL(DAT_004f417c); ALL(DAT_004f4180); ALL(DAT_004f4184); ALL(DAT_004f4188); ALL(DAT_004f418c); ALL(DAT_004f4190); ALL(DAT_004f4194); ALL(DAT_004f4198) = 0x918;
ALL(DAT_004f419c); ALL(DAT_004f41a0); ALL(DAT_004f41a4);
ALL(fRam004f41a8) = 0x3F800000; ALL(fRam004f4894); ALL(iRam004f45a8); ALL(uRam004f41b0); ALL(uRam004f41b4); ALL(uRam004f41c4) = 0xBF800000; ALL(piRam004f41ac);
ALL(piRam004f41c8); ALL(piRam004f4890); ALL(puRam004f45a4);
TEXT(s_cState_End_00241c90) TEXT(s_cState_Move_00241988) TEXT(s_cState_Reverse_00241c80) TEXT(s_cState_Wait_00241978) TEXT(s_cState_End_002ca8a4)
TEXT(s_cState_Move_002ca588) TEXT(s_cState_Reverse_002ca894) TEXT(s_cState_Wait_002ca578) TEXT(s_Fire_Gimos_004f41b8) TEXT(s_Ice_Gimos_004f4598)
TEXT(s_cState_Chase_004f45c8) TEXT(s_cState_Die_004f4884) TEXT(s_cState_Fall_004f45e8) TEXT(s_cState_Fixed_004f45f4) TEXT(s_cState_Melt_004f4604)
TEXT(s_cState_Reaction_004f4610) TEXT(s_cState_StartUp_004f45b8) TEXT(s_cState_Store_004f45d8) TEXT(s_cState_Wait_004f45ac)
static uint32_t made, animation; static int started;
uint32_t func_001E5F14(uint32_t self, uint32_t from) { CHECK(self && from); poison(); return made; }
uint32_t func_004FD464(uint32_t self, uint32_t from, uint32_t kind) { CHECK(self && from && !kind); poison(); return made; }
uint32_t func_0010A794(uint32_t part) { poison(); return part; }
uint32_t func_0010BAB4(uint32_t size) { CHECK(size == 0xA8 || size == 0x48); poison(); return animation; }
uint32_t func_0016A2FC(uint32_t p, int a, uint32_t b, int c) { CHECK(p == animation && a == 1 && !b && c == 1); poison(); return p; }
uint32_t func_0014E904(uint32_t self, int a, int b) { CHECK(self == made && a == 1 && b == 1); poison(); return animation; }
uint32_t func_00588BE4(uint32_t self) { CHECK(self == made); poison(); return 0; }
int func_00588BF0(uint32_t self, int n) { CHECK(self == made && n == 1); poison(); return 0; }
void func_0016898C(uint32_t p, uint32_t how) {
    CHECK(p == animation && U(how, 0) == 1 && U(how, 4) == 3 && U(how, 0x18) == 0xBF800000 && U(how, 0x1C) == 0x3F800000 && B(how, 0x20) == 0xFF);
    CHECK(U(how, 0x54) == 10 && !B(how, 0x58));
    started++; longjmp(enough, 1);
}
NOTHING(func_0054D89C) NOTHING(func_0014E428) NOTHING(func_00169688) NOTHING(func_0016A02C) NOTHING(func_00663810) NOTHING(func_00547724) NOTHING(func_0054D964)
NOTHING(func_004EDC9C) NOTHING(func_0054DDF4) NOTHING(func_004FB344) NOTHING(func_004FACA4) NOTHING(func_004FB468) NOTHING(func_004FABDC) NOTHING(func_004FB0A4)
NOTHING(func_004FB4E0) NOTHING(func_004FB30C) NOTHING(func_004FAC70) NOTHING(func_004FB408) NOTHING(func_004FAB60) NOTHING(func_004FB070) NOTHING(func_004FACD4)
NOTHING(func_00169608) NOTHING(func_00133870) float func_0058AC14(uint32_t self) { CHECK(self == made); poison(); return 1; }
NEVER(func_00100118) NEVER(func_0010BA78) NEVER(func_0010CEE0) NEVER(func_0010E3C4) NEVER(func_001512B4) NEVER(func_00168E9C) NEVER(func_00169A80) NEVER(func_001E5B90)
NEVER(func_001E5CEC) NEVER(func_0024100C) NEVER(func_00241164) NEVER(func_00324964) NEVER(func_003249E0) NEVER(func_0065F194) NEVER(func_002C9C78) NEVER(func_002C9DA0)
NEVER(func_0010BEC4) NEVER(func_002AF5FC) NEVER(func_002B1440) NEVER(func_004A7F00) NEVER(func_004EDAD0) NEVER(func_004F3574) NEVER(func_004F5BD8) NEVER(func_004FB4C4)
NEVER(func_004FBA18) NEVER(func_004FC218) NEVER(func_0066ACA4)
static void blend(void) {
    static uint32_t (*const MAKE[])(uint32_t, uint32_t) = {func_00241554, func_002CA184, func_004F3DBC};
    piRam004f41ac = piRam004f41c8 = DAT_004f417c = mem(); DAT_004f419c = mem();
    for (unsigned i = 0; i < 3; i++) {
        made = mem(); animation = mem(); U(animation, 0x14) = mem(); started = 0;
        for (uint32_t o = 0x2C0; o < 0x400; o += 4) U(made, o) = mem();                    /* (the model, whose +0x1C8 is asked for) */
        poison();
        if (!setjmp(enough)) MAKE[i](made, mem());
        CASE(i, started == 1);
    }
}

/* ---- a tree, and Link running into something */
void func_004D7538(uint32_t tree);
ALL(DAT_004d7894) = 0x3F000000; ALL(DAT_004d7898); ALL(DAT_004d789c); ALL(DAT_004d78a0); ALL(DAT_004d78a4); ALL(DAT_004d7b80); ALL(DAT_004d7b84) = 0x1F08;
ALL(DAT_004d7b88); ALL(DAT_004d7b8c);
static uint32_t link, tree; static int asked, shaken;
int func_0053F1CC(uint32_t who, uint32_t number) {                                          /* does Link run into this one? (0: into anything?) */
    CHECK(who == link && U(number, 0) == U(tree, 0x2CC)); asked++; poison(); return U(number, 0) == 0x1234 || !U(number, 0);
}
int func_004E0CC8(void) { shaken++; poison(); return 0; }
int func_0014E2A0(uint32_t self, uint32_t model, uint32_t place, uint32_t kind, int a, int b) {
    CHECK(self == tree && model && place && kind == 0x1F00 && !a && !b); poison(); return 0;
}
NOTHING(func_0034CA20) NOTHING(func_004CEAF0) NOTHING(func_002DFFF4) NEVER(func_004E0CA4) NEVER(func_004C66D8) NEVER(func_0052FCA4) NEVER(func_00548068)
static void trees(void) {
    uint32_t link_at = mem(), world = mem(), parts = mem();
    link = mem(); U(link_at, 0) = link; DAT_004d7b88 = link_at; DAT_004d7b80 = DAT_004d7b8c = mem(); DAT_004d78a0 = world; U(world, 0) = w(lowalloc(0x40000));
    U(U(world, 0), 0x3DBE4) = mem();
    for (int i = 0; i < 2; i++) {
        tree = mem(); U(tree, 0x61C) = 1; U(tree, 0x620) = parts; B(tree, 0x639) = 1; U(tree, 0x2CC) = i ? 0x1234 : 0x5678;
        B(parts, 0) = 1; U(parts, 8) = mem(); U(U(parts, 8), 0x2C) = 0x4000; U(parts, 12) = mem();
        asked = shaken = 0; poison(); func_004D7538(tree);
        CASE(i, asked == 1 && shaken == i && B(tree, 0x638) == i && U(U(parts, 8), 0x2C) == (i ? 0 : 0x4000));
    }
}

/* ---- Link frozen */
void func_00364A34(uint32_t self, uint32_t state);
ALL(DAT_00364dc8); ALL(DAT_00364dcc); ALL(DAT_00364dd0); ALL(DAT_00364dd4); ALL(DAT_00364dd8); ALL(DAT_00364ddc); ALL(DAT_00364de0); ALL(DAT_00364de4);
ALL(DAT_00364de8); ALL(DAT_00365100); ALL(DAT_0036510c); ALL(DAT_00365110); ALL(DAT_00365114); ALL(DAT_00365118); ALL(DAT_0036511c); ALL(DAT_00365120);
ALL(DAT_00365124); ALL(DAT_00365128); ALL(DAT_003654f4); ALL(DAT_003654f8); ALL(DAT_003654fc); ALL(DAT_00365500); ALL(DAT_00365504); ALL(DAT_00365508);
ALL(DAT_0036550c); ALL(DAT_00365860); ALL(DAT_00365864); ALL(DAT_00365868); ALL(DAT_0036586c); ALL(DAT_00365870); ALL(DAT_00365874); ALL(DAT_00365878);
ALL(DAT_0036587c); ALL(DAT_00365894); ALL(DAT_00365c14); ALL(DAT_00365c18); ALL(DAT_00365c1c); ALL(DAT_00365c20); ALL(DAT_00365c24); ALL(DAT_00365c28);
ALL(DAT_00365c2c); ALL(DAT_00365c30); ALL(_DAT_0036587c); TEXT(s_Valley_00365104) TEXT(s__SE_PV_RECOVER_ICE_0036587f) TEXT(s_cf_0036587f)
static uint32_t colour[2], model;
int func_001DE2E8(uint32_t m, uint32_t n, uint32_t c) { CHECK(m == model && n < 2); colour[n & 1] = U(c, 0); poison(); return 0; }
int func_001DE2B0(uint32_t m, int on) { CHECK(m == model && on == 1); poison(); return 0; }
int func_001DCF28(uint32_t m, int on) { CHECK(m == model && on == 1); poison(); return 0; }
NOTHING(func_002D55E8) NOTHING(func_0052E8A0) NEVER(func_00165E28) NEVER(func_001DC4C8) NEVER(func_001DC928) NEVER(func_001DE330) NEVER(func_0014D994) NEVER(func_0028C76C) NEVER(func_002D1418)
NEVER(func_002D404C) NEVER(func_002D55D0) NEVER(func_004A1B9C) NEVER(func_004CDA44) NEVER(func_004D838C) NEVER(func_004EAF8C) NEVER(func_004EB8A8) NEVER(func_0051D2CC)
NEVER(func_0052EE94) NEVER(func_0053EDD8) NEVER(func_0054C9CC) NEVER(func_00552FC0) NEVER(func_00115C54)
static void frozen(void) {
    uint32_t self = mem(); model = mem(); U(self, 0x28) = model;
    for (uint32_t o = 0x2C; o < 0x54; o += 4) U(self, o) = mem();
    poison(); func_00364A34(self, 0x21);
    CHECK(colour[0] == 0xFF804080 && colour[1] == 0xFFFFCC93);
}

/* ---- a box that grows with each point */
void func_002E11AC(uint32_t box, uint32_t point, float number, float size);
static void box(void) {
    static const uint32_t SEEN[] = {0, 1, 0x80000000, 0x80000001};
    for (unsigned i = 0; i < 4; i++) {
        uint32_t b = mem(), p = mem();
        for (int k = 0; k < 3; k++) { F(b, 4 * k) = -1; F(b, 12 + 4 * k) = 1; F(p, 4 * k) = 3; }
        U(b, 0x1C) = SEEN[i]; F(b, 0x20) = 1; poison(); func_002E11AC(b, p, 0, 2);
        CASE(i, F(b, 0) == (SEEN[i] ? -1 : 3) && F(b, 12) == 3 && U(b, 0x1C) == SEEN[i] && F(b, 0x20) == 2);
    }
}

/* ---- a height that comes to another one over a distance */
int func_0012615C(uint32_t self);
ALL(DAT_0012637c) = 0x3D4CCCCD; ALL(DAT_00126380) = 0x3D75C28F; ALL(DAT_00126384) = 0x41855556; ALL(DAT_00126388); ALL(DAT_0012638c); ALL(DAT_00126390);
ALL(DAT_00126394); ALL(DAT_00126398); ALL(DAT_0012639c) = 0x3C23D70B;
static uint32_t goal;
uint32_t func_0051DAA4(uint32_t self) { CHECK(self); poison(); return goal; }
int func_00115C70(uint32_t d, uint32_t a, uint32_t b) { for (int k = 0; k < 12; k += 4) F(d, k) = F(a, k) - F(b, k); poison(); return (int)d; }
NOTHING(func_0068C690) NOTHING(func_0014FAFC) NOTHING(func_0052FBA0) NOTHING(func_00656650) NEVER(func_0058A1F4) NEVER(func_00100174)
static void root(void) {
    uint32_t self = mem(); goal = mem(); U(self, 0x8BC) = 1; DAT_0012638c = mem(); int other = 0;
    for (int i = 0; i < 1000; i++) {
        float x = 1 + i * 0.013f, z = 2 + i * 0.007f;
        F(self, 0x3D0) = x; F(self, 0x3D4) = 0; F(self, 0x3D8) = z; F(goal, 0) = F(goal, 8) = 0; F(goal, 4) = 1;
        volatile float zz = z * z, xx = x * x, sum = xx + zz, r = sqrtf(sum), length = r * F(w(&DAT_00126384), 0), step = 1 / length;
        volatile float inside = (float)(sqrt((double)sum) * F(w(&DAT_00126384), 0)), wrong = 1 / inside;
        other += step != wrong; poison(); func_0012615C(self);
        CASE(i, F(self, 0x3D4) == step);
        if (fails > 9) break;
    }
    CHECK(other > 100);                                                                    /* (the numbers do show it) */
}

static void *all(void *unused) { (void)unused; blend(); trees(); frozen(); box(); root(); return NULL; }
int main(void) {
    pthread_attr_t a; pthread_t t; void *stack = lowalloc(0x100000);                       /* (locals' addresses are words of the texts) */
    setvbuf(stdout, NULL, _IONBF, 0);
    pthread_attr_init(&a);
    if (pthread_attr_setstack(&a, stack, 0x100000) || pthread_create(&t, &a, all, NULL)) { perror("found_18"); return 1; }
    pthread_join(t, NULL);
    printf("found_18: %s\n", fails ? "FAILED" : "ok");
    return fails != 0;
}
