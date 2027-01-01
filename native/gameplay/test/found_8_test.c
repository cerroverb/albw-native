/* Checks for corrections of BOOT_LOG 250 (converted and matched texts beside the game's code), expected values from the EU
 * disassembly:
 *   0034E4B0 the camera while Link is a painting: when something blocks the view, the point it looks at comes nearer to Link
 *            in 8 steps, an eighth of the way each (EU 34EC74..34ED20). The text had lost two copies of a vector: it was at
 *            Link's own place at once.
 *   00188824 a thing that was thrown comes to rest on the ground when it falls slower than 0.1, also when that is exactly 0:
 *            -0.0 as bits, compared with a sign (EU 188A60 vneg, 188A6C cmp, 188A70 bge).
 *   00495CF4 the scroll bar of a debug menu: two calls with two words on the stack (EU 495CF0, 495D4C stm sp, {r0, r7}).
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
#define CASE(i, c) do { if (!(c)) { printf("FAIL %s:%d case %d: %s\n", __FILE__, __LINE__, (int)(i), #c); fails++; } } while (0)
#define CHECK(c) CASE(0, c)
static uint32_t w(const void *p) { return (uint32_t)(uintptr_t)p; }
#define F(o, off) (*(float *)(uintptr_t)((o) + (off)))
#define U(o, off) (*(uint32_t *)(uintptr_t)((o) + (off)))
#define H(o, off) (*(uint16_t *)(uintptr_t)((o) + (off)))
#define B(o, off) (*(uint8_t *)(uintptr_t)((o) + (off)))
static uint32_t mem(void) { return w(lowalloc(0x2000)); }
static uint32_t word(uint32_t x) { uint32_t m = mem(); U(m, 0) = x; return m; }
static int near_(float a, float b) { return fabsf(a - b) < 1e-5f; }

/* ---- the camera beside a wall; what comes before the blocked view is kept out of it (no push, no turn) */
void func_0034E4B0(uint32_t cam, float *view, uint32_t hit);
float DAT_0034e844 = 0, DAT_0034e858 = 0.5f, DAT_0034e85c = 11930465, DAT_0034e860 = 0x1p-24f, DAT_0034e868 = 1.66666663f, DAT_0034e86c = 1, DAT_0034ed30 = 0.005f,
    DAT_0034ed34 = 0.001f, DAT_0034ed38 = 0.09f, DAT_0034ed3c = 3.40282347e+38f, DAT_0034ed44 = 3, DAT_0034ed48 = 0.01f, DAT_0034ed50 = 0.85f,
    DAT_0034ed54 = 0.06666667f, DAT_0034ed58 = 0.15f, DAT_0034ed68 = 0.125f;
int DAT_0034e848 = 0x3A4FA4FC, DAT_0034ed4c = 0x3A83126F, DAT_0034ed5c = 0x3F7FF972;
uint32_t DAT_0034e84c = 0x0B60B609, DAT_0034e850, DAT_0034e854, DAT_0034e864, DAT_0034ed40 = 10000, DAT_0034ed60, DAT_0034ed64;
static uint32_t cam, wall, link_; static float part[2]; static int isfree, nlook;
int func_004ED868(void) { poison(); return 1; }
uint32_t func_00554A2C(uint32_t c, const float *view, uint32_t z) { (void)view; CHECK(c == cam && z == 0); poison(); return wall; }
int func_004904CC(float a, float b) { (void)a; (void)b; poison(); return 0; }
uint32_t func_0058E2B8(const int *a) { (void)a; poison(); return 0; }
int func_0048B5D4(float *q, const float *axis, uint32_t a) { (void)q; (void)axis; (void)a; poison(); return 0; }
int func_00491B3C(float *m, const float *q) { (void)m; (void)q; poison(); return 0; }
int func_004323A0(void *plane, const void *v) { (void)plane; (void)v; poison(); return 0; }
int func_004356B4(void *plane) { (void)plane; poison(); return 0; }
int func_00553EC4(uint32_t c, float *push, float *box, float *a, float *b, float *d, void *plane, int side) {
    (void)box; (void)a; (void)b; (void)d; (void)plane; (void)side; CHECK(c == cam); push[0] = push[1] = push[2] = 0; poison(); return 0;
}
int func_004D838C(float *v, const float *to, float a, float b, float most) { (void)v; (void)to; (void)a; (void)b; (void)most; poison(); return 0; }
float func_00542350(uint32_t link, int z) { CHECK(link == cam + 0x98 && z == 0); poison(); return 1.5f; }
int func_0036FA1C(uint32_t timer, int z) { CHECK(timer == cam + 0x44 && z == 0); poison(); return 0; }
int func_00588CFC(uint32_t mgr, float *how, const float *at, const float *eye, const float *from, int z, float a, float b, float c) {
    (void)at; (void)eye; CHECK(mgr == 0x4321 && z == 0 && a == b && c == 0 && from[0] == 10 && from[1] == 3.5f && from[2] == -20);
    how[0] = part[0]; how[1] = part[1]; nlook++; poison(); return isfree;
}
static void wall_camera(void) {
    uint32_t hit = mem(), box = mem(), game = mem(); link_ = mem();
    F(link_, 0) = 10; F(link_, 4) = 2; F(link_, 8) = -20;
    U(hit, 0x20) = mem(); DAT_0034e850 = mem(); DAT_0034e854 = mem(); DAT_0034ed60 = word(game); U(game, 0x1C) = link_; DAT_0034ed64 = word(0x4321);
    DAT_0034e864 = mem(); for (int i = 0; i < 1024; i++) F(DAT_0034e864, 4 * i) = 1;
    wall = mem(); U(wall, 0x40C) = mem(); U(U(wall, 0x40C), 0x18) = box; F(box, 0x40) = F(box, 0x48) = 5;
    static const float PART[][2] = {{0.25f, 0.5f}, {0.5f, 0.25f}, {1, 0}, {0.75f, 1}};
    for (int k = 0; k < 4; k++) for (int n = 0; n < 11; n++) {                                         /* n: steps made so far, 8 at most */
        cam = mem(); H(cam, 0x228) = 0xFFFF; B(cam, 0x164) = 1; B(cam, 0x166) = 1; B(cam, 0x17B) = 3; B(cam, 0x17C) = (uint8_t)(n > 8 ? 8 : n);
        float view[6] = {14, 9, -12, 13, 7, -18}, m = PART[k][0] < PART[k][1] ? PART[k][0] : PART[k][1], t = (float)(n < 8 ? n + 1 : 8) / 8;
        isfree = 0; nlook = 0; memcpy(part, PART[k], 8); poison(); func_0034E4B0(cam, view, hit);
        float x = 10 + 3 * (1 + (m - 1) * t), z = -20 + 2 * (1 + (m - 1) * t);                         /* Link + (what it looks at - Link) * part */
        CASE(k * 100 + n, nlook == 1 && B(cam, 0x17C) == (n < 8 ? n + 1 : 8));
        CASE(k * 100 + n, near_(view[3], x) && near_(view[4], 3.5f) && near_(view[5], z));             /* EU 34ED20 */
        CASE(k * 100 + n, near_(view[0], x + 1) && near_(view[1], 3.5f + 2) && near_(view[2], z + 6)); /* the eye goes along: EU 34ED78 */
        for (int i = 0; i < 6; i++) CASE(k * 100 + n, F(cam, 0x26C + 4 * i) == view[i]);
        float again[6] = {14, 9, -12, 13, 7, -18}; isfree = 1; poison(); func_0034E4B0(cam, again, hit);
        CASE(k * 100 + n, again[0] == 14 && again[3] == 13 && again[4] == 7 && again[5] == -18);       /* nothing in the way */
    }
}

/* ---- a thrown thing */
uint32_t func_00188824(uint32_t self);
float DAT_00188b60 = -0.8f, DAT_00188b64 = 0.025f, DAT_00188b68 = 0.0125f, DAT_00188b6c = 0.02f, DAT_00188b90 = -0.0125f, DAT_00188b94 = 0.1f, DAT_00188b98 = 0.01f,
    DAT_00188bb0 = 0.3f;
uint32_t DAT_00188b70 = 0, DAT_00188b74 = 0x6F5988, DAT_00188b9c = 0x3F800000, _DAT_00188ba0 = 0x3DCCCCCD; uint8_t DAT_00188ba0; int DAT_00188bb4 = 0x358637BE;
char s_SE_OBJ_FALL_WATER_FLAT_00188b78[] = "SE_OBJ_FALL_WATER_FLAT", s__SE_OBJ_LAND_00188ba3[] = "@SE_OBJ_LAND", s_cf_00188ba3[] = "cf";
static uint32_t thing; static int nsound, rest;
int func_00150A84(uint32_t o, uint32_t name, uint32_t z) {
    CHECK(o == thing && z == 0 && U(name, 0) == 0x6F5988 && !strcmp((char *)(uintptr_t)U(name, 4), "SE_OBJ_LAND")); nsound++; poison(); return 0;
}
int func_00187C38(uint32_t o) { CHECK(o == thing); poison(); return 1; }
int func_00188F3C(uint32_t o) { CHECK(o == thing); poison(); return 0; }
int func_00520ED8(uint32_t o) { CHECK(o == thing); poison(); return 0; }
int func_00520EE4(uint32_t o) { CHECK(o == thing); poison(); return 0; }
int func_00521018(uint32_t o) { CHECK(o == thing); poison(); return 0; }
int func_0052107C(uint32_t o) { CHECK(o == thing); poison(); return 1; }                              /* it stands on the ground */
int func_00520FF8(uint32_t o) { (void)o; CHECK(!"in water"); return 0; }
int func_001891A0(uint32_t o) { (void)o; CHECK(!"in water"); return 0; }
int func_00659544(uint32_t sm, int to) { CHECK(sm == thing + 0x4FC && to == 0); rest++; poison(); return 0; }
static void thrown(void) {
    /* {speed up before the frame, what happens: 0 it still rises, 1 it rests, 2 it bounces}; the frame takes 0.025 away (0.0125 for kind 2) */
    static const struct { float speed; int kind, what; } T[] = {{0.025f, 0, 1}, {0.0125f, 2, 1}, {0, 0, 1}, {-0.07f, 0, 1}, {-0.08f, 0, 2}, {-0.3f, 0, 2}, {0.5f, 0, 0},
        {-0.0875f, 2, 2}};
    for (unsigned i = 0; i < 2 * sizeof T / sizeof *T; i++) {
        int k = (int)i / 2, heard = i & 1; thing = mem(); nsound = rest = 0; F(thing, 0x3E0) = T[k].speed; F(thing, 0x3DC) = 1; F(thing, 0x3E4) = -2;
        B(thing, 0x6E0) = (uint8_t)T[k].kind; B(thing, 0x67D) = (uint8_t)heard; float v = T[k].speed - (T[k].kind == 2 ? 0.0125f : 0.025f); poison();
        func_00188824(thing);
        if (T[k].what == 1) CASE(i, rest >= 1 && nsound == !heard && U(thing, 0x3DC) == 0 && U(thing, 0x3E0) == 0 && U(thing, 0x3E4) == 0);
        if (T[k].what == 2) CASE(i, rest == 0 && nsound == 1 && near_(F(thing, 0x3DC), 0.98f * 0.3f) && near_(F(thing, 0x3E0), -v * 0.3f) && near_(F(thing, 0x3E4), -0.98f * 0.6f));
        if (T[k].what == 0) CASE(i, rest == 0 && nsound == 0 && near_(F(thing, 0x3DC), 0.98f) && near_(F(thing, 0x3E0), v));
    }
}

/* ---- a scroll bar */
void func_00495CF4(uint32_t self, uint32_t at, uint32_t size, float first, float last);
uint32_t bss_0079DD48[4], bss_0079DFCC[4];
static uint32_t renderer; static int nbox;
static int box_(uint32_t r, uint32_t at, uint32_t size, uint32_t color, uint32_t color2, uint32_t flag) {
    CHECK(r == renderer && color == color2 && flag == 0 && color == w(nbox ? bss_0079DFCC : bss_0079DD48));
    CHECK(F(at, 0) == 5 && F(size, 0) == 2 && F(at, 4) == (nbox ? 30 - 40 * 0.25f : 30) && F(size, 4) == (nbox ? 40 * 0.5f : 40)); nbox++; poison(); return 0;
}
static void bar(void) {
    uint32_t at = mem(), size = mem(), vt = mem(); renderer = word(vt); U(vt, 0x28) = w((void *)box_);
    F(at, 0) = 5; F(at, 4) = 30; F(size, 0) = 2; F(size, 4) = 40; nbox = 0; poison();
    func_00495CF4(renderer, at, size, 0.25f, 0.75f); CHECK(nbox == 2);
}

static void *run_all(void *x) { wall_camera(); thrown(); bar(); return x; }
int main(void) {
    setvbuf(stdout, NULL, _IONBF, 0);
#if defined(__x86_64__)
    pthread_attr_t a; pthread_t t; pthread_attr_init(&a); pthread_attr_setstack(&a, lowalloc(1 << 20), 1 << 20);
    if (pthread_create(&t, &a, run_all, NULL)) return 2;
    pthread_join(t, NULL);
#else
    run_all(NULL);
#endif
    if (!fails) printf("found_8: ok\n");
    return fails != 0;
}
