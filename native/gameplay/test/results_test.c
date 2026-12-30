/* Checks for what a converted text had lost on its way out or in (BOOT_LOG 249), expected values from the EU disassembly:
 *   0024E128 "is this actor updated in this frame?" of the volcano on Death Mountain (ObjMeganeLava): EU 0024E1D8 jumps to
 *            004ECEB0, which answers 1 when no event is running (EU 004ECEA0); the text answered 0.
 *   001E78AC the step Link takes at his first weather vane (AreaFirstSave): the negated x or z of EU 001E7948 / 001E798C is for the
 *            angle only; the text wrote it back into the vector that is added to his position (EU 001E7A0C).
 *   002B3834 a salamander turns round when it faces a place, given by value in s0, s1, s2 (EU 002B381C); the text had no such
 *            parameter. Called here with a struct, as its caller 002B49A0 does.
 *   00311C94 which way a talk with Ravio goes on: 0, 1, 2 or 3 (EU 00311CF0, 00311D20, 00311D84); the text was a bool, 2 and 3
 *            came out as 1.
 * poison() (poison.h) makes a missing argument a known wrong value. On -m64 the texts go through tools/ptr32.py --native, as
 * tools/link64.sh does it, and run on a stack below 4 GiB. */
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
#define B(o, off) (*(uint8_t *)(uintptr_t)((o) + (off)))
static uint32_t mem(void) { return w(lowalloc(0x2000)); }
static uint32_t word(uint32_t x) { uint32_t m = mem(); U(m, 0) = x; return m; }

/* ---- the volcano */
uint32_t func_0024E128(uint32_t self);
uint32_t DAT_0024e1dc, DAT_0024e1e0 = 0x43C80000 /* 400.0 */, iRam0024e1e4 = 0x41300000 /* 11.0 */, puRam0024e1e8, piRam0024e1ec, DAT_004eceb0;
static uint32_t volcano, event_, link_, area_; static float dist; static int answer, nask, nshow, shown, nfind;
float func_0051D588(uint32_t area, float *at) { CHECK(area == area_ && w(at) == volcano + 0x3D0); poison(); return dist; }
int func_004CF478(uint32_t model, int on) { CHECK(model == 0x77); shown = on; nshow++; poison(); return 0; }
uint32_t func_00520FC0(void) { poison(); return link_; }
int func_005841D8(uint32_t mgr, uint32_t id) { CHECK(id == 0x99 && mgr == U(piRam0024e1ec, 0)); nfind++; poison(); return 41; }
int func_00584B1C(uint32_t event, uint32_t actor) { CHECK(event == event_ && actor == volcano); nask++; poison(); return answer; }
/* EU 004ECE88..004ECEB0: 1 without an event, or without its +0x44 (moveq r0, #1), else 00584B1C(event, actor) */
int func_004ECEB0(uint32_t actor) {
    uint32_t e = U(DAT_004eceb0, 0);
    if (e == 0 || U(e, 0x44) == 0) { poison(); return 1; }
    return func_00584B1C(e, actor);
}
static void lava(void) {
    /* {event, its +0x44, what it answers, what the game returns} */
    static const int T[][4] = {{0, 0, 5, 1}, {1, 0, 5, 1}, {1, 1, 0, 0}, {1, 1, 1, 1}};
    for (int i = 0; i < 12; i++) {
        const int *t = T[i % 4]; uint32_t field = mem(), o = w(lowalloc(0x40000));
        volcano = mem(); link_ = mem(); area_ = 0x55; event_ = t[0] ? mem() : 0; if (event_) U(event_, 0x44) = t[1] ? 0x66 : 0;
        U(field, 0x18) = area_; DAT_0024e1dc = word(field); DAT_004eceb0 = word(event_); puRam0024e1e8 = word(0x99); piRam0024e1ec = word(o);
        U(o, 0x3DBE8) = mem(); U(volcano, 0x40C) = 0x77; B(volcano, 0x70A) = i >= 8;
        dist = i & 1 ? 400 : 400.5f; F(link_, 4) = 2; F(volcano, 0x3D4) = i & 2 ? 13 : 12.5f; answer = t[2]; nask = nshow = nfind = 0; poison();
        uint32_t r = func_0024E128(volcano);
        CHECK(r == (uint32_t)t[3]); CHECK(nask == (t[0] && t[1]));
        CHECK(nshow == 1 && shown == (i & 1) && B(volcano, 0x709) == (i >> 1 & 1));                    /* EU 24E150 cmp, 24E180 cmp */
        CHECK(B(volcano, 0x70A) == 1 && nfind == (i < 8) && U(U(o, 0x3DBE8), 4) == (i < 8 ? 42 : 0));   /* EU 24E194..24E1CC */
    }
}

/* ---- Link's step at the first weather vane */
void func_001E78AC(uint32_t self);
uint32_t DAT_001e7a24; float DAT_001e7a28 = 0;
#define HALF 2147483648.0
int func_004905E0(float x) { CHECK((x >= 0 && x <= 1) || x != x); poison(); return x != x ? 0 : (int)(atan((double)x) * HALF / M_PI); }
static void vane(void) {
    /* the way from Link to the area: all eight parts of the circle, the axes, the diagonals and nothing */
    static const float D[][2] = {{1, 3}, {3, 1}, {3, -1}, {1, -3}, {-1, -3}, {-3, -1}, {-3, 1}, {-1, 3}, {0, 2}, {2, 0}, {0, -2}, {-2, 0},
                                 {2, 2}, {2, -2}, {-2, -2}, {-2, 2}, {0, 0}};
    for (unsigned i = 0; i < sizeof D / sizeof *D; i++) {
        uint32_t self = mem(), p = mem(), at = mem(); float x = D[i][0], z = D[i][1]; double l = sqrt((double)x * x + (double)z * z);
        F(at, 0) = 10; F(at, 4) = 5; F(at, 8) = 20; U(p, 0x1C) = at; DAT_001e7a24 = word(p);
        F(self, 0x3D0) = 10 + x; F(self, 0x3D4) = 7; F(self, 0x3D8) = 20 + z; poison();
        func_001E78AC(self);
        uint32_t want = l ? (uint32_t)(int64_t)llround(atan2((double)x, (double)z) * HALF / M_PI) : 0;
        CHECK(abs((int)(U(self, 0xAD8) - want)) < 1024);
        CHECK(fabs(F(self, 0xACC) - (10 + (l ? x / l : 0))) < 1e-5);
        CHECK(fabs(F(self, 0xAD4) - (20 + (l ? z / l : 0))) < 1e-5);
        CHECK(F(self, 0xAD0) == 7);                                                                    /* EU 001E7A10 */
    }
    /* what is no number counts as less in every comparison (blt, bhi): {x, z, the quarter it ends in} */
    static const struct { float x, z; uint32_t want; } U_[] = {{1, NAN, 0x40000000}, {-1, NAN, 0xC0000000}, {NAN, 1, 0xC0000000}, {NAN, -1, 0xC0000000}, {NAN, NAN, 0xC0000000}};
    for (unsigned i = 0; i < sizeof U_ / sizeof *U_; i++) {
        uint32_t self = mem(), p = mem(), at = mem(); U(p, 0x1C) = at; DAT_001e7a24 = word(p);
        F(self, 0x3D0) = U_[i].x; F(self, 0x3D8) = U_[i].z; poison();
        func_001E78AC(self);
        CHECK(U(self, 0xAD8) == U_[i].want);
    }
}

/* ---- a salamander turns away */
typedef struct Vec3 { float x, y, z; } Vec3;
void func_002B3834(void *p, Vec3 v);          /* as 002B49A0 declares it */
float DAT_002b3898 = 0, DAT_002b389c = 1;
static float dirx, dirz; static uint32_t angle; static int nturn;
int func_004D80A4(float *out, uint32_t a, float len) { CHECK(a == angle && len == 1); nturn++; out[0] = dirx; out[2] = dirz; poison(); return 0; }
static void salamander(void) {
    /* {its x, z, the place's x, y, z, the way it faces, does it turn?}: EU 2B3878 ble leaves 0 (beside it) and less alone */
    static const struct { float x, z, px, py, pz, dx, dz; int turn; } T[] = {
        {10, 4, 13, 100, 4, 1, 0, 1}, {10, 4, 7, -100, 4, 1, 0, 0}, {-10, 4, -13, 0, 4, 1, 0, 0}, {-10, 4, -7, 0, 4, 1, 0, 1},
        {4, 10, 4, 0, 13, 0, 1, 1}, {4, -10, 4, 0, -13, 0, 1, 0}, {10, 10, 13, 5, 12, 0.6f, -0.8f, 1}, {-10, -10, -7, 5, -7, 0.6f, -0.8f, 0},
        {-10, 4, -10, 9, 9, 1, 0, 0}, {-10, 4, -10, 9, 4, 1, 0, 0}};
    for (unsigned i = 0; i < sizeof T / sizeof *T; i++) {
        uint32_t s = mem(); Vec3 at = {T[i].px, T[i].py, T[i].pz};
        F(s, 0x3D0) = T[i].x; F(s, 0x3D4) = 1; F(s, 0x3D8) = T[i].z; U(s, 0x95C) = angle = 0x12345678 + (i << 31); dirx = T[i].dx; dirz = T[i].dz; nturn = 0;
        poison(); func_002B3834((void *)(uintptr_t)s, at);
        CHECK(nturn == 1 && U(s, 0x95C) == (T[i].turn ? angle + 0x80000000 : angle));
    }
}

/* ---- the talk with Ravio */
int func_00311C94(uint32_t self, uint32_t a, int question, int which);
static int way(uint32_t self, int question, int which) { return func_00311C94(self, 0x99, question, which) & 0xFF; }  /* (a bool is one byte) */
uint32_t DAT_00311db8;
static uint32_t player_, level[12]; static int nask125, last125;
/* EU 00194BFC: the numbers of his things, 006A2B24 (1 is none of them) */
int func_00194BFC(int i) { static const int N[10] = {9, 7, 10, 2, 8, 11, 3, 6, 4, 1}; CHECK(i >= 0 && i < 10); poison(); return N[i]; }
uint32_t func_0055696C(uint32_t p, uint32_t item) { CHECK(p == player_ && item < 12); poison(); return level[item]; }
int func_003125C8(uint32_t self, int which) { (void)self; last125 = which; nask125++; poison(); return which & 1; }
static void ravio(void) {
    static const int N[] = {9, 7, 10, 2, 8, 11, 3, 6, 4}, ONE[] = {4, 10, 6};
    uint32_t self = mem(); player_ = 0x4321; DAT_00311db8 = word(player_);
    for (int bought = 0; bought <= 9; bought++) {                                                      /* EU 00311CA8..00311CF8 */
        for (int i = 0; i < 12; i++) level[i] = i & 1;                                                 /* rented or not there */
        for (int i = 0; i < bought; i++) level[N[i]] = 2 + (i & 1);
        level[1] = 2; poison();
        CHECK(way(self, 4, 0) == (bought == 0 ? 0 : bought == 1 ? 1 : bought <= 8 ? 2 : 3));
    }
    for (int k = 0; k < 3; k++) for (int l = 0; l < 4; l++) {                                          /* EU 00311CFC..00311D98 */
        for (int i = 0; i < 12; i++) level[i] = (l + 1) & 3;
        level[ONE[k]] = l; poison();
        CHECK(way(self, 3, k) == (l < 2 ? l : 2));
    }
    poison(); CHECK(way(self, 3, 3) == 2);                                                /* EU 00311D1C, 00311D20 */
    for (int q = 0; q < 6; q++) if (q != 3 && q != 4) for (int k = 0; k < 9; k++) {                    /* EU 00311C98..00311CA4, 00311D9C */
        B(self, 0xA39) = k & 1; nask125 = 0; poison();
        CHECK(way(self, q, k) == (k ? k & 1 : 1) && nask125 == (k != 0) && (!k || last125 == k));
    }
    B(self, 0xA39) = 1; poison(); CHECK(way(self, 0, 0) == 0);
}

static void *run_all(void *x) { lava(); vane(); salamander(); ravio(); return x; }
int main(void) {
#if defined(__x86_64__)
    pthread_attr_t a; pthread_t t; pthread_attr_init(&a); pthread_attr_setstack(&a, lowalloc(1 << 20), 1 << 20);
    if (pthread_create(&t, &a, run_all, NULL)) return 2;
    pthread_join(t, NULL);
#else
    run_all(NULL);
#endif
    if (!fails) printf("results: ok\n");
    return fails != 0;
}
