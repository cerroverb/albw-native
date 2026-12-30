/* Checks for sign tests that had become tests for NaN in converted texts, and for values that a call leaves in r1 or r2 (BOOT_LOG 249).
 * `vcmpe; vmrs; blt` (or vaddge / vsublt / vmovlt) asks for "less"; the texts asked whether one of the two is NaN, so ordinary
 * numbers always took the branch for ">=":
 *   00454CB8 the marker of Link's place on the map: the arrow's angle (EU 00454E10..00454F20), the rounding of x (00454F98..00454FC0)
 *   00469774 an icon on a dungeon's map: the rounding of x (EU 00469794..004697B8)
 *   00448A94 dragging the large map: the sign of a cut move in y (EU 00448BB0..00448C0C)
 *   00393648 an area that moves the camera away: its end towards greater x and z (EU 003936C4..003936E8); entered through 00393644
 *   001AD140 the ghosts: the side they face (EU 001AD414..001AD45C)
 *   00266858 the shell of EnemyJewelRock (EU 002668C0..002668F4, 002669B0..002669E0), 002EA8F8 and 002F1B2C EnemyMediumGanon in a
 *            wall (EU 002EAB88..002EABB8, 002F1C98..002F1CC8): the end of an animation that runs backwards
 * Second values:
 *   00564398 the parts of a time: EU 00564398 divides, 005643A0 `mov r4, r2` keeps the remainder (the text used the divisor)
 *   0016BCBC the colour of an effect in the light: r1 = 12 (EU 0016BCCC) lives through the call at 0016BD48 to 0016BDF4
 * Expected values from the EU disassembly. On -m64 the texts go through tools/ptr32.py --native, as tools/link64.sh does it, and run
 * on a stack below 4 GiB. */
#include <math.h>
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
#define F(o, off) (*(float *)(uintptr_t)((o) + (off)))
#define U(o, off) (*(uint32_t *)(uintptr_t)((o) + (off)))
#define H(o, off) (*(uint16_t *)(uintptr_t)((o) + (off)))
#define B(o, off) (*(uint8_t *)(uintptr_t)((o) + (off)))
static uint32_t mem(void) { return w(lowalloc(0x2000)); }
static uint32_t word(uint32_t x) { uint32_t m = mem(); U(m, 0) = x; return m; }
#define N(a) (sizeof(a) / sizeof *(a))
#define NEVER(name) int name(void) { CHECK(0); return 0; }
#define QUIET(name) int name(void) { poison(); return 0; }

/* ---- the marker of Link's place on the map. x = pane x - 15, y = pane y + 16 (the scale is 0 here) */
void func_00454CB8(uint32_t self);
float DAT_00454ff8 = 1.90625f, DAT_00454ffc = -15, DAT_00455000 = 16, DAT_00455004 = -107, DAT_00455008 = 0.5f, DAT_0045500c = 0;
uint32_t DAT_00455010 = 0x429A0000;
float DAT_00455014 = -83, DAT_00455018 = 53, DAT_0045501c = -52, DAT_00455020 = 84, DAT_00455028 = 360, DAT_00455024 = 8.38190317e-08f;
static int nin, nout, natan;
int func_002313DC(uint32_t arrow) { (void)arrow; nin++; return 0; }
int func_00231524(uint32_t arrow) { (void)arrow; nout++; return 0; }
int func_004905E0(float t) { natan++; CHECK((t >= 0 && t <= 1) || t != t); return t != t ? 0 : (int)(t * 0x20000000); }     /* the table of angles: 0..45 degrees */
static uint32_t marker(float x, float y, uint32_t *pic, uint32_t *arrow) {
    uint32_t self = mem(), pane = mem(), p = mem(), *q = arrow; *pic = mem(); q[0] = mem(); q[1] = mem();
    U(self, 0x90) = pane; F(pane, 0x1C) = x + 15; F(pane, 0x20) = y - 16; U(self, 0x1C) = word(p); U(p, 0x10) = *pic;
    U(self, 0xD0) = q[0]; U(self, 0xD4) = q[1]; U(self, 0xC8) = 0x5555; nin = nout = natan = 0; poison();
    func_00454CB8(self); return self;
}
static void map(void) {
    uint32_t pic, arrow[2];
    static const struct { float x, y, px, py; } in[] = {                       /* the picture: rounded away from 0 */
        {10.25f, 20.25f, 10, 20}, {10.5f, 20.75f, 11, 21}, {-10.25f, -20.25f, -10, -20}, {-10.5f, -20.75f, -11, -21},
        {-0.25f, 0.25f, 0, 0}, {-0.5f, -0.5f, -1, -1}, {0, 0, 0, 0}, {-60, 30, -60, 30}, {-76.25f, 1, -76, 1}, {76.75f, -1, 77, -1}};
    for (unsigned i = 0; i < N(in); i++) {
        uint32_t s = marker(in[i].x, in[i].y, &pic, arrow);
        CASE(i, nin == 1 && nout == 0 && B(s, 0xCC) == 0 && F(s, 0x80) == in[i].x && F(s, 0x84) == in[i].y && natan == 0);
        CASE(i, F(pic, 0x1C) == in[i].px); CASE(i, F(pic, 0x20) == in[i].py); CASE(i, F(pic, 0x24) == 0 && B(pic, 0x44) == 0x10);
    }
    /* a place times the scale, then times 1.90625 (EU 00454CD4..00454CE4): the last digit decides which way it is rounded */
    static const struct { float at, px, py; } far_[] = {{-11.5409832f, -31, 33}, {-18.5355167f, -42, 43}, {29.7267742f, 27, -26}, {-3.84699368f, -21, 22}};
    for (unsigned i = 0; i < N(far_); i++) {
        uint32_t self = mem(), pane = mem(), p = mem(); pic = mem(); U(self, 0x90) = pane; U(self, 0x1C) = word(p); U(p, 0x10) = pic; U(self, 0xD0) = mem(); U(self, 0xD4) = mem();
        F(self, 0xBC) = F(self, 0xC4) = far_[i].at; F(pane, 0x34) = 0.75f; nin = nout = 0; poison();
        func_00454CB8(self); CASE(i, nin == 1 && nout == 0); CASE(i, F(pic, 0x1C) == far_[i].px); CASE(i, F(pic, 0x20) == far_[i].py);
    }
    static const struct { float x, y, mx, my; uint32_t angle; } out[] = {      /* outside: the marker at the edge, the arrow */
        {-107, 96, -83, 84, 0x30000000}, {-95, 108, -83, 84, 0x10000000}, {77, 96, 53, 84, 0xD0000000}, {65, 108, 53, 84, 0xF0000000},
        {-107, -64, -83, -52, 0x50000000}, {-95, -76, -83, -52, 0x70000000}, {77, -64, 53, -52, 0xB0000000}, {65, -76, 53, -52, 0x90000000},
        {-107, 10, -83, 10, 0x40000000}, {77, 10, 53, 10, 0xC0000000}, {10, 108, 10, 84, 0}, {10, -76, 10, -52, 0x80000000},
        {-107, 108, -83, 84, 0x20000000}, {77, 108, 53, 84, 0xE0000000}, {-107, -76, -83, -52, 0x60000000}, {77, -76, 53, -52, 0xA0000000}};
    for (unsigned i = 0; i < N(out); i++) {
        uint32_t s = marker(out[i].x, out[i].y, &pic, arrow); float deg = (float)out[i].angle * DAT_00455024 - (out[i].angle >> 31 ? 360 : 0);
        CASE(i, nin == 0 && nout == 1 && B(s, 0xCC) == 1 && F(s, 0x80) == out[i].mx && F(s, 0x84) == out[i].my);
        CASE(i, U(s, 0xC8) == out[i].angle);
        for (int k = 0; k < 2; k++) CASE(i, F(arrow[k], 0x30) == deg && F(arrow[k], 0x28) == 0 && F(arrow[k], 0x2C) == 0 && B(arrow[k], 0x44) == 0x10);
        CASE(i, F(pic, 0x1C) == out[i].mx && F(pic, 0x20) == out[i].my);
    }
    static const float edge[][2] = {{-20.25f, -20}, {-20.75f, -21}, {20.25f, 20}, {20.75f, 21}};      /* the other coordinate */
    for (unsigned i = 0; i < N(edge); i++) {
        uint32_t s = marker(edge[i][0], 108, &pic, arrow); CASE(i, nout == 1 && F(s, 0x80) == edge[i][1] && F(pic, 0x1C) == edge[i][1]);
        s = marker(-107, edge[i][0], &pic, arrow); CASE(i, nout == 1 && F(s, 0x84) == edge[i][1] && F(pic, 0x20) == edge[i][1]);
    }
    /* no number: vmovlo and vmovgt leave it, vcvt makes it 0; bhi (EU 00454F00) is taken */
    uint32_t s = marker(NAN, -76, &pic, arrow); CHECK(nout == 1 && F(s, 0x80) == 0 && F(s, 0x84) == -52 && U(s, 0xC8) == 0xC0000000);
    s = marker(77, NAN, &pic, arrow); CHECK(nout == 1 && F(s, 0x80) == 53 && F(s, 0x84) == 0 && U(s, 0xC8) == 0xC0000000);
}

/* ---- an icon on the map of a dungeon: at + position * scale, y downwards */
uint32_t func_00469774(uint32_t self);
float DAT_004697fc = 0, DAT_00469800 = 0.5f;
static void icon(void) {
    static const float t[][2] = {{3.25f, 3}, {3.5f, 4}, {0, 0}, {-0.25f, 0}, {-3.25f, -3}, {-3.5f, -4}, {-40, -40}};
    for (unsigned i = 0; i < N(t); i++) for (unsigned k = 0; k < N(t); k++) {
        uint32_t self = mem(), p = mem(), pic = mem(); U(self, 0x1C) = word(p); U(p, 0x10) = pic;
        F(self, 0x8C) = 2; F(self, 0x90) = 4; F(self, 0x9C) = 0.5f; F(self, 0x94) = t[i][0] - 1; F(self, 0x98) = t[k][0] + 2; poison();
        func_00469774(self);
        CASE(i, F(pic, 0x1C) == t[i][1]); CASE(k, F(pic, 0x20) == t[k][1]); CASE(i, F(pic, 0x24) == 0 && F(self, 0xA8) == 2 && F(self, 0xAC) == 4);
        F(pic, 0x1C) = 99; func_00469774(self); CASE(i, F(pic, 0x1C) == 99);                             /* nothing moved: nothing done */
    }
    uint32_t self = mem(), p = mem(), pic = mem(); U(self, 0x1C) = word(p); U(p, 0x10) = pic;            /* vcvt: no number is 0, too much the most */
    F(self, 0x8C) = 2; F(self, 0x90) = 4; F(self, 0x94) = NAN; F(self, 0x98) = 2147483648.0f; poison();
    func_00469774(self); CHECK(F(pic, 0x1C) == 0 && F(pic, 0x20) == 2147483648.0f);
}

/* ---- the large map is dragged: a move longer than the root of the room that is left is cut to it */
void func_00448A94(uint32_t self);
uint32_t DAT_00448c60; float DAT_00448c64 = 0, DAT_00448c68 = 164, DAT_00448c6c = -164, DAT_00448c70 = 1, DAT_00448c74 = -1, DAT_00448c78 = 16, DAT_00448c7c = 16;
NEVER(func_00522958)
static void drag(void) {
    static const struct { float at, move, want; } t[] = {
        {0, 3, 3}, {0, -3, -3}, {160, 3, 2}, {-160, -3, -2}, {160, 1, 1}, {-160, -1, -1}, {160, -3, -3}, {-160, 3, 3}, {155, 5, 3}, {-155, -5, -3},
        {160, 2, 2}, {-160, -2, -2}, {0, 0, 0}};
    for (unsigned i = 0; i < N(t); i++) for (unsigned k = 0; k < N(t); k++) {
        if (t[i].move == 0 && t[k].move == 0) continue;
        uint32_t self = mem(), ctl = mem(), pen = mem(); DAT_00448c60 = word(pen); U(self, 0x14) = ctl; H(ctl, 0x16) = 8; U(ctl, 8) = 3;
        F(self, 0x248) = t[i].at; F(self, 0x24C) = t[k].at; F(self, 0x26C) = 100; F(self, 0x270) = 50;
        F(pen, 0x10) = 100 + t[i].move; F(pen, 0x14) = 50 + t[k].move; poison();
        func_00448A94(self);
        CASE(i, F(self, 0x264) == t[i].want); CASE(k, F(self, 0x268) == t[k].want); CASE(i, B(self, 0x27C) == 1);
    }
}

/* ---- an area that moves the camera away from Link, only while he is inside */
uint32_t func_00393648(uint32_t self);
uint32_t func_00393644(uint32_t self);                                         /* a nop before it: this is the one in the class's table (006E7288, +0x1C) */
uint32_t DAT_003937f8, DAT_00393804; float DAT_003937fc = 0, DAT_00393800 = 1, DAT_00393808 = 0.01f, DAT_0039380c = 0.0111111114f, DAT_00393810 = 1.07374182e+09f;
static int naway; static float away;
int func_004ED600(uint32_t cam, float f) { CHECK(cam == 0x4321); naway++; away = f; return 0; }
int func_00588BF0(uint32_t self, int what) { CHECK(self && what == 1); poison(); return 0; }
int func_00556E64(uint32_t link) { (void)link; poison(); return 0; }
NEVER(func_004ED534) NEVER(func_004ED5E4)
static void area(void) {
    static const struct { float x, y, z; int in; } t[] = {
        {15, 25, 35, 1}, {10, 20, 30, 1}, {20, 28, 40, 1}, {20, 25, 35, 1}, {15, 25, 40, 1},
        {9, 25, 35, 0}, {21, 25, 35, 0}, {15, 19, 35, 0}, {15, 29, 35, 0}, {15, 25, 29, 0}, {15, 25, 41, 0}, {900, 25, 35, 0}, {15, 25, 900, 0}};
    for (unsigned e = 0; e < 2; e++) for (unsigned i = 0; i < N(t); i++) {
        uint32_t self = mem(), box = mem(), link = mem(), pos = mem(); DAT_003937f8 = word(link); DAT_00393804 = word(0x4321);
        U(link, 0x1C) = pos; F(pos, 0) = t[i].x; F(pos, 4) = t[i].y; F(pos, 8) = t[i].z; U(self, 0x40C) = box; F(self, 0x48) = 3.5f;
        F(box, 0x34) = 10; F(box, 0x38) = 20; F(box, 0x3C) = 30; F(box, 0x40) = 20; F(box, 0x44) = 28; F(box, 0x48) = 40; naway = 0; away = 0; poison();
        if (e) func_00393644(self); else func_00393648(self);
        CASE(e * 100 + i, naway == t[i].in && (!t[i].in || away == 3.5f));
    }
}

/* ---- the ghosts */
void func_001AD140(uint32_t self);
float DAT_001ad528 = 5.96046448e-08f, DAT_001ad530 = 0.4f, DAT_001ad534 = 1.5f, DAT_001ad538 = 0;
uint32_t DAT_001ad52c, DAT_001ad53c, DAT_001ad540, DAT_001ad544, DAT_001ad548, DAT_001ad54c, DAT_001ad550, DAT_001ad554;
static uint32_t kind_, turned[3]; static int nturn, nstate;
int func_004F70A8(uint32_t self) { (void)self; poison(); return 1; }
int func_004F8998(uint32_t self, int a, uint32_t b) { CHECK(self && a == 0 && b == 0); poison(); return 0; }
uint32_t func_00588BE4(uint32_t self) { (void)self; poison(); return kind_; }
int func_0051D27C(uint32_t angle, uint32_t to, uint32_t step) { turned[0] = angle; turned[1] = to; turned[2] = step; nturn++; return 0; }
static void state(uint32_t self) { (void)self; nstate++; poison(); }
QUIET(func_004F48F0) QUIET(func_004F5588) QUIET(func_004F5BD8) NEVER(func_00352210) NEVER(func_0051D37C) NEVER(func_00521184) NEVER(func_0058E2B8) NEVER(func_0065AC0C)
static void ghosts(void) {
    static const struct { uint32_t kind; float vx, vz; uint32_t to; } t[] = {
        {0x23B, 0.5f, 0, 0x30000000}, {0x23B, 3, -1, 0x30000000}, {0x23B, -0.5f, 0, 0xD0000000}, {0x23B, -3, 1, 0xD0000000}, {0x23B, 0, 1, 1}, {0x23B, 0, 0, 1},
        {0x23A, 2, 0, 0x40000000}, {0x23A, -2, 0, 0xC0000000}};                 /* this one turns the way it flies (was right) */
    DAT_001ad53c = word(0x23A); DAT_001ad548 = word(0x23C); DAT_001ad54c = word(0x23D); DAT_001ad540 = word(0x77); DAT_001ad544 = word(0x30000000);
    for (unsigned i = 0; i < N(t); i++) {
        uint32_t self = mem(), tab = mem(); U(self, 0x230 * 4) = 1; U(self, 0x236 * 4) = tab; U(tab, 8) = w(state); U(self, 0x234 * 4) = mem();
        kind_ = t[i].kind; F(self, 0x3DC) = t[i].vx; F(self, 0x3E4) = t[i].vz; nturn = nstate = 0; poison();
        func_001AD140(self); CASE(i, nstate == 1);
        CASE(i, t[i].to == 1 ? nturn == 0 : nturn == 1 && turned[0] == self + 0x3E8 && turned[1] == t[i].to && turned[2] == 0x77);
    }
}

/* ---- has an animation ended? speed < 0: at frame <= 0, else at the last frame */
static const struct { float speed, frame; int paused, ended; } T[] = {
    {1, 5, 0, 0}, {1, 10, 0, 1}, {1, 0, 0, 0}, {0, 10, 0, 1}, {0, 0, 0, 0}, {1, 10, 1, 0},
    {-1, 10, 0, 0}, {-1, 5, 0, 0}, {-1, 0.5f, 0, 0}, {-1, 0, 0, 1}, {-1, -0.5f, 0, 1}, {-1, 0, 1, 0}, {-1, NAN, 0, 0}, {1, NAN, 0, 0}};      /* bhi, bne */
static uint32_t anim(unsigned i, uint32_t action) {
    uint32_t c = mem(); U(c, 0) = action; F(c, 8) = T[i].frame; F(c, 0x10) = T[i].speed; F(c, 0x14) = 10; B(c, 0x1C) = (uint8_t)T[i].paused; return c;
}

void func_00266858(uint32_t self);
float fRam00266c6c = 1, DAT_00266c68 = 0; uint32_t iRam00266c78, pfRam00266c74, puRam00266c70, DAT_00266c8c; char s_MaskPartsBreak_00266c7c[] = "MaskPartsBreak";
static uint32_t shell_; static int nshow, shown, nlight;
int func_004CF478(uint32_t model, int on) { if (model == shell_) { nshow++; shown = on; } poison(); return 0; }
int func_0036C2B8(uint32_t light, uint32_t x) { CHECK(light && x == 0x6666); nlight++; return 0; }
float func_004F898C(void) { return 0; }
int func_004F8964(uint32_t v, int a, float f) { (void)v; (void)a; (void)f; poison(); return 0; }
NEVER(func_00100118) NEVER(func_00110848) NEVER(func_00267250) NEVER(func_00269288) NEVER(func_0036B758) NEVER(func_0036BE78)
float func_0049216C(float *a, uint32_t *b, float *c) { (void)a; (void)b; (void)c; CHECK(0); return 0; }
NEVER(func_004A1B9C) NEVER(func_004A2D1C) NEVER(func_0053A4CC) NEVER(func_00564A78) NEVER(func_00660718)
static uint32_t model(uint32_t c) { uint32_t m = mem(), a = mem(); U(m, 0x18) = mem(); U(m, 0x1C) = a; U(m, 0x20) = a; U(a, 0x14) = c; return m; }
static void rock(void) {
    DAT_00266c8c = word(0x6666);
    for (unsigned i = 0; i < N(T); i++) {
        uint32_t self = mem(), c; U(self, 0x8EC) = model(mem()); U(self, 0x8F0) = model(anim(i, 0)); U(self, 0xAD4) = 1; U(self, 0xAD8) = 2; poison();
        func_00266858(self); CASE(i, U(self, 0xAD4) == (T[i].ended ? 2 : 1));    /* counts from the end of the first animation */
        U(self, 0x8F0) = model(anim(1, 0)); U(self, 0xAD4) = 2; c = anim(i, 0); U(self, 0x8F4) = model(c); shell_ = U(U(self, 0x8F4), 0x18);
        B(self, 0xAED) = 1; U(self, 0xAE0) = 1; U(self, 0xAE4) = 4; F(self, 0xAE8) = 0.25f; nshow = nlight = 0; poison();
        func_00266858(self);                                                     /* the shell goes with the end of the second one */
        CASE(i, nshow == 1 && nlight == 1 && shown == !T[i].ended && U(self, 0xAE0) == (T[i].ended ? 2 : 1));
        CASE(i, F(c, 0x10) == (T[i].ended ? T[i].speed : 1));
    }
}

int func_002EA8F8(uint32_t self);
void func_002F1B2C(uint32_t self);
uint32_t DAT_002eac98, DAT_002eaca0, DAT_002eacb8, DAT_002eacc0, DAT_002eacc8 = 0x38E38E3, DAT_002eaccc, DAT_002eacd0, DAT_002eae60 = 0xAAAAAAA, DAT_002eae64;
float DAT_002eac9c, DAT_002eaca4 = -1, DAT_002eaca8 = 5.96046448e-08f, DAT_002eacac = 2, DAT_002eacb0 = 1, DAT_002eacb4 = 0, DAT_002eacbc = 0.25f, DAT_002eacc4 = -0.75f,
    DAT_002eacd4 = 0.175f, DAT_002eacd8 = -0.04375f, DAT_002eacdc = 0.125f;
uint32_t DAT_002f1eb4, DAT_002f1eb8, DAT_002f1ec0, DAT_002f1ec4, DAT_002f1ec8, DAT_002f1ed8, DAT_002f1ef8, DAT_002f1efc, DAT_002f1f00, DAT_002f1f20, DAT_002f1f24, DAT_002f2134, _DAT_002f2144;
float DAT_002f1ebc = 1, DAT_002f1ecc = 0.175f, DAT_002f1ed0 = -1, DAT_002f1ed4 = 5.96046448e-08f, DAT_002f1edc = 0, DAT_002f1ee0 = 2, DAT_002f1ee4 = -0.04375f, DAT_002f1ee8 = 14,
    DAT_002f1eec = 0.01f, DAT_002f1ef0 = 0.25f, DAT_002f1ef4, DAT_002f2138 = 0.1f, DAT_002f213c = 2.5f, DAT_002f2140 = 3.5f;
uint8_t DAT_002f2144; char s_SE_MediumGanonFlat_ATTACK_002f1f04[] = "", s__SE_MediumGanonFLAT_GARD_FX_002f2147[] = " ";
static uint32_t player; static int nplay, asked;
uint32_t func_002C11E8(uint32_t out, int action, int a, int b) { (void)out; CHECK(a == 0 && b == 0); asked = action; poison(); return 0x8888; }
int func_0016898C(uint32_t p, uint32_t what) { CHECK(p == player && what == 0x8888); nplay++; poison(); return 0; }
int func_00260C78(float a, float b, float c, float d) { (void)a; (void)b; (void)c; (void)d; poison(); return 0; }
int func_0068C794(uint32_t v, float a, float b, float c, float d) { (void)v; (void)a; (void)b; (void)c; (void)d; return 0; }
uint32_t func_00520FC0(void) { poison(); return player; }                       /* Link's position: not used here */
QUIET(func_0052FD14) QUIET(func_002F3468) QUIET(func_0068C690)
NEVER(func_00111A64) NEVER(func_00556EAC) NEVER(func_006640EC) NEVER(func_0014DBF4) NEVER(func_00150CD0) NEVER(func_00292084) NEVER(func_002E8870) NEVER(func_0052FBA0) NEVER(func_00687EA0)
static uint32_t vec[3]; static float unit = 1; static int plain = 1;             /* what the vector functions are given and answer */
int func_00115C70(float *out, float *a, float *b) { (void)a; (void)b; memcpy(out, vec, sizeof vec); poison(); return 0; }
float func_00115DC8(float *v) { (void)v; CHECK(plain == 0); return unit; }
static void wall(void) {
    DAT_002eac98 = DAT_002f1eb4 = word(0); DAT_002eaca0 = word(mem()); DAT_002eacb8 = DAT_002f1ec8 = word(0); DAT_002eacc0 = DAT_002f1ed8 = mem(); DAT_002eaccc = word(0);
    for (unsigned i = 0; i < N(T); i++) {
        uint32_t self = mem(); player = mem(); U(self, 0xDB4) = player; U(player, 0x14) = anim(i, 3); U(self, 0xE28) = 0x80000000; U(self, 0xB10) = 5; nplay = 0; poison();
        CASE(i, func_002EA8F8(self) == 0 && U(self, 0xB0C) == 1); CASE(i, nplay == T[i].ended && (!nplay || asked == 0));    /* back to waiting */
        self = mem(); player = mem(); U(self, 0xDB4) = player; U(player, 0x14) = anim(i, 6); U(self, 0xB10) = 5; nplay = 0; poison();
        func_002F1B2C(self);
        CASE(i, U(self, 0xB0C) == 1); CASE(i, nplay == T[i].ended && (!nplay || asked == 0));
    }
}

/* ---- the colour of an effect: a light of kind 9 takes the slope of its direction in the view only if bit 22 of the emitter's flags is set */
void func_0016BCBC(uint32_t self, uint32_t colour, uint32_t at, uint32_t set);
float DAT_0016bfe0 = 0.5f, DAT_0016bfe4 = 1, DAT_0016bfe8 = 0, DAT_0016bff0 = -1, DAT_0016bff4 = 2, DAT_0016bff8 = 1.5f, DAT_0016bffc = 0.3f, DAT_0016c000 = 0.00392156886f;
uint32_t DAT_0016bfec;
static uint32_t view; static int nview;
uint32_t func_0051E6AC(uint32_t cam) { CHECK(cam == 0x9999); nview++; poison(); return view; }
uint32_t func_00522E00(uint32_t self) { CHECK(self); poison(); return 3; }
static void light(void) {
    static const struct { uint32_t at0, at12; float want; } t[] = {{0, 0, 0.75f}, {0x400000, 0, 0.75f}, {0, 0x400000, 0.25f}, {0x400000, 0x400000, 0.25f}};
    DAT_0016bfec = word(0x9999); view = mem(); F(view, 8) = 0.5f; F(view, 0x18) = 0.25f; F(view, 0x28) = -1;
    for (unsigned i = 0; i < N(t); i++) {
        uint32_t self = mem(), l = mem(), d = mem(), set = mem(), a = mem(), list = mem(), e = mem(), data = mem(), c = mem();
        U(self, 0x284 + 3 * 0x38) = l; U(l, 0) = 1; U(l, 8) = word(d); B(d, 0x28) = 9; F(d, 0x40) = -1; F(d, 0x44) = 2; F(d, 0x48) = 0.5f;       /* -0.5 + 0.5 - 0.5 = -0.5 */
        F(self, 0xF88) = 0.5f; F(self, 0xF7C) = 1; B(d, 0x34) = 255; B(d, 0x35) = 255; B(d, 0x36) = 255;
        U(set, 0) = a; U(a, 0xC) = list; U(set, 0x190) = 1; U(set, 0x194) = 2; U(list, 4) = e; U(e, 0x18) = data;
        U(data, 2 * 0x3C) = t[i].at0; U(data, 2 * 0x3C + 0xC) = t[i].at12; F(c, 0) = 1; F(c, 4) = 2; F(c, 8) = 4; nview = 0; poison();
        func_0016BCBC(self, c, mem(), set);
        CASE(i, nview == (t[i].at12 != 0)); CASE(i, fabsf(F(c, 0) - t[i].want) < 1e-6f && fabsf(F(c, 4) - 2 * t[i].want) < 1e-6f && fabsf(F(c, 8) - 4 * t[i].want) < 1e-6f);
    }
}

/* ---- the parts of a time (milliseconds since 1/1/2000, a Saturday) */
void func_00564398(uint32_t *out, uint32_t *ms);
uint32_t DAT_005644ec = 0x7CFC8400, DAT_005644f0 = 0x395F, DAT_005644f4 = 86400000, DAT_005644f8 = 0xFFF4DBF9, DAT_005644fc = 0x92492493, DAT_00564500 = 0x4A90BE59,
    DAT_00564504 = 0x45E7B273, DAT_00564508 = 0x88888889, DAT_0056450c = 0x10624DD3;
static int days;
int func_003D33C4(int *year, int *month, int *day, int n) { days = n; *year = 2013; *month = 11; *day = 22; poison(); return 0; }
static void times(void) {
    static const struct { int64_t ms; int days, wday, h, m, s, x; } t[] = {
        {0, 0, 6, 0, 0, 0, 0}, {1, 0, 6, 0, 0, 0, 1}, {86399999, 0, 6, 23, 59, 59, 999}, {86400000, 1, 0, 0, 0, 0, 0},
        {438440709042ll, 5074, 5, 13, 5, 9, 42}, {-1, -1, 5, 23, 59, 59, 999}, {-86400000, -1, 5, 0, 0, 0, 0}, {3155760000000ll, 36525, 5, 0, 0, 0, 0}};
    for (unsigned i = 0; i < N(t); i++) {
        uint32_t *out = lowalloc(16), *in = lowalloc(16); in[0] = (uint32_t)t[i].ms; in[1] = (uint32_t)((uint64_t)t[i].ms >> 32); poison();
        func_00564398(out, in);
        CASE(i, days == t[i].days && out[0] == 2013 && (out[1] & 0xFFFF) == (22 << 8 | 11) && (out[1] >> 16 & 0xFF) == (uint32_t)t[i].wday);
        CASE(i, (int)(out[1] >> 24) == t[i].h); CASE(i, (int)(out[2] & 0xFF) == t[i].m); CASE(i, (int)(out[2] >> 8 & 0xFF) == t[i].s); CASE(i, (int)(out[2] >> 16) == t[i].x);
    }
}

static void *all(void *arg) {
    static const struct { const char *name; void (*run)(void); } P[] = {{"map", map}, {"icon", icon}, {"drag", drag}, {"area", area}, {"ghosts", ghosts}, {"rock", rock},
        {"wall", wall}, {"times", times}, {"light", light}};
    for (unsigned i = 0; i < N(P); i++) { int k = fails; if (P[i].run == light) plain = 0; P[i].run(); printf("  %s: %d failures\n", P[i].name, fails - k); fflush(stdout); }
    return arg;
}

int main(void) {
#if defined(__x86_64__)                                                       /* game code keeps stack addresses in words */
    pthread_attr_t low; pthread_t t;
    pthread_attr_init(&low);
    if (pthread_attr_setstack(&low, lowalloc(0x100000), 0x100000) || pthread_create(&t, &low, all, NULL)) return 2;
    pthread_join(t, NULL);
#else
    all(NULL);
#endif
    printf("sign_tests_test: %s (%d failures)\n", fails ? "FAILED" : "ok", fails);
    return fails != 0;
}
