/* Checks for native/compilefix/lost_values.c, func_002500F4.c and func_00408C50.c (BOOT_LOG 241): converted texts that
 * lost a value the ARM keeps in a VFP register and went on with another one.
 *   The result of powf: the volume of a sound at a distance (00409940), the solid disc of an ice floe (0028787C) and
 *   the body of a rising sand pillar (002500F4) were made from powf's first argument.
 *   The height difference: an attacking bee (004CB050 an enemy, 004CB360 and 004CB7E4 Link) flew level.
 *   00408C50, the default caller of 00409940, had lost an argument.
 * Expected values from the EU disassembly (00409920, 00408C30, 002878A4, 002500F4, 004CB028, 004CB338,
 * 004CB7BC). */
#include <math.h>
#include <pthread.h>
#include <stdint.h>
#include <stdio.h>
#include "lowmem.h"

int func_00409940(uint32_t manager, uint32_t listener, uint32_t param, float *volume, int *priority, float distance);
void func_00408E40(char *cb, char *self, char *a, uint32_t b, uint32_t out);
void func_00408C50(int cb, int manager, float *a, uint32_t sound, uint32_t flags, float *out);
void func_0028787C(uint32_t self);
void func_002500F4(int self);
void func_004CB050(uint32_t self);
void func_004CB360(uint32_t self);
void func_004CB7E4(uint32_t self);

static int fails;
#define CHECK(c) do { if (!(c)) { printf("FAIL %s:%d %s\n", __FILE__, __LINE__, #c); fails++; } } while (0)
#define NEAR(got, want) do { float g_ = (got), w_ = (want); \
    if (!(fabsf(g_ - w_) <= 2e-6f * (1.0f + fabsf(w_)) || (isnan(g_) && isnan(w_)))) { \
    printf("FAIL %s:%d %s = %.7g, not %.7g\n", __FILE__, __LINE__, #got, g_, w_); fails++; } } while (0)
static uint32_t w(const void *p) { return (uint32_t)(uintptr_t)p; }
#define F(o, off) (*(float *)(uintptr_t)((o) + (off)))
#define U(o, off) (*(uint32_t *)(uintptr_t)((o) + (off)))
#define B(o, off) (*(uint8_t *)(uintptr_t)((o) + (off)))
static uint32_t mem(void) { return w(lowalloc(0x1000)); }
static void vec(uint32_t o, unsigned off, float x, float y, float z) { F(o, off) = x; F(o, off + 4) = y; F(o, off + 8) = z; }

/* ---- the game's functions around them */
static uint32_t self, shape;
uint32_t data_00709D28[1] = {0x1234};                                         /* the collision manager */
static int nshape, nremove, nbody, npush, nbase;
static float seen[2];                                                         /* the shape's radius and x when it was updated */
float func_00590EC8(float x, float y) { return powf(x, y); }
int func_004356B4(uint32_t p) {
    if (p == shape) { nshape++; seen[0] = F(p, 0x58); seen[1] = F(p, 4); }
    return 0;
}
int func_004A8304(uint32_t mgr, uint32_t body) { CHECK(mgr == 0x1234 && body == 0xB0D1); nremove++; return 0; }
int func_004ED9C8(uint32_t body) { CHECK(body == 0xB0D1); nbody++; return 0; }

/* ---- 00409940: volume and priority of a sound at a distance; 00408C50: the nearest listener's, by the default calculator */
uint32_t DAT_00408e1c = 0;
int func_004098FC(void) { CHECK(0); return 0; }                               /* pan, filter: not asked for here */
int func_00409A00(void) { CHECK(0); return 0; }
int func_00409A64(void) { CHECK(0); return 0; }
static void sound(void) {
    uint32_t mgr = mem(), lis = mem(), par = mem(), cb = mem(), out = mem();
    static const struct { int curve; float ratio, distance, volume; int priority; } t[] = {
        {1, 0.5f, 0, 1, 0}, {1, 0.5f, 10, 1, 0},                              /* up to the full-volume distance */
        {1, 0.5f, 12.5f, 0.70710678f, -9}, {1, 0.5f, 15, 0.5f, -16}, {1, 0.5f, 20, 0.25f, -24}, {1, 0.5f, 30, 0.0625f, -30},
        {1, 0.8f, 15, 0.8f, -6}, {1, 0.8f, 20, 0.64f, -11},                   /* ratio ^ units */
        {2, 0.5f, 10, 1, 0}, {2, 0.8f, 12.5f, 0.9f, -3}, {2, 0.8f, 20, 0.6f, -12}, {2, 0.5f, 20, 0, -32}, {2, 0.8f, 45, 0, -32},
        {0, 0.5f, 30, 1, 0}, {1, NAN, 30, NAN, 0}};                           /* 1 - units * (1 - ratio); vcvt: NaN is 0 */
    U(mgr, 0x1C) = 32; F(lis, 0x4C) = 10; F(lis, 0x50) = 5;
    /* one listener in the manager's list (nodes at +0x64) at (1, 2, 3); the sound is at (1, 2, 3 + distance) */
    U(mgr, 0xC) = 1; U(mgr, 0x10) = lis + 0x64; U(lis, 0x64) = mgr + 0x10; vec(lis, 0x30, 1, 2, 3);
    uint32_t *vt = lowalloc(0x40); vt[4] = w((const void *)(uintptr_t)func_00408C50); U(cb, 0) = w(vt);
    for (unsigned i = 0; i < sizeof t / sizeof *t; i++) {
        float volume = -1; int priority = 99;
        B(par, 0x28) = (uint8_t)t[i].curve; F(par, 0x24) = t[i].ratio;
        func_00409940(mgr, lis, par, &volume, &priority, t[i].distance);
        if (isnan(t[i].volume)) { CHECK(isnan(volume) && priority == 0); continue; }
        NEAR(volume, t[i].volume);
        CHECK(priority == t[i].priority);
        vec(par, 0, 1, 2, 3 + t[i].distance); U(par, 0x18) = 3; F(out, 0) = 77; U(out, 0x20) = 99;
        func_00408E40((char *)(uintptr_t)cb, (char *)(uintptr_t)mgr, (char *)(uintptr_t)par, 0x1000200, out);
        NEAR(F(out, 0), t[i].volume);
        CHECK((int)U(out, 0x20) == t[i].priority);
    }
}

/* ---- 0028787C: the ice floe's frame. 0028765C scales the picture by the same (left / total) ^ 0.7 */
int func_0028765C(uint32_t p) { CHECK(p == self); nbase++; return 0; }
int func_0014E2A0(uint32_t p, uint32_t s, uint32_t q, uint32_t flags, uint32_t a, uint32_t b) {
    CHECK(p == self && s == shape && q == self + 0x430 && flags == 0x1100 && a == 0 && b == 0); npush++; return 0; }
static void floe_frame(float left, int fast, int solid, int melt) {
    F(self, 0x41C) = left; B(self, 0x415) = (uint8_t)fast; B(self, 0x424) = (uint8_t)solid; B(self, 0x425) = (uint8_t)melt;
    B(self, 0x2D7) = 0; F(shape, 0x58) = -1;
    nbase = nshape = nremove = nbody = npush = 0;
    func_0028787C(self);
    CHECK(nbase == 1 && nshape == 1 && npush == 1);
    CHECK(F(shape, 4) == 1 && F(shape, 8) == 2 && F(shape, 0xC) == 3);
    CHECK(seen[0] == F(shape, 0x58) && seen[1] == 1);                         /* stored before the shape is updated */
    seen[1] = 0; F(shape, 4) = 9;
}
static void floe(void) {
    self = mem(); shape = mem();
    F(self, 0x418) = 3; U(self, 0x420) = 100; U(self, 0x428) = 0xB0D1; U(self, 0x42C) = shape; vec(self, 0x3D0, 1, 2, 3);
    floe_frame(51, 0, 1, 0);                                                  /* 50 of 100 frames left */
    NEAR(F(shape, 0x58), 3 * 0.61557221f); CHECK(F(self, 0x41C) == 50 && nremove == 0 && nbody == 1 && B(self, 0x424) == 1);
    floe_frame(26, 0, 1, 0);
    NEAR(F(shape, 0x58), 3 * 0.37892914f);
    floe_frame(20, 1, 1, 0);                                                  /* hit by fire: ten frames at a time */
    NEAR(F(shape, 0x58), 3 * 0.19952623f); CHECK(F(self, 0x41C) == 10);
    floe_frame(101, 0, 1, 0);
    CHECK(F(shape, 0x58) == 3);                                               /* >= 1: the full size */
    floe_frame(141, 0, 0, 0);
    CHECK(F(shape, 0x58) == 3 && nbody == 0 && nremove == 0 && B(self, 0x2D7) == 0);
    floe_frame(1, 0, 1, 0);                                                   /* gone: hidden, no longer solid */
    CHECK(F(shape, 0x58) == 0 && F(self, 0x41C) == 0 && nremove == 1 && nbody == 0 && B(self, 0x424) == 0 && B(self, 0x2D7) == 1);
    floe_frame(5, 1, 0, 0);
    CHECK(F(shape, 0x58) == 0 && F(self, 0x41C) == 0 && nremove == 0 && nbody == 0 && B(self, 0x2D7) == 1);
    U(self, 0x420) = 0;                                                       /* 0 / 0 counts as the full size, by its bits */
    floe_frame(1, 0, 0, 0);
    CHECK(F(shape, 0x58) == 3);
    U(self, 0x420) = 100;
    floe_frame(51, 0, 1, 1);                                                  /* +0x425: takes the solid part away now */
    CHECK(nremove == 1 && nbody == 1 && B(self, 0x424) == 0 && B(self, 0x425) == 0 && B(self, 0x2D7) == 0);
}

/* ---- 002500F4: the sand pillar's frame. The literal pool, as in the EU code */
#define WORD(name, bits) uint32_t name = bits
WORD(DAT_002504f8, 0); WORD(DAT_00250504, 0x3F000000); WORD(DAT_00250508, 0x3F800000); WORD(DAT_00250520, 0x3DCCCCCD);
WORD(DAT_00250524, 0x3F666666); WORD(DAT_00250528, 0x3D4CCCCD); WORD(DAT_0025052c, 0x3F8E38E4);
WORD(DAT_00250530, 0x40000000); WORD(DAT_00250534, 0x3F733333); WORD(DAT_00250500, 0x6F5988); WORD(DAT_0025051c, 0x6F6500);
uint32_t DAT_002504fc, DAT_0025050c, DAT_00250510, DAT_00250514, DAT_00250518, DAT_00250538;      /* pointers: 4-byte words */
static uint32_t held, nmove;
int func_00100174(uint32_t p) { (void)p; CHECK(0); return 0; }
int func_00168E9C(uint32_t p, uint32_t m, uint32_t z) { (void)p; (void)m; CHECK(z == 0); return 0; }
int func_00169A80(uint32_t p) { (void)p; return 0; }
int func_00491E80(uint32_t p, uint32_t x, uint32_t y, uint32_t z) { (void)p; CHECK(x == 0 && y == 0x4321 && z == 0); return 0; }
int func_004CEA18(uint32_t m, uint32_t a, uint32_t b) { (void)m; CHECK(a == 0 && b == 77); nmove++; return 0; }
int func_004CEAF0(uint32_t m) { (void)m; return 0; }
uint32_t func_0052FBA0(uint32_t l, uint32_t h) { CHECK(l == 0x100000 + 0x3DBBC && h == 0x5000070); return 0; }
uint32_t func_00556A90(uint32_t p) { CHECK(p == 0x700001); return held; }
int func_00584C14(uint32_t m, uint32_t *s) { (void)m; CHECK(s[1] == 0x111); return 77; }
static uint32_t height;                                                       /* the word the model's animation moves */
static void pillar_frame(float x) { F(height, 0x6C) = (x - 1) * 4; nshape = nremove = nbody = 0; func_002500F4((int)self); }
static void pillar(void) {
    uint32_t model = mem(), a = mem(), b = mem(), c = mem(), anim = mem(), track = mem();
    uint32_t *to = lowalloc(0x100);                                           /* what the pool's pointers point to */
    to[0] = 0x111; to[1] = 0x222; to[2] = 0x700001; to[3] = 0x100000; to[4] = 1; to[6] = 0x1234;
    DAT_002504fc = w(to); DAT_0025050c = w(to + 2); DAT_00250510 = w(to + 3); DAT_00250514 = w(to + 4);
    DAT_00250518 = w(to + 5); DAT_00250538 = w(to + 6);
    self = mem(); shape = mem(); height = mem();
    U(self, 0x480) = model; U(self, 0x484) = anim; U(self, 0x488) = anim; U(self, 0x460) = a; U(self, 0x464) = b;
    U(self, 0x46C) = shape; U(self, 0x468) = 0xB0D1; U(self, 0x3E8) = 0x4321; U(self, 0x4A0) = 0x5000070;
    U(model, 0x24) = c; U(c, 0xC) = height; U(anim, 0x14) = track; vec(self, 0x3D0, 10, 20, 30);
    vec(self, 0x440, 2, 4, 3);                                                /* width, height, depth */
    B(self, 0x420) = 1; B(self, 0x48F) = 1; B(self, 0x495) = 1; U(self, 0x2CC) = 0x900001; held = 0x700001;
    F(self, 0x498) = 0;
    /* rising: x is how far it is out of the ground; the body is 0.05 + 0.95 * (x / 0.9) ^ 2 of the full width */
    static const float rise[][2] = {{0.09f, 0.0595f}, {0.18f, 0.088f}, {0.45f, 0.2875f}, {0.72f, 0.658f}, {0.9f, 1}, {0.95f, 1}};
    for (unsigned i = 0; i < sizeof rise / sizeof *rise; i++) {
        F(self, 0x498) = 0;
        pillar_frame(rise[i][0]);
        NEAR(F(self, 0x498), rise[i][1]);
        NEAR(F(shape, 0x58), 2 * rise[i][1]); NEAR(F(shape, 0x60), 3 * rise[i][1]);
        CHECK(nshape == 1 && nbody == 1 && nremove == 0 && B(self, 0x48F) == 1 && B(self, 0x493) == 0);
        NEAR(F(a, 4), 10); NEAR(F(a, 8), 20 + (rise[i][0] - 1) * 4 + 2); NEAR(F(b, 0xC), 30);
        CHECK(U(model, 0x8C) == U(self, 0x3D0) && U(model, 0xAC) == U(self, 0x3D8) && U(model, 0x164) == 0x40000000);
    }
    F(self, 0x498) = 0;
    pillar_frame(-0.5f);
    NEAR(F(self, 0x498), 0.05f);
    held = 0x900001; F(self, 0x498) = 0.25f;                                  /* the player's record names it: a tenth a frame */
    pillar_frame(0.45f);
    NEAR(F(self, 0x498), 0.35f); CHECK(B(self, 0x49C) == 1);
    B(self, 0x49C) = 0; F(self, 0x498) = 0.7f;
    pillar_frame(0.45f);
    NEAR(F(self, 0x498), 0.8f);
    F(self, 0x498) = 0.95f;
    pillar_frame(0.45f);
    CHECK(F(self, 0x498) == 1);
    B(self, 0x49C) = 0;                                                       /* full width: no longer looked for */
    pillar_frame(0.45f);
    NEAR(F(self, 0x498), 0.2875f); CHECK(B(self, 0x49C) == 0);
    held = 0x700001;
    for (int s = 0; s < 4; s++) {                                             /* states that leave the rising body alone */
        static const uint8_t st[4][3] = {{0, 1, 1}, {1, 0, 0}, {3, 0, 1}, {3, 1, 1}};
        B(self, 0x420) = st[s][0]; B(self, 0x48E) = st[s][1]; B(self, 0x48F) = st[s][2]; F(self, 0x498) = 0.5f; F(b, 0xC) = 9;
        pillar_frame(0.45f);
        CHECK(nbody == (s == 3) && nshape == (s == 3) && (F(b, 0xC) == 30) == (s == 1 || s == 3));
        NEAR(F(self, 0x498), s == 3 ? 0.2875f : 0.5f);
    }
    B(self, 0x420) = 1; B(self, 0x48F) = 1;
    B(self, 0x49C) = 0; B(self, 0x495) = 0; F(self, 0x498) = 0;               /* another rod's pillar (+0x4A0), gone */
    pillar_frame(0.45f);
    NEAR(F(self, 0x498), 0.2875f);
    B(track, 0x1C) = 0; F(track, 0x10) = 1; F(track, 8) = F(track, 0x14) = 30; B(self, 0x48C) = 1;     /* it is up */
    F(self, 0x448) = 2;
    pillar_frame(1);
    CHECK(nmove == 1 && B(self, 0x48C) == 0 && B(self, 0x493) == 1 && F(self, 0x498) == 1);
    CHECK(nremove == 1 && B(self, 0x48F) == 0);                               /* the rising body is taken away */
    static const struct { float rate, frame; int up; } step[] = {{1, 29, 0}, {-1, 0, 1}, {-1, 1, 0}, {NAN, 0, 1}};   /* blt */
    for (unsigned i = 0; i < sizeof step / sizeof *step; i++) {
        F(track, 0x10) = step[i].rate; F(track, 8) = step[i].frame; B(self, 0x48C) = 1; nmove = 0;
        pillar_frame(1);
        CHECK((int)nmove == step[i].up && B(self, 0x48C) == !step[i].up);
    }
}

/* ---- 004CB050, 004CB360, 004CB7E4: the bee's three attacks */
static uint32_t target, link, mode, nmode, nanim, nstate;
uint32_t func_004CADD8(uint32_t p, uint32_t handle) { CHECK(p == self && handle == 0x5000070); return target; }
int func_0066A284(uint32_t sm, uint32_t s) { CHECK(sm == self + 0x8BC); mode = s; nmode++; return 0; }
int func_004FD038(uint32_t p, uint32_t on) { CHECK(p == self + 0x5A8 && on == 1); nstate++; return 0; }
uint32_t func_0054DDF4(uint32_t p, uint32_t z) { CHECK(p == self && z == 0); return 0xA41; }
int func_004F88A0(uint32_t p, uint32_t a) { CHECK(p == self && a == 0xA41); nanim++; return 0; }
uint32_t func_00520FC0(void) { return link + 0x3D0; }
static void (*const bee[])(uint32_t) = {func_004CB050, func_004CB360, func_004CB7E4};
static void bee_at(int i, float x, float y, float z, float dx, float dz, float dy, int frames) {
    vec(self, 0x3D0, 10, 5, 20); vec(target, 0x3D0, x, y, z); vec(link, 0x3D0, x, y, z);
    if (i == 0) vec(link, 0x3D0, 99, 99, 99); else vec(target, 0x3D0, 99, 99, 99);
    vec(self, 0x3DC, 7, 7, 7); vec(self, 0x8E8, 7, 7, 7);
    U(self, 0x59C) = 0x100; U(self, 0x928) = 0x5000070; U(self, 0x954) = U(self, 0x9C8) = U(self, 0x9CC) = 7; F(self, 0x9D0) = 7;
    nmode = nstate = nanim = 0;
    bee[i](self);
    NEAR(F(self, 0x3DC), dx); NEAR(F(self, 0x3E4), dz);
    NEAR(F(self, 0x3E0), dy / (float)frames);                                 /* vdiv s2, s17, s0: at that height on arrival */
    NEAR(F(self, 0x8EC), y + 3);
    CHECK(U(self, 0x9CC) == (uint32_t)frames && U(self, 0x9C8) == 0 && nmode == 0);
    NEAR(F(self, 0x9D0), 1.0f / (float)frames);
    CHECK(U(self, 0x954) == (i == 1 ? 7u : 0u));
    CHECK(i == 0 ? U(self, 0x59C) == 0x184 && nstate == 1 && nanim == 0
                 : U(self, 0x59C) == 0x100 && nstate == 0 && nanim == 1 && U(self, 0x9A4) == 0xA41);
}
static void bees(void) {
    self = mem(); target = mem(); link = mem();
    for (int i = 0; i < 3; i++) {
        const int far_away = i == 1 ? 38 : 37, near_by = i == 1 ? 8 : 13;     /* frames */
        /* 6.4 away: it flies past the target by 0.45 of the way (004CB360: 0.5), 0.2 a frame, 3 above it */
        bee_at(i, 13, 1, 24, 0.12f, 0.16f, -1, far_away);
        bee_at(i, 13, 12, 24, 0.12f, 0.16f, 10, far_away);
        bee_at(i, 13, 2, 24, 0.12f, 0.16f, 0, far_away);                      /* as high as the bee: level */
        bee_at(i, 10.6f, 3, 20.8f, 0.12f, 0.16f, 1, near_by);                 /* 2.2 away: by 1.5 of the way (0.5) */
    }
    bee_at(1, 10, 4, 24, 0, 0.2f, 2, 30);                                     /* 6 at 0.2: 30 frames, nothing to round up */
    for (int i = 0; i < 3; i++) {
        bee_at(i, 10, 5, 24, 0, 0.2f, 3, i == 1 ? 30 : 50);                   /* exactly 4 away is near */
        bee_at(i, 10, 1.5f, 22, 0, 0.2f, -0.5f, 15);                          /* 2 beside, 4.03 with the height: far */
        bee_at(i, 10, NAN, 22, 0, 0.2f, NAN, 15);                             /* and so is not a number */
        uint32_t t = i == 0 ? target : link;                                  /* straight below: no frames, vdiv by 0 */
        vec(self, 0x3D0, 10, 5, 20); vec(t, 0x3D0, 10, 4, 20);
        bee[i](self);
        CHECK(U(self, 0x9CC) == 0 && F(self, 0x9D0) == 0 && F(self, 0x3DC) == 0 && F(self, 0x3E4) == 0 && F(self, 0x3E0) > 1e30f);
    }
    uint32_t t = target;                                                      /* the enemy is gone: state 5 */
    target = 0; nmode = 0; vec(self, 0x3DC, 7, 7, 7);
    func_004CB050(self);
    CHECK(nmode == 1 && mode == 5 && F(self, 0x3DC) == 0 && F(self, 0x3E0) == 0 && F(self, 0x3E4) == 0);
    target = t;
}

static void *all(void *arg) {
    sound(); int n = fails; printf("  sound volume: %d failures\n", n);
    floe(); printf("  ice floe: %d\n", fails - n); n = fails;
    pillar(); printf("  sand pillar: %d\n", fails - n); n = fails;
    bees(); printf("  bee: %d\n", fails - n);
    return arg;
}

int main(void) {
#if defined(__x86_64__)                                                       /* 00408C50 keeps stack addresses in words */
    pthread_attr_t low; pthread_t t;
    pthread_attr_init(&low);
    if (pthread_attr_setstack(&low, lowalloc(0x100000), 0x100000) || pthread_create(&t, &low, all, NULL)) return 2;
    pthread_join(t, NULL);
#else
    all(NULL);
#endif
    printf("lost_value_test: %s (%d failures)\n", fails ? "FAILED" : "ok", fails);
    return fails != 0;
}
