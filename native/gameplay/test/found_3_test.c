/* Checks for mistakes that the side-by-side check found (BOOT_LOG 250), expected values from the EU disassembly:
 *   00393644 the area that moves the camera away from Link, as it runs in every frame: its end towards greater x and z
 *            (EU 003936C0..003936E8). 00393648 is the same code from the next instruction on, for the area's first frame.
 *   002EF93C, 003B7DF4 the end of an animation: played backwards, it is the time 0 (EU 002EFA54..002EFA84, 003B7E00..003B7E38).
 *   0038C3F8 Link in state 0xAB (something in his hands, it seems): the stick to the left or to the right (EU 0038DD9C..0038DDB8).
 *   00322944 the command list that was bound before is bound again (EU 00322ABC, 00322B4C).
 *   002C3304 a list of graphics commands is filled up to a multiple of 16 bytes, counted from its start (EU 002C33C8..002C3414).
 *            (The old text counted from address 0. It fails here only where the compiler puts its local between two multiples of
 *            16: -m32 does, -m64 does not.)
 * In the first four texts a less-than had become a question for a not-a-number.
 * poison() (poison.h) makes a missing argument a known wrong value. On -m64 the texts go through tools/ptr32.py --native, as
 * tools/link64.sh does it, and run on a stack below 4 GiB. */
#include <pthread.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include "lowmem.h"
#include "poison.h"

static int fails;
#define CHECK(c) do { if (!(c)) { printf("FAIL %s:%d %s\n", __FILE__, __LINE__, #c); fails++; } } while (0)
#define CASE(i, c) do { if (!(c)) { printf("FAIL %s:%d case %d: %s\n", __FILE__, __LINE__, (int)(i), #c); fails++; } } while (0)
static uint32_t w(const void *p) { return (uint32_t)(uintptr_t)p; }
#define P(a) ((void *)(uintptr_t)(uint32_t)(a))
#define F(o, off) (*(float *)(uintptr_t)((o) + (off)))
#define U(o, off) (*(uint32_t *)(uintptr_t)((o) + (off)))
#define B(o, off) (*(uint8_t *)(uintptr_t)((o) + (off)))
static uint32_t mem(void) { return w(lowalloc(0x2000)); }
static uint32_t word(uint32_t x) { uint32_t m = mem(); U(m, 0) = x; return m; }
#define N(a) (sizeof(a) / sizeof *(a))

/* ---- the area that moves the camera away */
uint32_t func_00393644(uint32_t self);
uint32_t DAT_003937f8, DAT_00393804;
float DAT_003937fc = 0, DAT_00393800 = 1, DAT_00393808 = 0.01f, DAT_0039380c = 0.0111111114f, DAT_00393810 = 1.07374182e+09f;
static uint32_t area; static int naway, nturn, turn, nflag, flag2; static float away;
int func_00588BF0(uint32_t a, int which) { CHECK(a == area && which == 1); poison(); return 0; }
int func_00556E64(uint32_t link) { CHECK(link == U(DAT_003937f8, 0) || link == 0x70); poison(); return 0; }
int func_004ED600(uint32_t cam, float v) { CHECK(cam == 0x4321); naway++; away = v; poison(); return 0; }
int func_004ED534(uint32_t cam, int v) { CHECK(cam == 0x4321); nturn++; turn = v; poison(); return 0; }
int func_004ED5E4(uint32_t cam) { CHECK(cam == 0x4321 && flag2); nflag++; poison(); return 0; }
static void camera_area(void) {
    /* the area: x 10..20, y 20..28, z 30..40. {Link, the kind, how far (0: he is not inside)} */
    static const struct { float x, y, z; int kind; float far; } T[] = {
        {15, 24, 35, 0, 1}, {20, 28, 40, 0, 1}, {10, 20, 30, 0, 1}, {9, 24, 35, 0, 0}, {15, 19, 35, 0, 0}, {15, 24, 29, 0, 0},
        {21, 24, 35, 0, 0}, {15, 24, 41, 0, 0}, {500, 24, 35, 0, 0}, {15, 24, 500, 0, 0}, {15, 29, 35, 0, 0}, {500, 24, 500, 0,
            0},
        {15, 24, 32.5f, 1, 0.75f}, {15, 24, 32.5f, 2, 0.25f}, {12.5f, 24, 35, 3, 0.25f}, {12.5f, 24, 35, 4, 0.75f}, {15, 24, 60,
            2, 0}};
    for (unsigned n = 0; n < 2 * N(T); n++) {
        const unsigned i = n / 2; flag2 = n & 1;                                                                 /* EU 3937D4..3937EC */
        uint32_t box = mem(), link = mem(), at = mem();
        area = mem(); DAT_003937f8 = word(link); DAT_00393804 = word(0x4321);
        U(link, 0x1C) = at; F(at, 0) = T[i].x; F(at, 4) = T[i].y; F(at, 8) = T[i].z;
        U(area, 0x40C) = box; F(area, 0x48) = 4; U(area, 0x30) = (uint32_t)(T[i].kind | flag2 << 17); U(area, 0x2C) = 9000;                /* 90 degrees */
        F(box, 0x34) = 10; F(box, 0x38) = 20; F(box, 0x3C) = 30; F(box, 0x40) = 20; F(box, 0x44) = 28; F(box, 0x48) = 40;
        naway = nturn = nflag = 0; away = 0; turn = 0; poison();
        func_00393644(area);
        CASE(i, nflag == (flag2 && T[i].far != 0));
        CASE(i, naway == (T[i].far != 0) && nturn == naway && away == 4 * T[i].far);
        CASE(i, abs(turn - (int)(1073741824.0 * T[i].far)) < 4096);
    }
}

/* ---- animations that run backwards: {stopped, speed, time, length, has it come to its end?} */
static const struct { int stopped; float speed, time, length; int end; } RUN[] = {
    {0, 1, 10, 10, 1}, {0, 1, 0, 10, 0}, {0, 1, 5, 10, 0}, {0, 0, 10, 10, 1}, {0, 0, 0, 10, 0}, {0, -1, 0, 10, 1}, {0, -1, -0.5f,
        10, 1},
    {0, -1, 5, 10, 0}, {0, -0.25f, 0, 10, 1}, {1, -1, 0, 10, 0}, {1, 1, 5, 10, 0}};
static uint32_t animation(int i) {
    uint32_t a = mem(), t = mem(); U(a, 0x14) = t;
    B(t, 0x1C) = RUN[i].stopped; F(t, 0x10) = RUN[i].speed; F(t, 8) = RUN[i].time; F(t, 0x14) = RUN[i].length;
    return a;
}

uint32_t func_003B7DF4(uint32_t self);
float DAT_003b7f6c = 0;
static uint32_t state, owner_; static int nnext;
uint32_t func_00543170(uint32_t o) { CHECK(o == owner_); poison(); return 0; }
static int next(uint32_t s, int a, int b) { CHECK(s == state && a == 1 && b == 1); nnext++; poison(); return 0x33; }
uint32_t func_003B8E10(uint32_t s) { (void)s; CHECK(!"not here"); return 0; }
uint32_t func_0058A7D4(uint32_t s) { (void)s; CHECK(!"not here"); return 0; }
uint32_t func_00111A64(uint32_t r) { (void)r; poison(); return 0; }
static void enemy(void) {
    for (unsigned i = 0; i < N(RUN); i++) for (int early = 0; early < 3; early++) {  /* EU 003B7E3C..58: 0, 1 or 2 before it */
        uint32_t vt = mem(); state = mem(); owner_ = mem(); U(state, 0) = vt; U(vt, 0x138) = w((void *)next);
        U(state, 0x48) = owner_; F(state, 0x98) = early; U(owner_, 0x8DC) = animation(i); B(owner_, 0xB40) = 1; nnext = 0;
            poison();
        uint32_t r = func_003B7DF4(state);
        CASE(i, nnext == RUN[i].end && r == (RUN[i].end ? 0x33 : 0));
    }
}

uint32_t func_002EF93C(uint32_t self);
uint32_t DAT_002efcf4, DAT_002efd14 = 0x038E38E3, DAT_002efd18 = 0xFC71C71D, DAT_002efd1c, DAT_002efd40 = 0x55, DAT_002efd44,
    DAT_002efd48 = 0x1FE;
uint32_t DAT_002efe84, DAT_002efe88, DAT_002efe8c, DAT_002efe90, DAT_002efe94;
float DAT_002efcf8 = 0.25f, DAT_002efcfc = 0, DAT_002efd00 = 0.15f, DAT_002efd04 = -0.25f, DAT_002efd08 = 10,
    DAT_002efd0c = 0.01f,
      DAT_002efd10 = -0.3f, DAT_002efd4c = 1, _DAT_002efd20 = 0.3f;
char s_cf_002efd24[4];
static uint32_t boss, anim, blend, linkpos; static int nset;
int func_002F3468(uint32_t b, int x) { CHECK(b == boss && x == 0); poison(); return 0; }
int func_0068C690(float *v) { (void)v; poison(); return 0; }
uint32_t func_00520FC0(void) { poison(); return linkpos; }
uint32_t func_002C11E8(uint32_t *out, uint32_t which, int a, int b) { CHECK(which == 0 && a == 0 && b == 0); out[0] = 0;
    blend = w(out); poison(); return blend; }
int func_0016898C(uint32_t a, uint32_t b) { CHECK(a == anim && b == blend); nset++; poison(); return 0; }
int func_00260C78(float at, float t, float speed, float len) { (void)at; (void)t; (void)speed; (void)len; poison(); return 0; }
int func_0068C794(float *p, float a, float b, float c, float d) { CHECK(w(p) == boss + 0xE1C); (void)a; (void)b; (void)c;
    (void)d; poison(); return 0; }
#define NOT_HERE(f) uint32_t f(void) { printf("FAIL: call of %s\n", #f); fails++; return 0; }
NOT_HERE(func_0014DBF4) NOT_HERE(func_00292084) NOT_HERE(func_0033CF40) NOT_HERE(func_0052FCA4) NOT_HERE(func_006640EC)
NOT_HERE(func_00100174)
static void painting(void) {
    DAT_002efcf4 = word(0); linkpos = mem();
    for (unsigned i = 0; i < N(RUN); i++) {
        boss = mem(); anim = animation(i); U(U(anim, 0x14), 0) = 6; U(boss, 0xDB4) = anim; U(boss, 0xB7C) = 2;
            U(boss, 0xB10) = 5; nset = 0; poison();
        func_002EF93C(boss);
        CASE(i, nset == RUN[i].end && U(boss, 0xB7C) == (RUN[i].end ? 0u : 2u));  /* EU 002EFA88..002EFAA8 */
    }
}

/* ---- the stick to the left and to the right, in the state 0xAB */
uint32_t func_0038C3F8(uint32_t self, uint32_t state, uint32_t a, uint32_t b);
float DAT_0038de5c = 0.5f; uint32_t DAT_0038de60 = 0 /* 0.0 */;
static uint32_t hand, stick; static float fast; static int released, nstate;
float func_002900EC(uint32_t o, int which) { CHECK(o == U(hand, 0x2C) && which == 1); poison(); return fast; }
int func_0054CF24(uint32_t s) { CHECK(s == stick); poison(); return released; }
uint32_t func_002D55D0(uint32_t s, uint32_t to) { CHECK(s == hand && to == 0xAC); nstate++; poison(); return 0x44; }
#define D(x) uint32_t DAT_0038##x;
D(c77c) D(c780) D(c784) D(c788) D(c78c) D(c790) D(c794) D(c798) D(c79c) D(c7a0) D(cb6c) D(cb70) D(cb74) D(cb78) D(cb7c) D(cb80)
D(cb84)
D(cb88) D(d0e0) D(d0e4) D(d0e8) D(d0ec) D(d0f0) D(d4c8) D(d4cc) D(d4d0) D(d4d4) D(d4d8) D(d510) D(d514) D(d8fc) D(d900) D(d904)
D(d908)
D(d930) D(dc68) D(dc6c) D(dc70) D(dc74) D(dc78) D(dc7c) D(dc80) D(dc84) D(dc88) D(de58) D(de64) D(de68)
uint32_t _DAT_0038d4dc, _DAT_0038d90c;
char s_Common_0038d928[4], s_SE_PV_USE_FRUIT_DORON_0038d4f8[4], s_SE_S_WARP_BELL_MISS_0038d4b4[4],
    s__cmn_special_milk_use_0038d90f[4],
     s_cf_0038d4e0[4], s_cf_0038d4df[4], s_cf_0038d90f[4], s_cmn_messagebottle_use_0038dc50[4];
float *albw_s012_get(void) { CHECK(!"not here"); return NULL; }
NOT_HERE(func_00165E28) NOT_HERE(func_001DD48C) NOT_HERE(func_001DDAF0) NOT_HERE(func_0022FA24) NOT_HERE(func_00255494)
NOT_HERE(func_002558A8)
NOT_HERE(func_0026F748) NOT_HERE(func_0028D580) NOT_HERE(func_0028D7A4) NOT_HERE(func_00290288) NOT_HERE(func_00297298)
NOT_HERE(func_002D404C)
NOT_HERE(func_002D455C) NOT_HERE(func_002D55E8) NOT_HERE(func_0033CFB0) NOT_HERE(func_0038BF34) NOT_HERE(func_0038C284)
NOT_HERE(func_0039F0F0)
NOT_HERE(func_003B59C8) NOT_HERE(func_004356B4) NOT_HERE(func_004905E0) NOT_HERE(func_004C6654) NOT_HERE(func_004CBB0C)
NOT_HERE(func_004CD094)
NOT_HERE(func_004CDB2C) NOT_HERE(func_004D80A4) NOT_HERE(func_004E74E8) NOT_HERE(func_004EA104) NOT_HERE(func_004EAF8C)
NOT_HERE(func_00513D68)
NOT_HERE(func_00519E70) NOT_HERE(func_0051AA44) NOT_HERE(func_0051B1D0) NOT_HERE(func_0051D2CC) NOT_HERE(func_0052FBA0)
NOT_HERE(func_00537C14)
NOT_HERE(func_0053ED3C) NOT_HERE(func_0053ED74) NOT_HERE(func_0053EDC8) NOT_HERE(func_0053EDD8) NOT_HERE(func_0053EE30)
NOT_HERE(func_005826A4)
NOT_HERE(func_00587F74) NOT_HERE(func_0058D840) NOT_HERE(func_0058DA24)
static void left_and_right(void) {
    static const struct { float fast, x, want; } T[] = {{3, 0.5f, 1.5f}, {3, -0.5f, -1.5f}, {3, -1, -1.5f}, {3, 0, 99}, {0, 1,
        99}, {0, -1, 99}, {-3, -1, 99}};
    for (unsigned i = 0; i < N(T) * 2; i++) {
        hand = mem(); stick = mem(); uint32_t v = mem(); U(hand, 0x2C) = 0x2222; U(hand, 0x48) = stick; U(hand, 0x38) = v;
            F(v, 0) = 99;
        F(stick, 0x28) = T[i / 2].x; fast = T[i / 2].fast; released = i & 1; nstate = 0; poison();
        uint32_t r = func_0038C3F8(hand, 0xAB, 0, 0);
        CASE(i, F(v, 0) == T[i / 2].want);
        CASE(i, nstate == released && r == (released ? 0x44 : 0));
    }
}

/* ---- the command list that was bound before */
uint32_t func_00322944(uint32_t self);
uint32_t DAT_00322b70, DAT_00322b74, DAT_00322b78, DAT_00322b7c, DAT_00322b80, DAT_00322b84, DAT_00322b88, DAT_00322b8c,
    DAT_00322b90 = 0x207, DAT_00322b94;
static uint32_t bound, screen; static int nbind, ndrawn;
int func_006003D8(uint32_t name, uint32_t *out) { CHECK(name == 0x207); *out = bound; poison(); return 0; }
int func_005FF418(uint32_t list) { CHECK(nbind || list == 0x77); nbind++; bound = list; poison(); return 0; }
static uint32_t draw(uint32_t s, int which) { CHECK(s == screen && which == 3 && bound == 0x77); ndrawn++; poison(); return 0x99;
    }
int func_0057D740(uint32_t x) { CHECK(x == 0x99); poison(); return 0; }
int func_00322BF0(uint32_t s) { CHECK(s == screen); poison(); return 0; }
int func_003E46A4(void) { poison(); return 1; }
int func_001053A8(uint32_t a, uint32_t b, int c, uint32_t d, uint32_t e, uint32_t skipped, uint32_t g, uint32_t h) {
    (void)skipped; CHECK(!a && !b && !c && !d && !e && g == 0x12 && h == 0x34); poison(); return 0; }
#define QUIET(f) int f(void) { poison(); return 0; }
QUIET(func_0010173C) QUIET(func_001022F4) QUIET(func_00102A2C) QUIET(func_00104A80) QUIET(func_0010585C) QUIET(func_0010E0E0)
QUIET(func_0010E15C)
QUIET(func_0010EE40) QUIET(func_003E35DC) QUIET(func_003E4D3C) QUIET(func_005FF760) QUIET(func_005FFC18) QUIET(func_00601390)
QUIET(func_006017F0)
NOT_HERE(func_00105804) NOT_HERE(func_0012E448) NOT_HERE(func_0014AD6C) NOT_HERE(func_00294DD0) NOT_HERE(func_004C76D4)
NOT_HERE(func_004EA128)
NOT_HERE(func_0051E4EC)
static void bound_again(void) {
    static const uint32_t BEFORE[] = {1, 5, 0x1234, 0};
    for (unsigned i = 0; i < N(BEFORE); i++) {
        uint32_t vt = mem(), o = mem(), sys = mem(); screen = mem(); U(screen, 0) = vt; U(vt, 0x18) = w((void *)draw);
            U(screen, 0x184) = 0x77;
        U(o, 0x112C) = mem(); DAT_00322b70 = word(0); DAT_00322b74 = word(sys); DAT_00322b78 = word(o); DAT_00322b7c = word(0);
            DAT_00322b80 = word(0);
        DAT_00322b84 = word(0x12); U(DAT_00322b84, 4) = 0x34; DAT_00322b88 = word(0); DAT_00322b8c = word(0x66);
            DAT_00322b94 = word(9);
        bound = BEFORE[i]; nbind = ndrawn = 0; poison();
        func_00322944(screen);
        CASE(i, nbind == 2 && ndrawn == 1 && U(DAT_00322b94, 0) == 0);
        CASE(i, bound == BEFORE[i]);
    }
}

/* ---- the list of commands filled up to a multiple of 16 bytes */
uint32_t func_002C3304(uint32_t self);
uint32_t DAT_002c3460, DAT_002c3464, DAT_002c3468 = 0x101, DAT_002c346c = 0xF0201, DAT_002c3470 = 0x823F0203,
    DAT_002c3474 = 0x803F0232;
static uint32_t start, first, heap, copy, size, tail;
static uint32_t alloc(uint32_t h, uint32_t kind, uint32_t b, uint32_t c, uint32_t n) {
    CHECK(h == heap && kind == 0x30000 && b == 0x101 && c == 0 && n == 400 * 240 * 2); poison(); return 0x5555; }
uint32_t func_003CB2E0(uint32_t to) { start = to; memset(P(to), 0xEE, 0x590); poison(); return to + first; }
int func_00110490(uint32_t to, uint32_t n) { CHECK(to == start + first + 0x10 && n == 0x98); memset(P(to), 0, n); poison();
    return 0; }
uint32_t func_003CC030(uint32_t to, int last) { CHECK(last == 1); tail = to - start; U(to, 0) = 1; U(to, 4) = 0xF023D; poison();
    return to + 8; }
uint32_t func_0058FAAC(uint32_t n, uint32_t alignment) { CHECK(alignment == 16); size = n; copy = mem(); poison(); return copy; }
uint64_t func_0010E3C4(uint32_t to, uint32_t from, uint32_t n) { CHECK(to == copy && from == start && n == size);
    memcpy(P(to), P(from), n); poison(); return 0; }
static void commands(void) {
    for (first = 0x148; first < 0x168; first += 4) {
        uint32_t self = mem(), vt = mem(), end = first + 0x1C8, full = (end + 8 + 15) & ~15u;  /* EU 002C3420..002C3430 */
        heap = word(vt); U(vt, 8) = w((void *)alloc); DAT_002c3464 = word(heap); DAT_002c3460 = word(400);
            U(DAT_002c3460, 4) = 240; size = 0; poison();
        CHECK(func_002C3304(self) == self);
        CASE(first, size == full && U(self, 0x24) == full / 4 && U(self, 0x20) == copy && tail == full - 8 && size <= 0x590);
        for (uint32_t i = end; i < full - 8 && size == full; i += 4) CASE(i, U(copy, i) == 0);  /* only zeros between */
        CASE(first, U(self, 0x1C) == 0x5555 && U(self, 0x14) == self + 0x10 && U(self, 0x10) == self + 0x10);
    }
}

static void *run_all(void *x) { camera_area(); enemy(); painting(); left_and_right(); bound_again(); commands(); return x; }
int main(void) {
#if defined(__x86_64__)
    pthread_attr_t a; pthread_t t; pthread_attr_init(&a); pthread_attr_setstack(&a, lowalloc(1 << 20), 1 << 20);
    if (pthread_create(&t, &a, run_all, NULL)) return 2;
    pthread_join(t, NULL);
#else
    run_all(NULL);
#endif
    if (!fails) printf("found_3: ok\n");
    return fails != 0;
}
