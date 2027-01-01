/* Checks for corrections that came from running converted functions beside the game's own code (batch 13, BOOT_LOG 250), expected
 * values from the EU disassembly:
 *   00400748 draws a window of the menus: one shader constant holds the size and the place of the pane. The place's y (EU 400800
 *            vstmia r3, {s0, s1}) was a word of the pane's matrix in the text.
 *   00670D14 the camera of a second kind of view looks for a tilt from where nothing hides Link. Is it the one wanted? Two integers
 *            (EU 6716FC, 67181C, 67187C); the text compared floats, a tilt just below 0 is `not a number`: the search never ended, and
 *            one that is blocked went on past its start.
 *   00650A24 Link as a painting: how far does a line along a wall's triangle go? A start more than 0.01 behind the triangle's plane is
 *            not on it (EU 650F40 vcmpe ; 650F48 blt); the text only had the other side (EU 650F58 bhi).
 *            And the port's own rule (BOOT_LOG 160bi, 196) for a start on an edge, where the game finds no way out and he stops for good:
 *            it missed the distance -0.
 * poison() (poison.h) makes a lost result a known wrong value. On -m64 the texts go through tools/ptr32.py --native, as
 * tools/link64.sh does it, and run on a stack below 4 GiB. */
#include <pthread.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include <xmmintrin.h>
#include "lowmem.h"
#include "poison.h"

static int fails;
#define CASE(i, c) do { if (!(c)) { printf("FAIL %s:%d case %d: %s\n", __FILE__, __LINE__, (int)(i), #c); fails++; } } while (0)
#define CHECK(c) CASE(0, c)
#define NEVER(f) int f(void) { printf("FAIL %s was called\n", #f); fails++; return 0; }
static uint32_t w(const void *p) { return (uint32_t)(uintptr_t)p; }
#define F(o, off) (*(float *)(uintptr_t)((o) + (off)))
#define U(o, off) (*(uint32_t *)(uintptr_t)((o) + (off)))
#define H(o, off) (*(uint16_t *)(uintptr_t)((o) + (off)))
#define B(o, off) (*(uint8_t *)(uintptr_t)((o) + (off)))
static uint32_t mem(void) { return w(lowalloc(0x4000)); }
static uint32_t word(uint32_t x) { uint32_t m = mem(); U(m, 0) = x; return m; }

/* ---- a window of the menus */
uint32_t func_00400748(uint32_t draw, uint32_t cmds, uint32_t pane, uint32_t block);
static uint32_t draw, pane, block; static int ncolour, nframe;
uint32_t func_004030E4(uint32_t d, uint32_t cmds, int a, int b, int c, int e) {
    CHECK(d == draw && cmds == 0x1000 && a == 1 && b == 0xE && c == 7 && e == 1); poison(); return cmds + 0x10;
}
float func_00568B68(uint32_t p) { CHECK(p == pane); return -160; }
float albw_lyt_vtx_pos_y(const unsigned char *p) { CHECK(w(p) == pane); return 48; }
int func_00401498(uint32_t d, uint32_t colours, uint32_t alpha) {
    CHECK(d == draw && colours == (B(pane, 0xCE) & 1 ? pane + 0xB4 : 0) && alpha == 200); ncolour++; poison(); return 0;
}
uint32_t func_00403154(uint32_t d, uint32_t cmds, uint32_t p, uint32_t b, uint32_t at) {
    CHECK(d == draw && cmds == 0x1010 && p == pane && b == block && F(at, 0) == -160 && F(at, 4) == 48); nframe++; poison(); return cmds + 0x20;
}
NEVER(func_00403534) NEVER(func_00403A38) NEVER(func_00403BEC)
static void window(void) {
    for (int i = 0; i < 2; i++) {
        draw = mem(); pane = mem(); block = mem(); ncolour = nframe = 0; B(draw, 0x31) = 2; B(pane, 0xCE) = (uint8_t)i; B(pane, 0x46) = 200;
        F(pane, 0x3C) = 320; F(pane, 0x40) = 96; for (uint32_t k = 0; k < 12; k++) F(pane, 0x48 + 4 * k) = 1000 + (float)k;
        poison(); uint32_t r = func_00400748(draw, 0x1000, pane, block);
        CASE(i, r == 0x1030 && ncolour == 1 && nframe == 1 && B(draw, 0x31) == 5 + i && F(draw, 0x5FC) == 2 + i);
        uint32_t at = draw + 0x1F8 + 0x20;
        if (i) {
            CASE(i, F(at, 0) == 320 && F(at, 4) == 96 && F(at, 8) == -160);              /* EU 4007EC ldm ; 4007FC stm ; 400800 */
            CASE(i, F(at, 12) == 48); at += 0x10;                                        /* EU 400800: s1 */
        }
        for (uint32_t k = 0; k < 12; k++) CASE(i, F(at, 4 * k) == 1000 + (float)k);
    }
}

/* ---- the camera's search */
uint32_t func_00670D14(uint32_t cam, uint32_t view, uint32_t wall, uint32_t test, float dist);
uint32_t DAT_006710c4, DAT_006710cc, DAT_006710d8, DAT_00671e1c, DAT_00671e20, DAT_00671e40, DAT_00671e18 = 0xFFFF, DAT_00671e30 = 0x40D00000;
float DAT_006710c8 = 0.1f, DAT_006710d0 = 11930465, DAT_006710d4 = 0, DAT_006710dc = -0.8f, DAT_006710e0 = 1, DAT_006710e4 = 0.8f, DAT_006710e8 = 0.3f,
      DAT_006710ec = 1.04f, DAT_006710f0 = 0.999f, DAT_00671520 = -1, DAT_00671e24 = 10, DAT_00671e28 = 5.5f, DAT_00671e2c = 6.5f, DAT_00671e34 = 1.6f,
      DAT_00671e38 = 4, DAT_00671e3c = 2, DAT_00671e44 = 0.15f;
static uint32_t cam, heading_; static int nprobe, ndirection; static float side;
int func_00556EAC(uint32_t a, uint32_t b) { CHECK(a == 0x44 && b == 0x62); poison(); return 0; }
int func_004ED868(void) { poison(); return 0; }
int func_00110D44(void *to, const void *from, uint32_t n) { memcpy(to, from, n); poison(); return 0; }
float func_00554804(uint32_t c, uint32_t moved, uint32_t wall, float step) { CHECK(c == cam && !moved && !wall && step == 0); return (float)(int32_t)U(c, 0xC); }
float func_004D7FBC(uint32_t out, uint32_t from, uint32_t tilt, uint32_t heading, float len) {
    CHECK(from && (tilt == U(cam, 8) || side < 0) && heading == heading_ && len > 0); if (out == cam + 0x1F8) ndirection++;
    F(out, 0) = 0; F(out, 4) = 0; F(out, 8) = len; poison(); return 0;
}
float func_0034EE0C(uint32_t c, uint32_t out, uint32_t a, uint32_t b, uint32_t at) { CHECK(c == cam && a && b && at); F(out, 0) = F(out, 4) = F(out, 8) = 0; poison(); return 3; }
int func_004A8030(uint32_t mgr, uint32_t q, uint32_t mask) {                              /* it finds the ground behind the camera */
    CHECK(mgr == 0x55 && mask == 3 && U(q, 4) == cam + 0x1D8);
    if (++nprobe > 1000) { printf("FAIL %s: the search does not end\n", __FILE__); exit(1); }
    F(cam, 0x21C) = side; poison(); return 1;
}
NEVER(func_00114608) NEVER(func_00115154) NEVER(func_0034DC88) NEVER(func_0034E4B0) NEVER(func_004904CC) NEVER(func_004A9F98) NEVER(func_004AACA0)
NEVER(func_0052E94C) NEVER(func_005549BC) NEVER(func_0058E2B8)
static void camera(void) {
    static const uint32_t TILT[] = {0x10000000, 0x00200000, 0, 0xF0000000, 0xFF000000, 0xFF900000, 0xFFC00000, 0xFFFFFFFF};
    uint32_t view = mem(), limits = mem(), mode = _mm_getcsr(); DAT_006710c4 = word(0x44); DAT_006710cc = limits; DAT_006710d8 = mem(); DAT_00671e1c = word(0x55);
    DAT_00671e20 = word(0x00800000); DAT_00671e40 = mem();
    _mm_setcsr((mode & ~0x40u) | 0x8000); side = 1;                                        /* as the game runs (sdk/os.c) */
    for (unsigned i = 0; i < sizeof TILT / sizeof *TILT; i++) for (uint32_t turned = 0; turned < 3; turned++) {
        heading_ = turned == 2 ? 0x7FFFFFFF : turned << 30;                                /* (as a float the last is 2^31: EU 67117C vcvt stops below it) */
        nprobe = ndirection = 0; cam = mem(); U(cam, 8) = TILT[i]; U(cam, 0xC) = heading_; U(limits, 0x10) = TILT[i]; poison();
        uint32_t r = func_00670D14(cam, view, 0, 1, 4);                                    /* only a test, no wall, distance 4 */
        CASE(TILT[i], r == 0 && nprobe == 1 && U(cam, 8) == TILT[i] && B(cam, 0x130) == 0);  /* EU 67187C, 6718FC; 671708 */
        CASE(TILT[i], ndirection == 1 && F(cam, 0x200) == 1);                              /* EU 671184, 6711BC */
    }
    side = -1; heading_ = 0;                                                               /* what it hits looks the other way: blocked */
    for (unsigned i = 0; i < sizeof TILT / sizeof *TILT; i++) {
        nprobe = ndirection = 0; cam = mem(); U(cam, 8) = TILT[i]; U(limits, 0x10) = TILT[i]; poison();
        func_00670D14(cam, view, 0, 1, 4);
        CASE(TILT[i], nprobe == 1 && U(cam, 8) == TILT[i]);                                /* EU 67181C: this is where it began */
    }
    _mm_setcsr(mode);
}

/* ---- along a wall */
int func_00650A24(uint32_t walker, uint32_t result, uint32_t step);
uint32_t DAT_00650e14, DAT_00650e18, DAT_00650e2c = 0xFF7FFFFF, DAT_00650e30 = 0, DAT_00650e34 = 0x3A83126F, DAT_00651ad4, DAT_00652134 = 0x38D1B717, DAT_00652138,
         DAT_0065213c = 0x3F800000, DAT_00652140 = 0x7F7FFFFF, DAT_00652144 = 0x3F7FBE77, DAT_00652148 = 0x7F7FFFFF, DAT_0065214c = 0x3A83126F;
float DAT_00650e1c = -1, DAT_00650e20 = 0.01f, DAT_00650e24 = 0.001f, DAT_00650e28 = -0.001f, DAT_00650e38 = 0.005f, DAT_00650e3c = -0.005f, DAT_00651214 = -0.01f,
      DAT_00651acc = -0.9f, DAT_00651ad0 = -0.01f, DAT_00651ad8 = -0.001f;
int func_00688AB0(uint32_t list) { memset((void *)(uintptr_t)list, 0, 16); poison(); return (int)list; }
static float over; static int nover;
float func_0010F1F8(uint32_t link, float d) { (void)link; over = d; nover++; poison(); return 0; }       /* (the face is taken off the list: the line goes on) */
NEVER(func_00115B68) NEVER(func_00115CE4) NEVER(func_00115DC8) NEVER(func_00115E10) NEVER(func_001EA738) NEVER(func_0048C258) NEVER(func_00491404)
static void v3(uint32_t o, float x, float y, float z) { F(o, 0) = x; F(o, 4) = y; F(o, 8) = z; }
static void along(void) {
    static const struct { float before, len; int answer; } T[] = {
        {0, 1, 0}, {0.005f, 1, 0}, {-0.005f, 1, 0},                                        /* on the triangle, the line ends inside it */
        {0.5f, 1, 3}, {-0.02f, 1, 3}, {-0.5f, 1, 3}, {-30, 1, 3}};                         /* EU 650F58 bhi ; 650F48 blt: no way out, answer 3 */
    DAT_00650e14 = mem(); DAT_00650e18 = mem(); DAT_00651ad4 = mem();
    for (unsigned i = 0; i < sizeof T / sizeof *T; i++) {
        uint32_t walker = mem(), result = mem(), step = mem(), face = mem(), faces = mem();
        U(walker, 4) = mem(); B(walker, 0x3DC2) = 1; F(walker, 0x58) = 1;                  /* no other faces */
        F(face, 0x38) = 1; v3(face + 0x3C, 0, -1, 0); v3(face + 0x48, -1, 0, 0); v3(face + 0x54, 0.6f, 0.8f, 0); F(face, 0x68) = 8;
        U(step, 0) = face; v3(step + 4, 2, 2, T[i].before); v3(step + 0x10, 1, 0, 0); v3(step + 0x1C, 0, 1, 0); F(step, 0x2C) = T[i].len; U(step, 0x30) = faces;
        U(result, 0x28) = 4; poison();
        int r = func_00650A24(walker, result, step);
        CASE(i, r == T[i].answer && U(result, 0x28) == 5);
        CASE(i, U(result, 0x20) == (r == 0 ? face : 0));
        if (!T[i].answer) CASE(i, F(result, 4) == 3 && F(result, 8) == 2 && F(result, 12) == T[i].before && F(result, 0x10) == 1);
    }
}

/* On purpose not as in the game (PORT in the text): from a start on the face, or up to 0.01 outside an edge, there always is a way out, if none is found 0.001 ahead */
static void out(void) {
    static const struct { float x, y, dx, dy, d; } T[] = {
        {0.5f, 2, -1, 0, 0.5f}, {2, 0.25f, 0, -1, 0.25f},                                  /* as in the game: over the edges x = 0 and y = 0 */
        {0, 2, -1, 0, 0.001f}, {2, 0, 0, -1, 0.001f}, {-0.008f, 2, -1, 0, 0.001f},         /* from one of them, and from outside it */
        {0, 2, -0.8f, 0.6f, 0.001f}, {3, 0, 0.8f, -0.6f, 0.001f},                          /* along the third edge (the distance is -0) */
        {4, 7, 1, 0, 0.001f}, {2, -0.008f, 0.9999875f, -0.005f, 0.001f},                   /* from the third edge; almost along the edge that it is outside */
        {-0.02f, 2, -1, 0, 0}, {2, -0.02f, 0, -1, 0}};                                     /* not on the face: no way out, answer 3 */
    for (unsigned i = 0; i < sizeof T / sizeof *T; i++) {
        uint32_t walker = mem(), result = mem(), step = mem(), face = mem(), faces = mem();
        U(walker, 4) = mem(); B(walker, 0x3DC2) = 1; F(walker, 0x58) = 1; U(faces, 4) = faces; U(faces, 8) = 1;
        F(face, 0x38) = 1; v3(face + 0x3C, 0, -1, 0); v3(face + 0x48, -1, 0, 0); v3(face + 0x54, 0.6f, 0.8f, 0); F(face, 0x68) = 8;
        U(step, 0) = face; v3(step + 4, T[i].x, T[i].y, 0); v3(step + 0x10, T[i].dx, T[i].dy, 0); v3(step + 0x1C, 0, 1, 0); F(step, 0x2C) = 20; U(step, 0x30) = faces;
        U(result, 0x28) = 4; nover = 0; poison();
        int r = func_00650A24(walker, result, step);
        CASE(i, T[i].d ? r != 3 && nover == 1 && over == T[i].d - 20 && U(faces, 8) == 0 : r == 3 && !nover);
    }
}

static void *run_all(void *x) { window(); along(); out(); camera(); return x; }
int main(void) {
    setvbuf(stdout, NULL, _IONBF, 0);
#if defined(__x86_64__)
    pthread_attr_t a; pthread_t t; pthread_attr_init(&a); pthread_attr_setstack(&a, lowalloc(1 << 20), 1 << 20);
    if (pthread_create(&t, &a, run_all, NULL)) return 2;
    pthread_join(t, NULL);
#else
    run_all(NULL);
#endif
    if (!fails) printf("found_13: ok\n");
    return fails != 0;
}
