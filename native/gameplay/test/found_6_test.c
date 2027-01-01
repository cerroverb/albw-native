/* Checks for what running converted functions beside the game's own code found (batch 6), expected values from the EU disassembly:
 *   0050E2EC puts a fire effect to the bone of the actor that carries it: one size for x, y and z (EU 4A2D1C..4A2D24); the text had
 *            lost the one for z.
 *   0066FA50 the camera looks for a free place behind Link. It gives up on a blocked tilt that is the one it began with, two integers
 *            (EU 670620); the text compared floats, and a tilt just below 0 is `not a number`.
 *   0068010C prints text: before a centred or right-aligned line it measures the line with a copy of the writer whose place is 0, 0
 *            (EU 6803C8, 680464); in the text the copy kept the place.
 *   0056F588 the widths of a letter are three bytes (EU 56F5C8..56F5D0); in the text the fourth came along.
 *   0052138C where a way out leads: `has it a place in the room?` is 1 or 0 (EU 521388), also for places from 128 on.
 *   004FAF00 a place at exactly the given distance is not nearer (EU 4FAF28 vsqrt.f32, 4FAF34 bhs); the text's root was a double.
 *   006920B0 float to unsigned 64 bits: a shift by 32 and more gives 0 on ARM (EU 6920A0, 6920A8, 6920B0).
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
#define NEVER(f) int f(void) { printf("FAIL %s was called\n", #f); fails++; return 0; }
static uint32_t w(const void *p) { return (uint32_t)(uintptr_t)p; }
#define F(o, off) (*(float *)(uintptr_t)((o) + (off)))
#define U(o, off) (*(uint32_t *)(uintptr_t)((o) + (off)))
#define H(o, off) (*(uint16_t *)(uintptr_t)((o) + (off)))
#define B(o, off) (*(uint8_t *)(uintptr_t)((o) + (off)))
static uint32_t mem(void) { return w(lowalloc(0x2000)); }
static uint32_t word(uint32_t x) { uint32_t m = mem(); U(m, 0) = x; return m; }
static uint32_t bits(float f) { uint32_t u; memcpy(&u, &f, 4); return u; }

/* ---- the effect on the bone */
void func_0050E2EC(uint32_t self);
uint32_t DAT_0050e4b0, DAT_0050e4b4; char s_FireCMY_0050e4b8[] = "FireCMY";
static uint32_t actor, bones, place, handle; static int nstate, nmatrix, nmul, nset;
static int state(uint32_t self) { CHECK(self == actor); nstate++; poison(); return 0; }
int func_004BCAA8(uint32_t self) { CHECK(self == actor); poison(); return 0; }
int func_004BC8D8(uint32_t self) { CHECK(self == actor); poison(); return 0; }
int func_004BEA40(uint32_t self, uint32_t a) { CHECK(self == actor && a == 0); poison(); return 0; }
int func_00491D78(uint32_t out, uint32_t size, uint32_t angles, uint32_t at) {
    CHECK(out && angles == place + 0x4C && at == place + 0x40);
    CHECK(F(size, 0) == 1.5f && F(size, 4) == 1.5f); CHECK(F(size, 8) == 1.5f);                         /* EU 4A2D1C, 4A2D20, 4A2D24 */
    for (uint32_t i = 0; i < 12; i++) F(out, 4 * i) = (float)i;
    nmatrix++; poison(); return 0;
}
int func_001157FC(uint32_t out, uint32_t a, uint32_t b) {
    CHECK(a == bones + 3 * 0x30 && F(b, 0x2C) == 11);
    for (uint32_t i = 0; i < 12; i++) F(out, 4 * i) = 100 + (float)i;
    nmul++; poison(); return 0;
}
int func_003E6DD4(uint32_t h, uint32_t m) { CHECK(h == handle && F(m, 0) == 100 && F(m, 0x2C) == 111); nset++; poison(); return 0; }
NEVER(func_00110848) NEVER(func_001E8268) NEVER(func_00352210) NEVER(func_004A1B9C) NEVER(func_0050ECC8)
static void fire(void) {
    uint32_t states = mem(), effect = mem(), model = mem(), skeleton = mem();
    actor = mem(); bones = mem(); place = mem(); handle = mem(); DAT_0050e4b0 = word(mem()); DAT_0050e4b4 = mem();
    U(states, 0) = w(state); U(actor, 0x974) = actor; U(actor, 0x97C) = states;
    U(actor, 0x9C4) = effect; U(actor, 0x9C8) = 77; U(effect, 0x1C) = 77; U(effect, 0x3C) = 0x41; U(effect, 0xC) = place;
    U(effect, 0x20) = handle; U(effect, 0x24) = 5; U(handle, 0xC) = 5; U(handle, 4) = 1; F(place, 0x3C) = 1.5f;
    U(actor, 0xA14) = 3; U(actor, 0x7A4) = model; U(model, 0x24) = skeleton; U(skeleton, 0x14) = bones;
    poison(); func_0050E2EC(actor);
    CHECK(nstate == 1 && nmatrix == 1 && nmul == 1 && nset == 1 && U(actor, 0x960) == 1 && U(effect, 0x3C) == 0x40);
}

/* ---- the camera's search. (Without a wall, and with a heading above 0: that a heading below 0 becomes a number with its sign,
 * EU 66FF78 vcvt.s32, only shows on ARM64.) */
uint32_t func_0066FA50(uint32_t cam, uint32_t view, uint32_t wall, uint32_t test, float dist);
uint32_t DAT_0066fd3c, DAT_0066fd44, DAT_0066fd50, DAT_00670c38, DAT_00670c3c, DAT_00670c60;
float DAT_0066fd40 = 0.1f, DAT_0066fd48 = 11930465, DAT_0066fd4c = 0, DAT_0066fd54 = 0.05f, DAT_0066fd58 = -0.8f, DAT_0066fd5c = 1, DAT_0066fd60 = 0.01f,
      DAT_0066fd68 = 0.09f, DAT_0066fd70 = -0.95f, DAT_00670124 = -0.9f, DAT_00670128 = 0.3f, DAT_0067012c = 1.04f, DAT_00670130 = 0.999f, DAT_00670134 = -1,
      DAT_00670c40 = 10, DAT_00670c44 = 5.5f, DAT_00670c48 = 6.5f, DAT_00670c50 = 0.8f, DAT_00670c54 = 1.6f, DAT_00670c58 = 4, DAT_00670c5c = 2, DAT_00670c64 = 0.15f;
uint32_t DAT_0066fd64 = 0x3C23D70A, DAT_0066fd6c = 0x3DCCCCCD, DAT_00670c34 = 0xFFFF, DAT_00670c4c = 0x40D00000;
static uint32_t cam, heading_; static int nprobe, blocked;
int func_00556EAC(uint32_t a, uint32_t b) { (void)a; CHECK(b == 0x62); poison(); return 0; }
int func_004ED868(void) { poison(); return 0; }
float func_00554804(uint32_t c, uint32_t moved, uint32_t wall, float step) { CHECK(c == cam && !moved && !wall && step == 0); return (float)(int32_t)U(c, 0xC); }
float func_004D7FBC(uint32_t out, uint32_t from, uint32_t tilt, uint32_t heading, float len) {      /* (which tilt it tries: kept in the result) */
    CHECK(heading == heading_); (void)from; (void)len; F(out, 0) = (float)(int32_t)tilt; F(out, 4) = 0; F(out, 8) = (float)(int32_t)heading; poison(); return 0;
}
float func_0034EE0C(uint32_t c, uint32_t out, uint32_t a, uint32_t b, uint32_t at) { CHECK(c == cam && a && b && at); F(out, 0) = F(out, 4) = F(out, 8) = 0; poison(); return 3; }
int func_004AACA0(uint32_t mgr, uint32_t q, uint32_t mask, uint32_t a) { CHECK(mgr == 0x55 && q && mask == 0xFF && a == 0); poison(); return 0; }
int func_004A8030(uint32_t mgr, uint32_t q, uint32_t mask) {
    CHECK(mgr == 0x55 && mask == 3 && U(q, 4) == cam + 0x1D8);
    nprobe++; if (nprobe > 1000) { printf("FAIL the search does not end\n"); exit(1); }
    if (!blocked) F(cam, 0x21C) = 1;                                                                /* it finds the ground behind the camera */
    poison(); return !blocked;
}
NEVER(func_00114608) NEVER(func_00115154) NEVER(func_0034DC88) NEVER(func_0034E4B0) NEVER(func_004904CC) NEVER(func_004A9F98) NEVER(func_0052E94C) NEVER(func_005549BC) NEVER(func_0058E2B8)
static void camera(void) {
    static const uint32_t TILT[] = {0x10000000, 0x00200000, 0, 0xFFFFFFFF, 0xFFC00000, 0xFF900000, 0xFF000000, 0xF0000000};
    uint32_t view = mem(), limits = mem(); DAT_0066fd3c = word(0x44); DAT_0066fd44 = limits; DAT_0066fd50 = mem(); DAT_00670c38 = word(0x55); DAT_00670c3c = word(0x00800000); DAT_00670c60 = mem();
    for (unsigned i = 0; i < 2 * sizeof TILT / sizeof *TILT; i++) {
        heading_ = i & 2 ? 0x7FFFFFFF : 0x40000000;                               /* (as a float the first is 2^31: EU 66FF78 vcvt stops below it) */
        blocked = i & 1; nprobe = 0; cam = mem(); U(cam, 8) = TILT[i / 2]; U(cam, 0xC) = heading_; U(limits, 0x10) = TILT[i / 2]; poison();
        uint32_t r = func_0066FA50(cam, view, 0, 1, 4);                           /* only a test, no wall, distance 4 */
        CHECK(U(cam, 8) == TILT[i / 2] && U(cam, 0xC) == heading_);             /* EU 670620, 670624: blocked at the tilt it began with, that is all */
        CHECK(nprobe == 1 && r == (uint32_t)blocked);                             /* free: EU 670704 answers 0; blocked: 1 */
    }
}

/* ---- centred text */
float albw_print_original(uint32_t writer, uint32_t text, uint32_t len, float a);
int albw_arabic; float DAT_00680424 = 0, DAT_0068042c = 0.5f; uint32_t DAT_00680428 = 0x7F7FFFFF;
static uint32_t writer, font, tags, text; static int nmeasure, nprint, nbegin, nend; static float printed[8][2];
void rtl_print_glyph(void *a, const void *b, unsigned c, const void *d) { (void)a; (void)b; (void)c; (void)d; printf("FAIL rtl_print_glyph was called\n"); fails++; }
int func_00110D44(void *to, const void *from, uint32_t n) { memcpy(to, from, n); poison(); return 0; }
float func_0059090C(float x) { return ceilf(x); }
static uint32_t read_char(uint32_t reader) { uint32_t at = U(reader, 0); U(reader, 0) = at + 2; poison(); return H(at, 0); }
int func_0056F89C(uint32_t reader, uint32_t f, uint32_t a) { CHECK(f == font && a == 0); U(reader, 4) = w(read_char); U(reader, 8) = 0; poison(); return 0; }
float func_0067F944(uint32_t wr, uint32_t x, uint32_t y, uint32_t s, uint32_t n, float a) {
    CHECK(wr == writer && s == text && n == 5 && a == 0); (void)x; (void)y; return 40;               /* the width of the whole text */
}
int func_0067FB90(uint32_t copy, uint32_t rect, uint32_t from, uint32_t n) {
    CHECK(copy != writer && U(from, 0) == text + 6 && n == 2);                                       /* the second line, "bc" */
    CHECK(U(copy, 0x10) == 0 && U(copy, 0x14) == 0 && U(copy, 0x24) == font);                        /* EU 6803C8, 6803CC, 680464, 680468 */
    F(rect, 0) = 0; F(rect, 8) = 20; nmeasure++; poison(); return 0;
}
int func_00420F00(uint32_t glyph) { poison(); return (int)glyph; }
float func_0041E2D8(uint32_t wr, uint32_t glyph) { (void)glyph; if (nprint < 8) { printed[nprint][0] = F(wr, 0x10); printed[nprint][1] = F(wr, 0x14); } nprint++; poison(); return 0; }
static int glyph_of(uint32_t f, uint32_t g, uint32_t c) { CHECK(f == font && c >= 0x20); B(g, 6) = 10; poison(); return 0; }
static int kerning(uint32_t f, uint32_t before, uint32_t c) { (void)before; CHECK(f == font && c >= 0x20); poison(); return 0; }
static int baseline(uint32_t f) { CHECK(f == font); poison(); return 0; }
static int begin_(uint32_t t, uint32_t c) { CHECK(t == tags && U(c, 0) == writer); nbegin++; poison(); return 0; }
static int end_(uint32_t t, uint32_t c) { CHECK(t == tags && U(c, 0) == writer); nend++; poison(); return 0; }
static int tag(uint32_t t, uint32_t c, uint32_t ctx) {                                               /* 3: a new line, 4: the end */
    CHECK(t == tags && U(ctx, 0) == writer && (c == 10 || c == 0));
    if (c == 0) { poison(); return 4; }
    F(writer, 0x14) += 16; poison(); return 3;
}
static void centred(void) {
    static const uint16_t S[] = {'a', 'a', 10, 'b', 'c', 0};
    uint32_t fv = mem(), tv = mem(); font = mem(); tags = mem(); text = mem(); U(font, 0) = fv; U(tags, 0) = tv; memcpy((void *)(uintptr_t)text, S, sizeof S);
    U(fv, 0x44) = w(glyph_of); U(fv, 0x4C) = w(kerning); U(fv, 0x54) = w(baseline); U(tv, 0xC) = w(tag); U(tv, 0x14) = w(begin_); U(tv, 0x18) = w(end_);
    for (uint32_t way = 0; way < 3; way++) {                                                         /* left, centred, right */
        writer = mem(); F(writer, 8) = F(writer, 0xC) = 1; F(writer, 0x10) = 100; F(writer, 0x14) = 50; U(writer, 0x24) = font; U(writer, 0x30) = 0x7F7FFFFF;
        U(writer, 0x40) = way; U(writer, 0x44) = tags; nmeasure = nprint = nbegin = nend = 0; poison();
        CHECK(albw_print_original(writer, text, 5, 0) >= 20);
        CHECK(nbegin == 1 && nend == 1 && nprint == 4 && nmeasure == (way != 0));
        CHECK(printed[2][1] == 66 && printed[2][0] - printed[0][0] == (way == 0 ? 0 : way == 1 ? 10 : 20));   /* EU 680410..68041C, 680494..6804A0 */
    }
}

/* ---- the widths of a letter */
uint32_t func_0056F588(uint32_t font_, uint32_t c);
uint32_t func_0056F600(uint32_t f, uint32_t c) { (void)f; poison(); return c == '?' ? 0xFFFF : c - 0x20; }
static void widths(void) {
    uint32_t f = mem(), info = mem(), map[2] = {mem(), mem()}; U(f, 0xC) = info; H(info, 6) = 2; U(info, 0x10) = map[0]; U(map[0], 4) = map[1];
    H(info, 8) = 0x0201; B(info, 10) = 0x84; B(info, 11) = 0x99;                                     /* those of a letter that has none */
    for (uint32_t m = 0; m < 2; m++) { H(map[m], 0) = (uint16_t)(m * 8); H(map[m], 2) = (uint16_t)(m * 8 + 7); for (uint32_t i = 0; i < 27; i++) B(map[m], 8 + i) = (uint8_t)(0x80 + 32 * m + i); }
    for (uint32_t i = 0; i < 18; i++) {
        uint32_t a = 0x80 + 32 * (i / 8) + 3 * (i % 8), want = i < 16 ? a | (a + 1) << 8 | (a + 2) << 16 : 0x840201;
        poison(); CHECK(func_0056F588(f, 0x20 + i) == want);
    }
    poison(); CHECK(func_0056F588(f, '?') == 0x888786);                                              /* EU 56F578, 56F580: letter 2 stands in */
}

/* ---- where a way out leads */
uint32_t func_0052138C(uint32_t actor_, uint32_t out);
static void way_out(void) {
    static const int16_t PLACE[] = {0, 1, 99, 127, 128, 200, 256, 1000, 0x7F80, 0x7FFF, -1, -2, -128, -129, -300, -32768};
    for (unsigned i = 0; i < sizeof PLACE / sizeof *PLACE; i++) {
        uint32_t a = mem(), out = mem(); H(a, 0x42) = 0xFF05; H(a, 0x44) = 12; H(a, 0x2C) = (uint16_t)PLACE[i]; B(out, 0xA) = 0x77; poison();
        CHECK(func_0052138C(a, out) == 1 && B(out, 0) == 5 && U(out, 4) == 12 && H(out, 8) == (uint16_t)PLACE[i]);
        CHECK(B(out, 0xA) == (PLACE[i] >= 0));                                                       /* EU 521388 */
    }
    uint32_t a = mem(), out = mem(); H(a, 0x44) = 0xFFFF; CHECK(func_0052138C(a, out) == 0); H(a, 0x44) = 3; H(a, 0x42) = 0xFF; CHECK(func_0052138C(a, out) == 0);
}

/* ---- is the place nearer than that? */
void func_004FAF00(uint32_t self, uint32_t kind, uint32_t at, float dist);
uint32_t DAT_004faf68 = 0x838; static uint32_t link_;
uint32_t func_00520FC0(void) { poison(); return link_; }
static void nearer(void) {
    link_ = mem();
    for (int i = 0; i < 4000; i++) {
        uint32_t self = mem(), at = i & 1 ? mem() : link_; float dx = (float)i * 0.013f, dz = (float)(i % 7) * 0.4f, d = sqrtf(dx * dx + dz * dz);
        F(self, 0x3D0) = 0; F(at, 0) = dx; F(at, 4) = 9; F(at, 8) = dz; F(self, 0x3D8) = 0;
        for (int k = 0; k < 2; k++) {
            float limit = k ? nextafterf(d, 1e9f) : d;                                               /* as far as that, and a hair further */
            U(self, 0x5A0) = 1; poison(); func_004FAF00(self, 0x1234, i & 1 ? at : 0, limit);
            if (U(self, 0x5A0) != (k ? 0x100001u : 1u)) { CHECK(!"4FAF34"); return; }
        }
        CHECK(F(self, 0x83C) == dx && F(self, 0x840) == 9 && F(self, 0x844) == dz && H(self, 0x838) == 0x1234 && B(self, 0x8B7) == !(i & 1));
    }
}

/* ---- float to 64 bits */
uint64_t func_006920B0(uint32_t f, uint32_t a);
NEVER(func_00114D80) NEVER(halt_baddata)
static void to_64(void) {
    static const float T[] = {0, 1e-30f, 0.25f, 0.99f, 1, 1.5f, 2, 1000.7f, 65536, 8388609, 20480000, 2147483648.0f, 4294967040.0f, 4294967296.0f, 1e10f, 1e15f, 9e18f, 1.8e19f};
    for (unsigned i = 0; i < sizeof T / sizeof *T; i++) { poison(); CHECK(func_006920B0(bits(T[i]), 7) == (uint64_t)T[i]); }
}

static void *run_all(void *x) { fire(); camera(); centred(); widths(); way_out(); nearer(); to_64(); return x; }
int main(void) {
#if defined(__x86_64__)
    pthread_attr_t a; pthread_t t; pthread_attr_init(&a); pthread_attr_setstack(&a, lowalloc(1 << 20), 1 << 20);
    if (pthread_create(&t, &a, run_all, NULL)) return 2;
    pthread_join(t, NULL);
#else
    run_all(NULL);
#endif
    if (!fails) printf("found_6: ok\n");
    return fails != 0;
}
