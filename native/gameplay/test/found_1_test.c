/* Checks for what the side-by-side check found in 0010C1B8..00227894 (BOOT_LOG 250), expected values from the EU disassembly:
 *   002048A0 a blow at a buzz blob: current for Link unless the byte +4 behind +0x510 is 5..9, without a sign (EU 2048EC).
 *   0011F468 speed of the next ball in the batting game: two tables, one after the other in the same words (EU 11F594..11F60C).
 *   00113F2C how the particles of an emitter move: 0..7 from gravity, air, "bound to the emitter" (EU 11407C..1140D0).
 *   00135A6C the barrier: the place of its model is a copy on the stack (EU 135B2C..135B38).
 *   001D2078 a running chicken sways: the vector (sine * 0.06, 0, 0) of EU 1D2384..1D23DC. And a wall pushes it: how fast its
 *            animation goes then is a root, rounded three times (EU 1D2558..1D2564).
 *   0020045C a jellyfish looks at its parent: +0x328 minus +0x7B8, compared with a sign (EU 200530 cmp, 200534 bgt).
 *   00202014 makes a jellyfish: one frame's part of its first wait is a float, not the whole number of it (EU 20248C, 202490).
 *   0020CC0C EnemyDeguRock picks a place: the roots are floats, equal ones mean "the second" (EU 20CCD4..20CCF4).
 *   00215694 EnemyHockBock goes back to a state: the byte has a sign (EU 21569C ldrsb).
 *   00227894 EnemyTogegoma turns: a * (b * c), not (a * b) * c (EU 2279A0, 2279AC, 227A34, 227A38).
 * poison() (poison.h) makes what a text forgets to set a known wrong value. On -m64 the texts go through tools/ptr32.py
 * --native, as tools/link64.sh does it, and run on a stack below 4 GiB. */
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
#define H(o, off) (*(uint16_t *)(uintptr_t)((o) + (off)))
#define B(o, off) (*(uint8_t *)(uintptr_t)((o) + (off)))
static uint32_t mem(void) { return w(lowalloc(0x2000)); }
static uint32_t word(uint32_t x) { uint32_t m = mem(); U(m, 0) = x; return m; }
static uint32_t bits(float f) { uint32_t u; memcpy(&u, &f, 4); return u; }
static uint32_t seed = 1;
static uint32_t rnd(void) { seed = seed * 1664525 + 1013904223; return seed ^ seed >> 15; }
static float frnd(void) { return (rnd() >> 8) * 0x1p-24f; }

/* one stand-in for several functions under test: who is asked for what */
static uint32_t self_, model_, angle_, random_, rng_;
static int nmodel, nturn;
int func_004CEAF0(uint32_t m) { CHECK(m == model_); nmodel++; poison(); return 0; }
int func_00169A80(uint32_t a) { (void)a; poison(); return 0; }
int func_00168E9C(uint32_t a, uint32_t m, int on) { (void)a; (void)m; (void)on; poison(); return 0; }
int func_0034CA24(uint32_t a) { (void)a; poison(); return 0; }
int func_0014E2A0(uint32_t s) { CHECK(s == self_); poison(); return 0; }
int func_00352210(uint32_t a) { (void)a; CHECK(0); return 0; }
int func_00111A64(uint32_t r) { CHECK(r == rng_); poison(); return (int)random_; }
int func_0010BEC4(uint32_t sm, uint32_t i, uint32_t *name) { (void)sm; (void)i; (void)name; poison(); return 0; }
int func_0010BEB4(uint32_t a, uint32_t b) { (void)a; (void)b; CHECK(0); return 0; }
int func_004FABDC(uint32_t s, uint32_t a, uint32_t b, int c);
int func_0010CEE0(uint32_t n) { (void)n; poison(); return 0; }
int func_00100118(void) { CHECK(0); return 0; }
int func_00100174(uint32_t a) { (void)a; CHECK(0); return 0; }
static void (*turn)(float *v, uint32_t a);
int func_004D7F70(float *v, uint32_t a) { nturn++; turn(v, a); poison(); return 0; }

/* ---- a blow at a buzz blob */
uint32_t func_002048A0(uint32_t self, uint32_t blow, uint32_t hit);
uint32_t DAT_00204ab8, DAT_00204abc;
static uint32_t link_; static int hurt, nhurt;
int func_0053F7A8(uint32_t l) { CHECK(l == link_); poison(); return 0; }
int func_00291E20(uint32_t l, int n) { CHECK(l == link_); hurt = n; nhurt++; poison(); return 0; }
static void blob(void) {
    link_ = mem(); DAT_00204ab8 = word(link_);
    for (int k = 0; k < 34; k++) {
        int kind = k < 32 ? k : k == 32 ? 128 : 255, none = kind >= 5 && kind <= 9;                    /* EU 2048EC..2048F4 */
        uint32_t s = mem(), hit = mem();
        U(s, 0x420) = mem(); B(U(s, 0x420), 0x22) = 6; H(U(s, 0x420), 0x30) = 8; U(s, 0x510) = mem(); B(U(s, 0x510), 4) = kind;
        U(s, 0x908) = mem(); U(s, 0x910) = mem(); B(s, 0x8F4) = 2; B(hit, 0x24) = k & 1 ? 5 : 8; nhurt = hurt = 0; poison();
        uint32_t r = func_002048A0(s, 0x15, hit);
        CHECK(r == (none ? 0x15 : 0)); CHECK(nhurt == !none && hurt == (none ? 0 : -8));               /* EU 204930..20493C */
        CHECK(B(s, 0x8F4) == (none ? 2 : 5) && B(s, 0x8F5) == (none ? 0 : 2) && U(s, 0x5A0) == (none ? 0x80 : 0));
    }
}

/* ---- the balls get faster */
float func_0011F468(int balls, int level);
float DAT_0011f69c = 0, DAT_0011f6a0 = 1, DAT_0011f6a4 = 3, DAT_0011f6b0 = 0x1p-32f; uint32_t DAT_0011f6a8, DAT_0011f6ac;
static const float SLOW[4] = {0.13f, 0.35f, 0.35f, 0.3f}, FAST[4] = {0.54f, 0.65f, 0.75f, 0.5f},
    C1[4] = {5, 2, 2, 2.5f}, C2[4] = {0.8f, 0.7f, 0.6f, 0.5f}, C3[4] = {0.5f, 0.25f, 0.5f, 0.75f};
    /* EU 006A2018.., 006A2078.. */
static const int LIMIT[4] = {10, 12, 18, 12};
static int level_, ncurve; static float t_;
int func_004378FC(int level) { CHECK(level == level_); poison(); return LIMIT[level > 3 ? 3 : level]; }
float func_003E19E8(float a, float b, float c, float d, float t) {
    int k = level_ > 3 ? 3 : level_; float s = ncurve ? C3[k] : 1;
    CHECK(a == 0 && b == C1[k] * s && c == s && d == C2[k] * s && t == t_);
    return ncurve++ ? 0.25f + t / 2 : t * t;
}
static void batting(void) {
    uint32_t t = mem(), game = mem();
    memcpy(&F(t, 0xB4), SLOW, 16); memcpy(&F(t, 0xC4), FAST, 16);
    memcpy(&F(t, 0x114), C1, 16); memcpy(&F(t, 0x124), C2, 16); memcpy(&F(t, 0x134), C3, 16);
    DAT_0011f6a8 = t; DAT_0011f6ac = word(game); rng_ = game + 0x660;
    for (int l = 0; l < 5; l++) for (int n = -1; n < 20; n++) for (int r = 0; r < 3; r++) {
        int k = l > 3 ? 3 : l; level_ = l; ncurve = 0; random_ = r ? r == 1 ? 0x40000000 : 0xFFFFFF00 : 0;
        t_ = n < 0 ? 0 : n > LIMIT[k] ? 1 : (float)n / LIMIT[k]; poison();
        float got = func_0011F468(n, l), c1 = t_ * t_, c2 = 0.25f + t_ / 2;
        float lo = SLOW[k] + (FAST[k] - SLOW[k]) * (c2 * c1), hi = SLOW[k] + (FAST[k] - SLOW[k]) * c1; /* EU 11F60C, 11F66C */
        CHECK(fabsf(got - (lo + (hi - lo) * ((float)random_ * 0x1p-32f))) < 1e-6f && ncurve == 2);
    }
}

/* ---- the particles of an emitter */
uint32_t func_00113F2C(uint32_t emitter);
float DAT_00114108 = 0;
static void particles(void) {
    for (int i = 0; i < 48; i++) {
        uint32_t e = mem(), r = mem(); int gravity = i & 1, air = i >> 1 & 1, bound = i >> 2 & 1;
        static const uint8_t WAY[8] = {0, 1, 2, 4, 3, 5, 6, 7};                                        /* bound, air, gravity */
        U(e, 0xD8) = r; if (gravity) F(r, 0x304 + 4 * (i / 8 % 3)) = -0.5f;
        F(r, 0x300) = air ? 0.9f : 1; U(e, 0xC8) = bound ? 2 : i / 8 & 1; B(e, 0x2A8) = 0x55; poison();
        func_00113F2C(e);
        CHECK(B(e, 0x2A8) == WAY[i & 7]);
        CHECK(B(e, 0x2A9) == 0 && B(e, 0x2AA) == 0);
    }
}

/* ---- the barrier */
uint32_t func_00135A6C(uint32_t self);
uint32_t DAT_00135b9c;
static uint32_t state_; static int nstate, nplace; static float place[3];
static int in_state(uint32_t o) { CHECK(o == state_); nstate++; poison(); return 0; }
float func_004D8AEC(uint32_t m, uint32_t a, const float *at) {
    CHECK(m == model_ + 0x80 && a == angle_); memcpy(place, at, 12); nplace++; poison(); return 1;
}
static void barrier(void) {
    for (int i = 0; i < 4; i++) {
        uint32_t s = self_ = mem(), add = mem(); model_ = mem(); angle_ = 0x40000000u * i; state_ = s;
        U(s, 0x4CC) = s; U(s, 0x4D4) = mem(); B(s, 0x4BC) = i; U(U(s, 0x4D4), 8 * i) = w((void *)in_state);
        U(s, 0x4EC) = model_; U(s, 0x3E8) = angle_; DAT_00135b9c = add;
        for (int k = 0; k < 3; k++) { F(s, 0x3D0 + 4 * k) = 100 + 10 * k + i; F(add, 4 * k) = k + 0.25f; place[k] = 0; }
        nstate = nplace = nmodel = 0; poison();
        func_00135A6C(s);
        CHECK(nstate == 1 && nplace == 1 && nmodel == 1 && U(s, 0x4B8) == 1 && U(model_, 0x164) == 0x40000000);
        for (int k = 0; k < 3; k++) CHECK(place[k] == 100 + 10 * k + i + k + 0.25f);                   /* EU 135B28..135B54 */
    }
}

/* ---- a chicken runs */
uint32_t func_001D2078(uint32_t self);
uint32_t DAT_001d24e4, DAT_001d24e8, DAT_001d24ec, DAT_001d24f0, DAT_001d2500 = 0x471C7180, DAT_001d2508, DAT_001d2510 = 0xDDF,
    DAT_001d2514 = 0x1608, DAT_001d2518 = 0x170C, DAT_001d2600, DAT_001d2604;
float DAT_001d24f4 = 0, DAT_001d24f8 = 0.0125f, DAT_001d24fc = -0.8f, DAT_001d2504 = 0x1p-24f, DAT_001d250c = 0.06f,
    DAT_001d251c = 1, DAT_001d2608 = 0.5f, DAT_001d260c = 10, DAT_001d2610 = 1.5f;
static float sway[3];
static void turn_quarter(float *v, uint32_t a) { CHECK(a == angle_); memcpy(sway, v, 12); v[2] = v[0]; v[0] = 0; }
static float push[3]; static int npush;
int func_0014FA44(uint32_t s, uint32_t out) { CHECK(s == self_); memcpy(&F(out, 0), push, 12); poison(); return 0; }
int func_0014FAFC(uint32_t s, uint32_t a, float x) { CHECK(s == self_ && a == angle_ && x == 0.5f); poison(); return 0; }
int func_00172210(uint32_t a) { (void)a; CHECK(0); return 0; }
int func_001CFB38(uint32_t s, uint32_t a) { CHECK(s == self_ && a == 0xDDF); poison(); return 0; }
int func_001CFBC4(uint32_t s) { CHECK(s == self_); poison(); return 0x77; }
int func_001D134C(uint32_t s) { CHECK(s == self_); poison(); return 0; }
int func_0051D2F4(uint32_t at, uint32_t to, uint32_t most, uint32_t least, float part) {
    CHECK(at == self_ + 0x3E8 && to == 0x4444 && most == 0x5555 && least == 0x66 && part == 0.5f); npush++; poison(); return 0;
}
int func_00520FC0(void) { poison(); return (int)link_; }
int func_0052107C(uint32_t s) { CHECK(s == self_); poison(); return 0; }
int func_005568E8(uint32_t a) { (void)a; CHECK(0); return 0; }
int func_005569C8(uint32_t a) { (void)a; CHECK(0); return 0; }
int func_00556D04(uint32_t a) { (void)a; poison(); return 0; }
int func_00556D48(uint32_t a) { (void)a; poison(); return 0; }
int func_00556D7C(uint32_t a) { (void)a; poison(); return 0; }
int func_00556DC0(uint32_t a) { (void)a; poison(); return 0; }
int func_00588BF0(uint32_t s) { (void)s; CHECK(0); return 0; }
int func_00588C14(uint32_t s) { (void)s; CHECK(0); return 0; }
int func_0065C598(uint32_t s) { (void)s; CHECK(0); return 0; }
int func_0068C690(const float *v) { CHECK(v[0] == push[0] && v[2] == push[2]); poison(); return 0x4444; }
/* the game's table at EU 006C3AB8: sine, its slope, cosine, its slope */
static uint32_t circle(void) {
    static uint32_t t; if (t) return t;
    t = mem();
    for (int i = 0; i < 256; i++) {
        double a = i * M_PI / 128, b = (i + 1) * M_PI / 128;
        F(t, 16 * i) = sin(a); F(t, 16 * i + 4) = sin(b) - sin(a);
        F(t, 16 * i + 8) = cos(a); F(t, 16 * i + 12) = cos(b) - cos(a);
    }
    return t;
}
static void chicken(void) {
    uint32_t s = self_ = mem(); link_ = mem(); state_ = s + 0x40; angle_ = 0x12345678; turn = turn_quarter;
    DAT_001d24e4 = word(0x99); DAT_001d2508 = circle();
    U(s, 0x518) = mem(); U(U(s, 0x518), 16) = w((void *)in_state); U(U(s, 0x518), 20) = 0x80; U(s, 0x510) = s; B(s, 0x500) = 2;
    U(s, 0x4F8) = mem(); U(U(s, 0x4F8), 0x14) = mem(); U(s, 0x524) = mem(); U(s, 0x3E8) = angle_; F(s, 0x5C4) = 0.5f;
    H(s, 0x5C2) = 3; F(s, 0x3D8) = 50;
    float z = 50;
    for (int i = 1; i < 40; i++) {
        nstate = nturn = 0; F(s, 0x3DC) = 0.125f; F(s, 0x3E0) = 0; poison();
        CHECK(func_001D2078(s) == 0x77 && nstate == 1);
        int n = i - 2;                                       /* EU 1D2370: only when the count has come to 0 */
        CHECK(H(s, 0x5C0) == (n > 0 ? n : 0) && nturn == (n > 0) && F(s, 0x3D0) == 0.125f * i);
        if (n > 0) {
            float want = (float)(sin((uint32_t)(n * 0x471C7180u) * (M_PI / 0x80000000u)) * 0.06);
            CHECK(fabsf(sway[0] - want) < 1e-5f && sway[1] == 0 && sway[2] == 0); z += want;           /* EU 1D23C8..1D23DC */
        }
        CHECK(fabsf(F(s, 0x3D8) - z) < 1e-3f);
    }
    /* beside a wall: EU 1D2520..1D25A0 */
    DAT_001d2600 = word(0x5555); DAT_001d2604 = 0x66; int before = fails;
    for (int i = 0; i < 2000 && fails < before + 20; i++) {
        float far = i & 1 ? 0.07f : 0.02f; H(s, 0x5C2) = 100; npush = 0;
        for (int k = 0; k < 3; k++) { F(s, 0x3D0 + 4 * k) = 0; F(s, 0x3DC + 4 * k) = 0; push[k] = k == 1 || i == 0 ? 0 : (frnd() - 0.5f) * 2 * far; }
        poison(); func_001D2078(s);
        float r = sqrtf(push[0] * push[0] + push[2] * push[2]), v = r * 10; v = v + 1; if (v > 1.5f || i == 0) v = i ? 1.5f : 1;
        CHECK(F(U(U(s, 0x4F8), 0x14), 0x10) == v && npush == (i != 0));
        CHECK(F(s, 0x3D0) == push[0] * 0.5f && F(s, 0x3D8) == push[2] * 0.5f);
    }
    for (int k = 0; k < 3; k++) push[k] = 0;
}

/* ---- a jellyfish looks at its parent */
void func_0020045C(uint32_t self);
uint32_t DAT_00200548, DAT_0020054c, DAT_00200550, DAT_00200554, DAT_00200558;
static uint32_t parent_, mgr_; static int isone;
int func_0052FBDC(uint32_t list, int id, int z) {
    CHECK(list == mgr_ + 0x3DBBC && id == -7 && z == 0); poison(); return (int)parent_;
}
static int is_a(uint32_t o, uint32_t type) { CHECK(o == parent_ && type == DAT_00200554); poison(); return isone; }
static void jelly_check(void) {
    /* {+0x328, +0x7B8, is there one?, of the right kind?, bit 0x2000} */
    static const int T[][5] = {{5, 0, 1, 1, 0}, {5, 3, 1, 1, 0}, {5, 4, 1, 1, 1}, {5, 5, 1, 1, 1}, {5, 6, 1, 1, 1},
                               {5, 300, 1, 1, 1}, {0, 1, 1, 1, 1}, {-3, -9, 1, 1, 0}, {5, 0, 0, 1, 1}, {5, 0, 1, 0, 1}};
    mgr_ = 0x10000000; DAT_0020054c = word(mgr_); DAT_00200550 = word(1); DAT_00200554 = mem();
    for (unsigned i = 0; i < sizeof T / sizeof *T; i++) {
        const int *t = T[i]; uint32_t s = mem(), p = mem(); parent_ = t[2] ? p : 0; isone = t[3];
        U(p, 0) = word(w((void *)is_a)); U(p, 0x328) = t[0]; H(p, 0x7B8) = t[1];
        H(s, 0x5E) = -7; F(s, 8) = 3; poison(); func_0020045C(s);
        CHECK(U(s, 0x59C) == (t[4] ? 0x2000 : 0));                                                     /* EU 20052C..200540 */
        CHECK(F(s, 0x3D0) == 3 && U(s, 0x934) == (t[2] && t[3] ? (uint32_t)(t[0] - t[1]) : 0));
    }
}

/* ---- a jellyfish is made */
uint32_t func_00202014(uint32_t self, uint32_t place, uint32_t profile);
float fRam00202374 = 0, fRam00202378 = 2, fRam0020237c = 3, fRam00202380 = 4, fRam00202a58, fRam00202a5c, fRam00202be8,
    fRam00202bec, fRam00202bf0 = 1, fRam00202bfc;
uint32_t iRam002029a0 = 0x35A, uRam0020235c, uRam00202a54, uRam00202c00, uRam00202c04, piRam00202358, piRam00202360,
    piRam00202994, piRam00202998, puRam0020299c, puRam00202be4, puRam00202bf4, DAT_0020232c, DAT_00202330, DAT_00202334,
    DAT_00202338, DAT_0020233c, DAT_00202340, DAT_00202344, DAT_00202348, DAT_0020234c, DAT_00202350, DAT_00202354, _DAT_00202bf8;
#define NAME(n) char n[1]
NAME(s_cState_After_002029f0); NAME(s_cState_Appear2_002029c0); NAME(s_cState_Appear_002029b0); NAME(s_cState_Check_00202a1c);
NAME(s_cState_Die_00202a10); NAME(s_cState_PostAppeal_00202a40); NAME(s_cState_PreAppeal_00202a2c);
NAME(s_cState_Reaction_00202a00); NAME(s_cState_Ready_002029d0); NAME(s_cState_Spark_002029e0); NAME(s_cState_Walk_002029a4);
int func_004FD464(uint32_t s) { CHECK(s == self_); poison(); return (int)s; }
int func_0010A794(uint32_t sm) { CHECK(sm == self_ + 0x8DC); poison(); return (int)sm; }
int func_0010BA78(uint32_t n) { CHECK(n && n <= 0x100); uint32_t m = mem(); poison(); return (int)m; }
int func_002B1440(uint32_t s) { CHECK(s == self_); poison(); return 0; }
int func_002B1FB4(uint32_t s) { CHECK(s == self_); poison(); return 0; }
int func_004F5BD8(uint32_t s) { CHECK(s == self_); poison(); return 0; }
int func_004F87F8(uint32_t s) { CHECK(s == self_); poison(); return 0; }
int func_004F8864(uint32_t s) { CHECK(s == self_); poison(); return 0; }
int func_004FAC70(uint32_t s) { CHECK(s == self_); poison(); return 0; }
int func_004FACA4(uint32_t s) { CHECK(s == self_); poison(); return 0; }
int func_004FB070(uint32_t s) { CHECK(s == self_); poison(); return 0; }
int func_004FB30C(uint32_t s) { CHECK(s == self_); poison(); return 0; }
int func_004FB344(uint32_t s) { CHECK(s == self_); poison(); return 0; }
void func_004FB408(uint32_t s) { CHECK(s == self_); poison(); }
int func_004FB468(uint32_t s) { CHECK(s == self_); poison(); return 0; }
int func_004FB4C4(uint32_t s) { CHECK(s == self_); poison(); return 0; }
int func_004FBA18(uint32_t s) { CHECK(s == self_); poison(); return 0; }
int func_004FC78C(uint32_t s) { CHECK(s == self_); poison(); return 0; }
int func_0054DDF4(uint32_t s) { CHECK(s == self_); poison(); return 0x66; }
int func_00588BE4(uint32_t s) { CHECK(s == self_); poison(); return 1; }
int func_0058A468(uint32_t s) { CHECK(s == self_); poison(); return 1; }
int func_0058A7D4(void) { poison(); return (int)rng_; }
uint32_t func_0065D120(uint32_t sm) { CHECK(sm == self_ + 0x8DC); poison(); return 0; }
static void jelly_made(void) {
    rng_ = mem(); DAT_00202338 = bits(1); DAT_0020233c = mem(); DAT_00202348 = word(mem()); DAT_0020234c = mem();
    DAT_00202354 = mem();
    piRam00202358 = word(2); piRam00202360 = word(3); piRam00202994 = word(4); piRam00202998 = word(5); DAT_00202344 = word(6);
    puRam00202be4 = mem(); puRam00202bf4 = mem();
    for (int i = 0; i < 4; i++) {
        uint32_t s = self_ = mem(), at = mem(); random_ = 0x40000000u * i; U(s, 0x424) = mem(); F(s, 0x8C4) = -1; poison();
        CHECK(func_00202014(s, at, 0x88) == s);
        int frames = i < 2 ? 120 : 180;                                                                /* EU 202464..202478 */
        CHECK(U(s, 0x8BC) == 0 && U(s, 0x8C0) == (uint32_t)frames && F(s, 0x8C4) == 1.0f / frames);    /* EU 202484..202498 */
        CHECK(U(U(s, 0x424), 0x2C) == 0x40000 && U(s, 0x910) == 0x66);
    }
}

/* ---- two places beside Link */
uint32_t func_0020CC0C(uint32_t self);
uint32_t DAT_0020cd40 = 0x15555540;
static float to[2][3]; static int nanim;
static void turn_to(float *v, uint32_t a) {                  /* the first call turns by +30 degrees, the second by -30 */
    int k = nturn - 1; CHECK(k < 2 && a == (k ? 0u - 0x15555540u : 0x15555540u)); memcpy(v, to[k & 1], 12);
}
int func_004FABDC(uint32_t s, uint32_t a, uint32_t b, int c) {
    CHECK(s == self_ && c == 0 && ((a == 0xD && b == 6) || (a == 0 && b == 0xFFFFFFFF))); nanim++; poison(); return 1;
}
static void two_places(void) {
    /* {x, z of the first, x, z of the second, is it the first?}; EnemyDeguRock and Link both at 0 */
    static const float T[][5] = {{3, 4, 3, 3, 1}, {3, 3, 3, 4, 0}, {3, 4, 4, 3, 0}, {1, 3.6e-4f, 1, 0, 0}, {1, 0, 1, 3.6e-4f, 0},
                                 {2, 0.003f, 2, 0, 1}, {3.3964982f, 0, 2.31f, 2.49f, 0}};
    for (unsigned i = 0; i < sizeof T / sizeof *T; i++) {
        const float *t = T[i]; self_ = mem(); link_ = mem(); turn = turn_to; nturn = nanim = 0;
        for (int k = 0; k < 2; k++) { to[k][0] = t[2 * k]; to[k][1] = 7 + k; to[k][2] = t[2 * k + 1]; }
        if (i == 3) CHECK(1 + 3.6e-4f * 3.6e-4f > 1 && sqrtf(1 + 3.6e-4f * 3.6e-4f) == 1);         /* the root rounds it away */
        if (i == 6) CHECK(sqrt(t[2] * t[2] + t[3] * t[3]) < t[0] && sqrtf(t[2] * t[2] + t[3] * t[3]) == t[0]);  /* or up */
        poison(); func_0020CC0C(self_);
        const float *q = to[t[4] ? 0 : 1];
        CHECK(B(self_, 0xC78) == t[4] && nturn == 2 && nanim == 1);                                    /* EU 20CCE8..20CD04 */
        CHECK(F(self_, 0xC7C) == q[0] && F(self_, 0xC80) == q[1] && F(self_, 0xC84) == q[2]);
    }
}

/* ---- back to the state before */
uint32_t func_00215694(uint32_t self);
uint32_t DAT_002156b0 = 0x8C1;
static int to_state;
void func_0065D9FC(uint32_t sm, int state) { CHECK(sm == self_ + 0x8BC); to_state = state; poison(); }
static void back(void) {
    static const int8_t T[] = {-1, 0, 1, 5, 127, -128};
    for (unsigned i = 0; i < sizeof T; i++) {
        self_ = mem(); B(self_, 0x8C1) = T[i]; to_state = 99; poison(); func_00215694(self_); CHECK(to_state == T[i]);
    }
}

/* ---- the top turns */
uint32_t func_00227894(uint32_t self);
float DAT_00227aa4 = 0, DAT_00227aa8 = 7, DAT_00227aac = 5, DAT_00227ab0 = 3, DAT_00227ab4 = 40, DAT_00227ab8 = 11930464,
    DAT_00227abc = 1 / 120.f, DAT_00227ac0 = 0.2f, DAT_00227ac4 = 1, DAT_00227ac8 = 0.05f, DAT_00227acc = 0x1p-24f;
uint32_t DAT_00227ad0;
static int lean[2], nlean;
int func_00491E80(uint32_t m, int x, int y, int z) {
    CHECK(m == model_ + 0x80 && y == 0); lean[0] = x; lean[1] = z; nlean++; poison(); return 0;
}
static void top(void) {
    DAT_00227ad0 = circle(); int before = fails;
    for (int i = 0; i < 2000 && fails < before + 20; i++) {
        static uint32_t s; if (!s) { s = mem(); model_ = mem(); }
        self_ = s; U(s, 0x594) = model_; float speed = frnd() * 0.5f, grow = frnd(), size = frnd() * 7; uint32_t from = rnd();
        F(s, 0x6FC) = speed; F(s, 0x6F8) = size; F(s, 0x6CC) = grow; U(s, 0x6C8) = from; nlean = nmodel = 0; poison();
        func_00227894(s);
        size = size + (0 - size) * 0.2f; grow = grow + (1 - grow) * 0.05f; float a = speed * 40; a = a * 11930464; a = grow * a;
        uint32_t want = from + (uint32_t)(int)a, e = DAT_00227ad0 + (want >> 24) * 16;                 /* EU 2279A0..2279BC */
        float f = (float)(want & 0xFFFFFF) * 0x1p-24f;
        float sn = (F(e, 0) + F(e, 4) * f) * 11930464 * size, cs = (F(e, 8) + F(e, 12) * f) * 11930464 * size;
        CHECK(U(s, 0x6C8) == want && nlean == 1 && nmodel == 1);
        CHECK(lean[0] == (int)cs && lean[1] == (int)sn);                                               /* EU 2279F0..227A48 */
    }
}

static void *run_all(void *x) {
    blob(); batting(); particles(); barrier(); chicken(); jelly_check(); jelly_made(); two_places(); back(); top(); return x;
}
int main(void) {
    setvbuf(stdout, NULL, _IONBF, 0);
#if defined(__x86_64__)
    pthread_attr_t a; pthread_t t; pthread_attr_init(&a); pthread_attr_setstack(&a, lowalloc(1 << 20), 1 << 20);
    if (pthread_create(&t, &a, run_all, NULL)) return 2;
    pthread_join(t, NULL);
#else
    run_all(NULL);
#endif
    if (!fails) printf("found_1: ok\n");
    return fails != 0;
}
