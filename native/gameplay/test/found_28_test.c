/* Checks for corrections of BOOT_LOG 253, found on the memory of the running game; expected values from the EU disassembly:
 *   004E8860, 004E0E44 (Link takes a small heart, an apple), 004E86FC, 004E0400 (somebody else does): give back whether it was taken, 1 or
 *            0 (EU 4E885C, 4E8894; 4E0E70, 4E0E98; 4E86DC, 4E8724; 4E0404, 4E043C); printed as `void`;
 *   answers_handed_on.c: nineteen functions that ask an object and hand on what it says, 0 when there is none, and 00101F80; all `void`. The
 *            nineteen were right by luck at -m32, where only found_28_answers.c tells them apart (run_tests.sh), and wrong at -m64;
 *   00567198: is a box in view? The distance of its corner to a plane is (y + z) + (w + x) (EU 5672C0..5672E0, 5672F8..567304,
 *            567450..567470, 567488..567494), in the text ((y + z) + w) + x: another sign for a box that touches the plane;
 *   0034CE10: which end of the wall the camera of merged Link looks to: two angles in 32 bits, EU 34CFDC sub ; 34CFE0 cmp r0, #0 ;
 *            addgt #0x30 ; addle #0x18. The text compared them as floats first, where some equal nothing: then it did both.
 * poison() (poison.h) makes a lost argument a known wrong value. On -m64 the texts go through tools/ptr32.py --native, as
 * tools/link64.sh does it, and run on a stack below 4 GiB. */
#include <pthread.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include "lowmem.h"
#include "poison.h"

static int fails, failed;
#define CASE(i, c) do { if (!(c)) { if (fails++ < 6) printf("FAIL %s:%d case %d: %s\n", __FILE__, __LINE__, (int)(i), #c); } } while (0)
#define CHECK(c) CASE(0, c)
static uint32_t w(const void *p) { return (uint32_t)(uintptr_t)p; }
#define F(o, off) (*(float *)(uintptr_t)((o) + (off)))
#define U(o, off) (*(uint32_t *)(uintptr_t)((o) + (off)))
#define H(o, off) (*(uint16_t *)(uintptr_t)((o) + (off)))
#define B(o, off) (*(uint8_t *)(uintptr_t)((o) + (off)))
static uint32_t mem(void) { return w(lowalloc(0x4000)); }
static uint32_t word(uint32_t x) { uint32_t m = mem(); U(m, 0) = x; return m; }
/* made-up numbers, the same in every run: -1 .. 1 */
static uint32_t seed = 1;
static float some(void) { seed = seed * 1664525u + 1013904223u; return (float)(int32_t)(seed ^ seed >> 13) * 0x1p-31f; }

/* leaves a wrong number where a result would be, and where arguments would be */
#define DIRTY() do { poison(); __asm__ volatile("movl %0, %%eax" : : "i"(POISON) : "eax"); } while (0)

/* ---- a small heart or an apple is taken: by Link (can he?), by somebody else (is there one?) */
int func_004E8860(uint32_t heart); int func_004E0E44(uint32_t heart); int func_004E86FC(uint32_t heart, uint32_t who); int func_004E0400(uint32_t heart, uint32_t who);
#define SOUND(at, name, kind, out) uint32_t kind = 0x1234, out; char name[] = "SE_PL_HEART_GET";
SOUND(4e88a8, s_SE_PL_HEART_GET_004e88a8, DAT_004e88b8, DAT_004e88bc)
SOUND(4e0eb4, s_SE_PL_HEART_GET_004e0eb4, DAT_004e0ec4, DAT_004e0ec8)
SOUND(4e8734, s_SE_PL_HEART_GET_004e8734, DAT_004e8744, DAT_004e8748)
SOUND(4e0450, s_SE_PL_HEART_GET_004e0450, DAT_004e0460, DAT_004e0464)
uint32_t DAT_004e88a4, DAT_004e0eb0, DAT_004e0ea8, DAT_004e0eac, DAT_004e044c;
static uint32_t heart, taker, kind_of; static int can, heals, nheal, nsound, nshadow;
static int sounds(uint32_t out, uint32_t what) {
    CHECK(out == 0x77 && U(what, 0) == 0x1234 && !strcmp((char *)(uintptr_t)U(what, 4), "SE_PL_HEART_GET")); nsound++; poison(); return 0;
}
int func_004EA104(uint32_t out, uint32_t what, int x) { CHECK(x == 0); return sounds(out, what); }
int func_004EABB8(uint32_t out, uint32_t what, uint32_t at) { CHECK(at == 0); return sounds(out, what); }
int func_00547514(uint32_t at) { CHECK(at == heart + 4); nshadow++; poison(); return 0; }
int func_00588BE4(uint32_t self) { CHECK(self == heart); poison(); return (int)kind_of; }
int func_002B9EA4(uint32_t who, int n) { CHECK(who == taker && (n & 255) == heals); nheal++; poison(); return 0; }
int func_001DD484(uint32_t link, int n, int x) { CHECK(link == 0x55 && n == 4 && x == 1); nheal++; poison(); return can; }
int func_001DE128(uint32_t link, int n, uint32_t big) { CHECK(link == 0x66 && n == heals && big == (kind_of == 9)); nheal++; poison(); return can; }
static void hearts(void) {
    DAT_004e88bc = DAT_004e0ec8 = DAT_004e8748 = DAT_004e0464 = word(0x77);
    DAT_004e88a4 = word(0x55); DAT_004e0eb0 = word(0x66); DAT_004e0ea8 = DAT_004e044c = word(8); DAT_004e0eac = word(9);
    for (int i = 0; i < 24; i++) {                                         /* can he, or is there somebody; the heart's +0x2C 1 or not; which kind it is */
        int yes = i & 1, one = i >> 1 & 1, r[4];
        can = yes; taker = yes ? mem() : 0; kind_of = 7 + (uint32_t)i / 4 % 3;
        for (int f = 0; f < 4; f++) {
            heart = mem(); H(heart, 0x2C) = (uint16_t)one; nheal = nsound = nshadow = 0; heals = f & 1 && kind_of == 8 ? 12 : 4;
            DIRTY(); r[f] = f == 0 ? func_004E8860(heart) : f == 1 ? func_004E0E44(heart) : f == 2 ? func_004E86FC(heart, taker) : func_004E0400(heart, taker);
            CASE(100 * f + i, r[f] == yes); CASE(100 * f + i, B(heart, 0x2D7) == yes);
            CASE(100 * f + i, nheal == (f < 2 || yes) && nsound == yes && nshadow == (yes && one && !(f & 1)));
        }
    }
}

/* ---- an answer that is handed on: (function, where the object is, what it gets and from whom) */
#define ANSWERS(X) X(0051B0B4, 0x80, uint32_t, 0043D660) X(005391EC, 0x10, uint32_t, 001E007C) X(0056D488, 0, uint32_t, 00564678) X(005845D8, 0x5B0, uint32_t, 005486C4) \
    X(0058A4A8, 0x41C, int8_t, 00521380) X(0058D860, 0x80, uint32_t, 00573738) X(0058D874, 0x80, uint32_t, 005737B8) X(0058DB74, 0x80, _Bool, 005737F8) \
    X(0058DC10, 0x80, _Bool, 005737A4) X(0058DE90, 0x80, _Bool, 00573A00)
static uint32_t asked, says; static int nasked;
static uint32_t answer(uint32_t o) { CHECK(o == asked); nasked++; poison(); return says; }
#define X(f, off, type, other) uint32_t func_##f(uint32_t self); type func_##other(uint32_t o) { return (type)answer(o); } static uint32_t as_##f(uint32_t x) { return (uint32_t)(type)x; }
ANSWERS(X)
#undef X
#define X(f, off, type, other) {0x##f, off, func_##f, as_##f},
static const struct { int which, off; uint32_t (*run)(uint32_t), (*as)(uint32_t); } ASK[] = {ANSWERS(X)};
#undef X
uint32_t data_0070FB60[1], data_00715894[2], data_0070B850[1];
uint32_t func_0053ADFC(void), func_0053AE18(void), func_004EDEDC(uint32_t self, uint32_t at, uint32_t other), func_003D2330(uint32_t a, uint32_t b), func_0040D9A0(uint32_t self, uint32_t a),
    func_0056C508(uint32_t self, uint32_t a), func_0058D8F0(uint32_t self), func_0058DC40(uint32_t self), func_00578DAC(uint32_t self), func_00101F80(uint32_t self);
uint8_t func_005568A4(uint32_t o) { return (uint8_t)answer(o); }
uint8_t func_005568B0(uint32_t o) { return (uint8_t)(answer(o) ^ 0x10); }
uint32_t func_0042DD38(uint32_t o, uint32_t shape, uint32_t at) { CHECK(shape == 0xABC && at == 0xDEF); return answer(o); }
uint32_t func_004077E4(uint32_t o, uint32_t bank) { CHECK(bank == 0x510); return answer(o); }
static uint32_t virtual1(uint32_t o) { return answer(o); }
static uint32_t virtual2(uint32_t o, uint32_t a) { CHECK(a == 0x22); return answer(o); }
static uint32_t virtual3(uint32_t o, uint32_t a, uint32_t b) { CHECK(a == 0x11 && b == 0x22); return answer(o); }
/* an object whose virtual function at +off is f */
static uint32_t with(const void *f, int off) { uint32_t o = mem(), t = mem(); U(o, 0) = t; U(t, off) = w(f); return o; }
static uint32_t sleeps; static int nsleeps;
int8_t func_0010939C(void) { poison(); return (int8_t)sleeps; }
void func_0010A8D4(uint32_t event) { CHECK(event == asked + 0x38); nsleeps++; poison(); }
static void answers(void) {
    static const uint32_t SAYS[] = {0, 1, 0x100, 0x80000000, 0xFFFFFFFF};
    data_0070B850[0] = 0x500;
    for (int k = 0; k < 6; k++) {                                          /* the last time there is none */
        int is = k < 5; uint32_t want = is ? says = SAYS[k] : (says = 0x77, 0);
#define EXPECT(which, o, call, result) do { asked = (o); nasked = 0; DIRTY(); uint32_t got = call; CASE(which + k, got == (result)); CASE(which + k, nasked == is); } while (0)
        for (unsigned i = 0; i < sizeof ASK / sizeof *ASK; i++) {
            uint32_t self = mem(), o = is ? mem() : 0; U(self, ASK[i].off) = o;
            EXPECT(ASK[i].which, o, ASK[i].run(self), is ? ASK[i].as(want) : 0);
        }
        uint32_t self = mem(), other = mem(), o = is ? mem() : 0; U(other, 0x1C) = 0xABC; data_0070FB60[0] = o;
        EXPECT(0x53ADFC, o, func_0053ADFC(), want & 255); EXPECT(0x53AE18, o, func_0053AE18(), is ? (want ^ 0x10) & 255 : 0);
        U(self, 0x10) = o; EXPECT(0x4EDEDC, o, func_004EDEDC(self, 0xDEF, other), want);
        U(self, 0xD0) = o; EXPECT(0x578DAC, o, func_00578DAC(self), want);
        U(other, 0xDC) = self; EXPECT(0x58DC40, o, func_0058DC40(other), want); U(other, 0xDC) = 0; if (!is) EXPECT(0x58DC40, o, func_0058DC40(other), 0);
        data_00715894[1] = o = is ? with(virtual3, 0) : 0; EXPECT(0x3D2330, o, func_003D2330(0x11, 0x22), want);
        U(self, 0) = o = is ? with(virtual3, 0xC) : 0; U(self, 0xC) = 0x11; EXPECT(0x40D9A0, o, func_0040D9A0(self, 0x22), want);
        U(self, 4) = o = is ? with(virtual2, 8) : 0; EXPECT(0x56C508, o, func_0056C508(self, 0x22), want);
        U(self, 0x20) = o = is ? with(virtual1, 0x68) : 0; EXPECT(0x58D8F0, o, func_0058D8F0(self), want);
    }
    for (int i = 0; i < 4; i++) {                                          /* may the console go to sleep: is it asked for, does 0010939C want it */
        asked = mem(); B(asked, 0x17) = i & 1; B(asked, 0x15) = 9; sleeps = (uint32_t)(i >> 1); nsleeps = 0; DIRTY(); uint32_t got = func_00101F80(asked);
        CASE(i, got == (i == 3) && nsleeps == (i == 3) && B(asked, 0x15) == (i == 3 ? 0 : 9) && U(asked, 0x10) == (i == 3));
    }
}

/* ---- is a box in view: one plane, a box without size on it */
int func_00567198(uint32_t tree, uint32_t state, uint32_t boxes, uint32_t view);
float DAT_005674d4 = 0;
static void in_view(void) {
    uint32_t tree = mem(), nodes = mem(), state = mem(), to_boxes = mem(), boxes = mem(), view = mem(); int other = 0;
    U(tree, 0) = nodes; U(to_boxes, 0) = boxes; B(view, 0x79) = 1;
    for (int i = 0; i < 4000; i++) {
        float n[3], at[3]; for (int k = 0; k < 3; k++) { n[k] = some(); at[k] = 900 * some(); }
        volatile float x = n[0] * at[0], y = n[1] * at[1], z = n[2] * at[2], yz = y + z, all = yz + x, down = -all;
        volatile float wx = down + x, d = yz + wx, old = yz + down; old = old + x;                        /* the game's order, the text's */
        other += (d > 0) != (old > 0) || (d >= 0) != (old >= 0);
        for (int k = 0; k < 3; k++) { F(view, 0x18 + 4 * k) = n[k]; F(boxes, 0x18 * (i % 3) + 4 * k) = F(boxes, 0x18 * (i % 3) + 12 + 4 * k) = at[k]; }
        F(view, 0x24) = down;
        memset((void *)(uintptr_t)nodes, 0, 0x20); U(state, 0) = 0;
        /* (a box far inside for the others: behind the plane) */
        for (int b = 0; b < 3; b++) if (b != i % 3) for (int k = 0; k < 3; k++) F(boxes, 0x18 * b + 4 * k) = F(boxes, 0x18 * b + 12 + 4 * k) = at[k] - 50 * n[k];
        int got; poison();
        switch (i % 3) {
        case 0:                                                             /* it is the first: with its child (node 1) when the plane cuts it */
            U(tree, 4) = 2; B(nodes, 0) = 1; B(nodes, 3) = 7; B(nodes, 4) = 9; B(nodes, 8) = 1; B(nodes, 8 + 2) = 1; B(nodes, 8 + 3) = 3; B(nodes, 8 + 4) = 4;
            got = func_00567198(tree, state, to_boxes, view);
            CASE(i, got == (d <= 0)); CASE(i, B(state, 2) == (d > 0 ? 0 : d < 0 ? 7 : 3) && B(state, 3) == (d > 0 ? 0 : d < 0 ? 9 : 4)); break;
        case 1:                                                             /* the second, behind one that is in view: the two together, or the first alone */
            U(tree, 4) = 2; B(nodes, 2) = 1; B(nodes, 4) = 1; B(nodes, 8) = 1; B(nodes, 8 + 2) = 1; B(nodes, 8 + 3) = 1; B(nodes, 8 + 4) = 1;
            got = func_00567198(tree, state, to_boxes, view);
            CASE(i, got == 1 && B(state, 2) == 0 && B(state, 3) == (d > 0 ? 1 : 2) && H(state, 0) == (d > 0 ? 1 : 2)); break;
        default:                                                            /* the third, with a child: here the last one, which starts at 0 */
            U(tree, 4) = 3; B(nodes, 2) = 2; B(nodes, 4) = 1; B(nodes, 16) = 1; B(nodes, 16 + 2) = 2; B(nodes, 16 + 3) = 1; B(nodes, 16 + 4) = 5;
            B(nodes, 8) = 1; B(nodes, 8 + 2) = 1; B(nodes, 8 + 3) = 1; B(nodes, 8 + 4) = 2;
            got = func_00567198(tree, state, to_boxes, view);
            CASE(i, got == 1 && B(state, 3) == (d > 0 ? 1 : d < 0 ? 6 : 3));
        }
    }
    CHECK(other > 200);                                                     /* (and the order does matter here) */
}

/* ---- the camera beside a wall: the wall's data has a place at +0x18 and one at +0x30, each with a number at +0xC and +0x14 */
void func_0034CE10(uint32_t camera, uint32_t link, uint32_t at);
uint32_t DAT_0034d1bc, DAT_0034d1c0, DAT_0034d1e0, DAT_0034d644, DAT_0034d648, DAT_0034d64c, DAT_0034d650, DAT_0034d654, DAT_0034d658, DAT_0034d660, DAT_0034d664;
float DAT_0034d1c4, DAT_0034d1c8, DAT_0034d1cc, DAT_0034d1d0, DAT_0034d1d4, DAT_0034d1d8, DAT_0034d1dc, DAT_0034d65c, DAT_0034d668;
static uint32_t wall_angle; static float place[2]; static int nangles, nblends;
int func_004904CC(float x, float z) {                                       /* the angle of a direction: first that of the wall itself, then that of the place */
    if (nangles++) { place[0] = x; place[1] = z; poison(); return 0x1234; }
    CHECK(x == 8 && z == 16); poison(); return (int)wall_angle;
}
void func_0051D0B0(uint32_t angle, uint32_t from, uint32_t to, float share) { (void)share; CHECK(U(angle, 0) == wall_angle && from == wall_angle && to == 0x1234); nblends++; poison(); }
uint64_t func_00114608(uint32_t a, uint32_t b) { (void)a; (void)b; poison(); return 0; }
int func_0051D27C(uint32_t at, int to, int step) { (void)at; (void)to; (void)step; poison(); return 0; }
int func_0051D2CC(uint32_t at, int to, float share) { (void)at; (void)to; (void)share; CHECK(!"no wall"); return 0; }
int func_0051D2F4(uint32_t at, int to, int a, int b, float share) { (void)at; (void)to; (void)a; (void)b; (void)share; poison(); return 0; }
int func_00541190(uint32_t x) { (void)x; CHECK(!"no wall"); return 0; }
int func_005549BC(uint32_t camera, uint32_t link) { (void)camera; (void)link; poison(); return 0; }
int func_00556EAC(uint32_t game, int what) { (void)game; CHECK(what == 0x62); poison(); return 0; }
int func_0058E2B8(uint32_t angle) { (void)angle; poison(); return 0; }
static void wall_camera(void) {
    static const uint32_t A[] = {0, 1, 0x12345678, 0x40000000, 0x7F7FFFFF, 0x7F800000, 0x7F800001, 0x7FFFFFFF, 0x80000000, 0x80000001, 0xC0000000, 0xFF800000, 0xFF800001, 0xFFFFDFDE, 0xFFFFFFFF};
    uint32_t game = mem(), camera = mem(), link = mem(), wall = mem(); enum { N = sizeof A / sizeof *A };
    DAT_0034d1bc = word(game); U(link, 0x20) = wall; B(camera, 0x20) = 1; F(wall, 8) = 8; F(wall, 16) = 16;
    for (int k = 1; k < 4; k++) { F(wall, 0x18 * k + 0xC) = (float)k; F(wall, 0x18 * k + 0x14) = 10 * (float)k; }        /* (+0x48: behind the two) */
    for (int i = 0; i < N * N; i++) {
        uint32_t links = A[i / N]; wall_angle = A[i % N]; U(game, 0x24) = word(links); nangles = nblends = 0;
        poison(); func_0034CE10(camera, link, 0);
        int k = (int32_t)(links - wall_angle) > 0 ? 2 : 1;
        CASE(i, nangles == 2 && nblends == 1 && place[0] == (float)k && place[1] == 10 * (float)k);
    }
}

static void part(const char *name, void (*run)(void)) { fails = 0; run(); if (fails) printf("found_28: %s: %d wrong\n", name, fails); failed += fails; }
static void *all(void *unused) {
    (void)unused;
    part("hearts", hearts); part("answers", answers); part("in_view", in_view); part("wall_camera", wall_camera);
    return NULL;
}
int main(void) {
    pthread_attr_t a; pthread_t t; void *stack = lowalloc(0x100000);                       /* (locals' addresses are words of the texts) */
    setvbuf(stdout, NULL, _IONBF, 0);
    pthread_attr_init(&a);
    if (pthread_attr_setstack(&a, stack, 0x100000) || pthread_create(&t, &a, all, NULL)) { perror("found_28"); return 1; }
    pthread_join(t, NULL);
    printf("found_28: %s\n", failed ? "FAILED" : "ok");
    return failed != 0;
}
