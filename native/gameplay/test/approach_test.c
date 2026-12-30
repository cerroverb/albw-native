/* Checks for the approaches of BOOT_LOG 249: the game moves a value towards a target by a step from both sides, the
 * converted text knew only the way up, so a value above its target was the target at once (and counted as arrived).
 * The compiler inlined it as (EU 0036EE88, and the same at the places below; v value, t target, s step)
 *     vcmpe v, t ; bhs ABOVE ; vadd n, v, s ; vcmpe t, n ; bls ARRIVE ; vcmpe v, n ; bgt ARRIVE ; b STEP
 *     ABOVE: movle flag, #1 ; ble DONE ; vsub n, v, s ; vcmpe n, t ; bls ARRIVE ; vcmpe n, v ; ble STEP
 *     ARRIVE: flag = 1 ; v = t ; b DONE     STEP: flag = 0 ; v = n
 * so: equal, or one of them a NaN: arrived, nothing stored; up to the target or past it: the target, arrived.
 *   0036ED40 x 36EE88..36EEE8, z 36EF34..36EF94      0015AF20 x 15B2D8..15B37C, z 15B3B8..15B414
 *   001A786C 1A78B8..1A7910    002AA4C8 2AA53C..2AA594    0028FE68 290058..2900C4    0050A500 50A5B0..50A608
 *   00318C78 318C74..318CD8    0031280C 3129FC..312A58    0050A95C 50AA24..50AA78    0027C590 27C76C..27C7CC
 *   0029FBDC 2A0398..2A03F4 and 2A02DC..2A034C (2A025C..2A037C was right); it had also lost the vector it ends with, the place of
 *            the shadow (2A043C..2A0470)
 * 001282AC lost the same way what comes after the first of three questions to one compare (128358 vcmpe ; vldrlo ; blo ;
 * vstrle ; vldrgt): a bat above its goal flew up instead of down.
 * Steps and targets are the literal pools' words; the expected values are worked out from the instructions. */
#include <math.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include "lowmem.h"

void func_0036ED40(uint32_t self, uint32_t actor);
int func_0015AF20(uint32_t self);
float func_001A786C(uint32_t self, int ending);
void func_002AA4C8(uint32_t self);
void func_0028FE68(uint32_t self);
int func_0050A500(uint32_t self);
void func_001282AC(uint32_t self, uint32_t goal);
int func_00318C78(uint32_t self);
void func_0031280C(uint32_t self);
int func_0050A95C(uint32_t self, uint32_t b, uint32_t c, uint32_t d);
void func_0027C590(uint32_t self);
int func_0029FBDC(uint32_t self, uint32_t b, float c, float d);

static int fails;
#define CHECK(c) do { if (!(c)) { printf("FAIL %s:%d %s\n", __FILE__, __LINE__, #c); fails++; } } while (0)
#define CASE(i, c) do { if (!(c)) { printf("FAIL %s:%d case %d: %s\n", __FILE__, __LINE__, (int)(i), #c); fails++; } } while (0)
/* the same float: exact, or both a NaN */
static int same(float got, float want) {
    if (isnan(got) && isnan(want)) return 1;
    if (got == want) return 1;
    printf("  got %.9g, the game has %.9g\n", got, want);
    return 0;
}
static uint32_t w(const void *p) { return (uint32_t)(uintptr_t)p; }
#define F(o, off) (*(float *)(uintptr_t)((o) + (off)))
#define U(o, off) (*(uint32_t *)(uintptr_t)((o) + (off)))
#define H(o, off) (*(int16_t *)(uintptr_t)((o) + (off)))
#define B(o, off) (*(uint8_t *)(uintptr_t)((o) + (off)))
static uint32_t mem(void) { return w(lowalloc(0x2000)); }
static void vec(uint32_t o, unsigned off, float x, float y, float z) { F(o, off) = x; F(o, off + 4) = y; F(o, off + 8) = z; }

/* value, target, what it is afterwards, whether it arrived */
struct step { float v, t, want; int arrived; };
#define COUNT(a) ((int)(sizeof(a) / sizeof *(a)))

/* ---- the game's functions around them; state changes are counted */
static int nstate; static uint32_t state_self, state_id;
static int next_state(uint32_t p, uint32_t id) { nstate++; state_self = p; state_id = id & 0xFF; return 0x5A; }
static uint32_t link_pos, place, facing;                                      /* what the getters below answer */
static uint32_t angle_ready = 1;
int func_00520FC0(void) { return (int)link_pos; }
/* a pointer parameter where the address may be the caller's stack (above 4 GiB on x86-64) */
int func_004D80A4(float *out, uint32_t angle, float len) { (void)angle; (void)len; out[0] = out[1] = out[2] = 0; return 0; }
int func_004D7F70(float *v, uint32_t angle) { (void)v; (void)angle; return 0; }                     /* turned by 0 */
int func_0068C690(float *v) { (void)v; return 0x1000; }
int func_0051D27C(uint32_t p, int to, int by) { (void)p; (void)to; (void)by; return (int)angle_ready; }
int func_00169A80(uint32_t p) { (void)p; return 0; }
int func_00168E9C(uint32_t p, uint32_t m, uint32_t z) { (void)p; (void)m; CHECK(z == 0); return 0; }
int func_0066B580(uint32_t p, uint8_t id) { return next_state(p, id); }
int func_004356B4(uint32_t p) { (void)p; return 0; }
int func_004CEAF0(uint32_t p) { (void)p; return 0; }
#define WORD(name, bits) uint32_t name = bits

/* ---- 0036ED40: three balls go to their places in the line, x and z, a tenth of the way, at least 0.01 */
WORD(DAT_0036efec, 0xC96); WORD(DAT_0036eff0, 0); WORD(DAT_0036eff4, 0x3FC00000); WORD(DAT_0036eff8, 0xBFC00000);
WORD(DAT_0036effc, 0x3F400000); WORD(DAT_0036f000, 0x40000000); WORD(DAT_0036f004, 0x3DCCCCCD); WORD(DAT_0036f008, 0x3C23D70A);
WORD(DAT_0036f00c, 0x7F7FFFFF); WORD(DAT_0036f010, 0x7F7FFFFF);
static uint32_t line_actor;
int func_0036E490(uint32_t p, uint32_t id, uint32_t actor) { CHECK(actor == line_actor); return next_state(p, id); }
static void line_up(void) {
    uint32_t self = mem(), actor = line_actor = mem();
    /* targets: x 11.5, 10, 8.5 and z 10 */
    static const float tx[3] = {11.5f, 10, 8.5f};
    static const struct { float d, want; int arrived; } t[] = {               /* value and result minus the target */
        {-10, -9, 0}, {10, 9, 0}, {4, 3.6f, 0}, {-0.0078125f, 0, 1}, {0.0078125f, 0, 1}, {0, 0, 1},
        {0.0625f, 0.0525f, 0}, {-0.0625f, -0.0525f, 0},                       /* the shortest step: 0.01 */
        {0.01f, 0, 1}, {-0.01f, 0, 1}};                                       /* which ends exactly there: bls */
    vec(self, 4, 10, 3, 10);
    for (int i = 0; i < COUNT(t); i++) for (int k = 0; k < 6; k++) {          /* one of the six, the others are there */
        unsigned off = 0x1C + (unsigned)(k / 2) * 12 + (k & 1) * 8;
        float target = k & 1 ? 10 : tx[k / 2];
        for (int j = 0; j < 3; j++) vec(self, 0x1C + (unsigned)j * 12, tx[j], 99, 10);
        F(self, off) = target + t[i].d;
        nstate = 0; B(self, 0x6D) = k & 1;
        func_0036ED40(self, actor);
        CASE(i * 10 + k, fabsf(F(self, off) - (target + t[i].want)) <= 2e-6f);
        CASE(i * 10 + k, nstate == t[i].arrived);                             /* 0036E490 only when all six have arrived */
        if (nstate) CHECK(state_self == self && state_id == (k & 1 ? 11u : 10u));
        CHECK(F(self, 0x20) == 99 && F(self, 0x2C) == 99 && F(self, 0x38) == 99);
    }
    for (int k = 0; k < 6; k++) {                                             /* not a number: bhs, movle, ble */
        unsigned off = 0x1C + (unsigned)(k / 2) * 12 + (k & 1) * 8;
        for (int j = 0; j < 3; j++) vec(self, 0x1C + (unsigned)j * 12, tx[j], 99, 10);
        F(self, off) = NAN; nstate = 0;
        func_0036ED40(self, actor);
        CASE(k, isnan(F(self, off)) && nstate == 1);
    }
    B(actor, 0xC96) = 1;                                                      /* twice as wide, 0.75 to one side */
    for (int s = 0; s < 2; s++) {
        B(self, 0x6A) = (uint8_t)s; nstate = 0;
        for (int j = 0; j < 3; j++) vec(self, 0x1C + (unsigned)j * 12, 30, 99, 30);
        func_0036ED40(self, actor);
        float mid = s ? 9.25f : 10.75f;
        CASE(s, fabsf(F(self, 0x1C) - (30 - (30 - (mid + 3)) * 0.1f)) < 4e-6f && fabsf(F(self, 0x28) - (30 - (30 - mid) * 0.1f)) < 4e-6f);
        CASE(s, fabsf(F(self, 0x34) - (30 - (30 - (mid - 3)) * 0.1f)) < 4e-6f && F(self, 0x24) == 28 && nstate == 0);
    }
}

/* ---- 0015AF20: Yuga goes to the wall: 0.19 of the way, 0.01 to 1.5 */
WORD(DAT_0015b308, 0); WORD(DAT_0015b30c, 0x3FC00000); WORD(DAT_0015b310, 0x3FB33333); WORD(DAT_0015b314, 0x40066666);
WORD(DAT_0015b318, 0x3FCCCCCD); WORD(DAT_0015b31c, 0xF5555560); uint32_t DAT_0015b320; WORD(DAT_0015b324, 0x3F800000);
WORD(DAT_0015b328, 0x3DCCCCD0); WORD(_DAT_0015b32c, 0x40000000); WORD(DAT_0015b338, 0x3E428F5C); WORD(DAT_0015b33c, 0x3C23D70A);
WORD(DAT_0015b4f4, 0x15555555);
char s__ToImage_0015b32f[] = "@ToImage";
static uint32_t slowed;
int func_0015AD54(void) { CHECK(0); return 0; }
int func_0036BE78(uint32_t p) { (void)p; return 0; }
float func_0049216C(void) { CHECK(0); return 0; }
int func_004A1B9C(void) { CHECK(0); return 0; }
int func_004A2D1C(void) { CHECK(0); return 0; }
float func_004F898C(void) { return 0.25f; }
int func_004F8964(uint32_t p, int a, float s) { CHECK(a == 1 && s == 0.25f); slowed = p; return 0; }
int func_0054F9E4(uint32_t m, uint32_t i) { (void)m; CHECK(i == 3); return (int)place; }
int func_0054FA10(uint32_t m, uint32_t i) { (void)m; CHECK(i == 3); return (int)facing; }
int func_0054FAC0(uint32_t m, uint32_t i) { (void)m; CHECK(i == 3); return 0x20000000; }
int func_0058A8F0(uint32_t p) { (void)p; CHECK(0); return 0; }
uint64_t func_0058AB74(uint32_t p) { (void)p; return 9; }
int func_0065836C(uint32_t p, uint8_t id) { return next_state(p, id); }
static void to_wall(void) {
    uint32_t self = mem();
    static const struct step t[] = {
        {0, 4, 0.76f, 0}, {8, 4, 7.24f, 0}, {0, 100, 1.5f, 0}, {100, 0, 98.5f, 0},       /* a part of the way, at most 1.5 */
        {4.03125f, 4, 4.02125f, 0}, {3.96875f, 4, 3.97875f, 0},                          /* at least 0.01 */
        {4.01f, 4, 4, 1}, {3.99f, 4, 4, 1},                                              /* which ends exactly there: bls */
        {4.0078125f, 4, 4, 1}, {3.9921875f, 4, 4, 1}, {4, 4, 4, 1}, {NAN, 4, NAN, 1}};
    place = mem(); facing = mem();
    U(self, 0x904) = 3; U(self, 0x8E0) = 1; B(self, 0x8C0) = 5;
    for (int state = 0; state < 2; state++) for (int z = 0; z < 2; z++) for (int i = 0; i < COUNT(t); i++) for (int turned = 0; turned < 2; turned++) {
        B(self, 0x8C0) = state ? 0x1A : 5; U(self, 0xF94) = 1; U(self, 0x8BC) = 31;      /* 0x1A: +0xFBC is set before */
        vec(place, 0, 50, 7, 50); vec(facing, 0, 0, 0, 0);
        F(place, z ? 8 : 0) = t[i].t; memcpy((void *)(uintptr_t)(self + 0xFBC), (void *)(uintptr_t)place, 12);
        vec(self, 0x3D0, 50, 7, 50); F(self, z ? 0x3D8 : 0x3D0) = t[i].v;
        U(self, 0x90C) = 0; U(self, 0x8F8) = 0; U(self, 0x8FC) = 0; angle_ready = (uint32_t)turned; nstate = 0; slowed = 0;
        int r = func_0015AF20(self), n = state * 1000 + z * 100 + i * 10 + turned;
        float got = F(self, z ? 0x3D8 : 0x3D0);
        CASE(n, isnan(t[i].want) ? isnan(got) : fabsf(got - t[i].want) <= 1e-5f);
        CASE(n, F(self, z ? 0x3D0 : 0x3D8) == 50);
        CASE(n, nstate == (t[i].arrived && turned));                          /* into the wall: both there, and turned to it */
        if (nstate) CHECK(state_self == self + 0x8BC && state_id == (state ? 0x1Bu : 6u) && U(self, 0x90C) == 0xA0000000 && r == 0x5A);
        else CHECK(slowed == self + 0x3E0 && r == 0 && U(self, 0x90C) == 0);
    }
    angle_ready = 1;
}

/* ---- 001A786C: the shape of the fire: 5.2 long at full size, 0.35 a frame */
uint32_t DAT_001a7a74; WORD(DAT_001a7a78, 0x3F8CCCCD); WORD(DAT_001a7a7c, 0); WORD(DAT_001a7a80, 0x3EB33333);
WORD(DAT_001a7a84, 0x3F800000); WORD(DAT_001a7a88, 0x3F000000);
float func_00115154(float *s, float *c, uint32_t a) { (void)a; *s = 0; *c = 1; return 0; }
int func_00491338(void) { CHECK(0); return 0; }
int func_004D8240(void) { CHECK(0); return 0; }
static void fire(void) {
    uint32_t self = mem(), body = mem(), model = mem(), a = mem(), bones = mem(), size = mem();
    vec(size, 0, 0.8f, 0.8f, 5.25f); DAT_001a7a74 = size;
    U(self, 0x8E0) = body; U(self, 0x40C) = model; U(model, 0x24) = a; U(a, 0x14) = bones; F(self, 0x95C) = 1;
    const float s = 0.35f;
    const struct { struct step a; int ending; } t[] = {
        {{5.25f, 0, 5.25f - s, 0}, 1}, {{1, 0, 1 - s, 0}, 1}, {{0.25f, 0, 0, 1}, 1}, {{0, 0, 0, 1}, 1}, {{-1, 0, -1 + s, 0}, 1},
        {{0, 5.25f, s, 0}, 0}, {{5, 5.25f, 5.25f, 1}, 0}, {{5.25f, 5.25f, 5.25f, 1}, 0},
        {{6, 5.25f, 6 - s, 0}, 0}, {{5.5f, 5.25f, 5.25f, 1}, 0}, {{NAN, 0, NAN, 1}, 1}};
    for (int i = 0; i < COUNT(t); i++) {
        F(self, 0x928) = t[i].a.v;
        float r = func_001A786C(self, t[i].ending);
        CASE(i, same(F(self, 0x928), t[i].a.want) && same(r, t[i].a.want));
        CASE(i, same(F(body, 0x60), t[i].a.want * 1.1f));                     /* and the shape made from it */
    }
    F(self, 0x95C) = 2; F(self, 0x928) = 10.4f;                               /* it dies down: 5.2 / 0.35 frames */
    int n = 0;
    while (n < 100 && F(self, 0x928) != 0) { func_001A786C(self, 1); n++; }
    CHECK(n == 15);
    F(self, 0x95C) = NAN; F(self, 0x928) = 1;                                 /* a step that is not a number: bls no, ble yes */
    func_001A786C(self, 1);
    CHECK(isnan(F(self, 0x928)));
}

/* ---- 002AA4C8: back to its height, 0.02 a frame */
WORD(DAT_002aa5bc, 0); uint32_t DAT_002aa5c0; WORD(DAT_002aa5c4, 0x3CF5C28F); WORD(DAT_002aa5c8, 0x3CA3D70A);
static int nturn;
int func_0014FAFC(uint32_t p, uint32_t a, float s) { (void)p; (void)a; CHECK(s == 0.03f); nturn++; return 0; }
int func_006623B0(uint32_t p, uint8_t id) { return next_state(p, id); }
static void jelly(void) {
    uint32_t self = mem(); link_pos = mem(); DAT_002aa5c0 = mem();
    const float s = 0.02f;
    const struct step t[] = {{1, 2, 1 + s, 0}, {3, 2, 3 - s, 0}, {2.015625f, 2, 2, 1}, {1.984375f, 2, 2, 1}, {2, 2, 2, 1},
                             {2, NAN, 2, 1}};
    for (int i = 0; i < 2 * COUNT(t); i++) {
        const struct step *p = &t[i / 2];
        F(self, 0xC) = p->t; F(self, 0x3D4) = p->v; F(link_pos, 4) = i & 1 ? p->v : 50; nturn = nstate = 0;
        U(self, 0x8BC) = 10; U(self, 0x8F8) = 10;
        func_002AA4C8(self);
        CASE(i, same(F(self, 0x3D4), p->want) && nturn == (i & 1) && nstate == 0);
    }
}

/* ---- 0028FE68: 0.5, or 0 in some animations; 0.15 of the way, at least 0.05 */
WORD(DAT_002900c8, 0x3F333333); WORD(DAT_002900cc, 0x3DA3D70A); WORD(DAT_002900d0, 0x3F800000); WORD(DAT_002900d4, 0);
WORD(DAT_002900d8, 0xBE800000); WORD(_DAT_002900dc, 0x3DCCCCCD); WORD(DAT_002900f4, 0x6F5988); uint32_t DAT_002900f8;
WORD(DAT_002900fc, 0x3F000000); uint32_t DAT_00290100, DAT_00290104; WORD(DAT_00290108, 0x3D4CCCCD); WORD(DAT_0029010c, 0x7F7FFFFF);
WORD(DAT_00290110, 0x3E19999A);
char s__SE_PL_INVINCIBILITY_002900df[] = "=SE_PL_INVINCIBILITY";
int func_0014D994(uint32_t p, float a, float b, float c) { (void)p; CHECK(a == 1 && b == 0.08f && c == 0.7f); return 0; }
int func_0028C4F8(uint32_t p, int on) { (void)p; CHECK(on == 0); return 0; }
int func_004E9BEC(void) { CHECK(0); return 0; }
int func_00584B94(void) { CHECK(0); return 0; }
static void effects(void) {
    uint32_t self = mem(), top = mem(), player = mem(), pose = mem(), model = mem(), anim = mem(), game = mem();
    U(self, 0) = top; U(top, 0x10) = player; U(top, 0x1C) = pose; U(player, 0x5F8) = model; U(player, 0x600) = anim;
    DAT_00290100 = mem(); U(DAT_00290100, 0) = game; DAT_00290104 = mem(); DAT_002900f8 = mem();
    static const struct { struct step a; int16_t anim; } t[] = {
        {{0.5f, 0, 0.5f - 0.075f, 0}, 0xA1}, {{0.25f, 0, 0.25f - 0.05f, 0}, 0x9E}, {{0.03125f, 0, 0, 1}, 0xA2}, {{0, 0, 0, 1}, 0xAC},
        {{0, 0.5f, 0.075f, 0}, 0}, {{0.46875f, 0.5f, 0.5f, 1}, 0xA3}, {{0.5f, 0.5f, 0.5f, 1}, 0x9D},
        {{1, 0.5f, 1 - 0.075f, 0}, 0}, {{0.53125f, 0.5f, 0.5f, 1}, 0}, {{NAN, 0, NAN, 1}, 0xA0}};
    for (int i = 0; i < COUNT(t); i++) {
        F(self, 0x1C) = t[i].a.v; H(anim, 0x52) = t[i].anim;
        func_0028FE68(self);
        CASE(i, F(self, 0x20) == t[i].a.t);
        CASE(i, isnan(t[i].a.want) ? isnan(F(self, 0x1C)) : fabsf(F(self, 0x1C) - t[i].a.want) <= 1e-7f);
    }
    F(self, 0x1C) = 0.5f; H(anim, 0x52) = 0xA1;
    int n = 0;
    while (n < 100 && F(self, 0x1C) != 0) { func_0028FE68(self); n++; }
    CHECK(n == 10);                                                           /* 0.425 0.361 0.307 0.261 0.211 0.161 ... 0 */
}

/* ---- 0050A500, 0050A95C: the lava comes up (0.5 a frame) and goes (its model's height, 0.1 a frame) */
WORD(DAT_0050a704, 0); uint32_t DAT_0050a708, DAT_0050a70c; WORD(_DAT_0050a710, 0x3F000000); WORD(DAT_0050a724, 0x6F5988);
WORD(DAT_0050ab04, 0x3E4CCCCD); uint32_t DAT_0050ab08; WORD(DAT_0050ab0c, 0); WORD(DAT_0050ab10, 0x3DCCCCCD); WORD(DAT_0050ab14, 0x3C23D70A);
char s__SE_LavaUp_UP_0050a713[] = "?SE_LavaUp_UP";
int func_001507D8(uint32_t p, uint32_t *s, int z) { (void)p; CHECK(s[0] == 0x6F5988 && z == 0 && s[1] == w(s__SE_LavaUp_UP_0050a713 + 1)); return 7; }
int func_0016898C(void) { CHECK(0); return 0; }
int func_002C11E8(void) { CHECK(0); return 0; }
static void lava(void) {
    uint32_t self = mem(), a = mem(), track = mem(), kinds = mem();
    U(self, 0x410) = a; U(self, 0x414) = a; U(a, 0x14) = track; B(track, 0x1C) = 1;
    vec(kinds, 0, 2, 5.5f, 2); vec(kinds, 0x18, 2, 8.5f, 2); DAT_0050a70c = kinds; DAT_0050a708 = DAT_0050ab08 = kinds + 0x18;
    static const struct step up[] = {{0, 5.5f, 0.5f, 0}, {7, 5.5f, 6.5f, 0}, {5.25f, 5.5f, 5.5f, 1}, {5.75f, 5.5f, 5.5f, 1},
                                     {5.5f, 5.5f, 5.5f, 1}, {0, 8.5f, 0.5f, 0}, {10, 8.5f, 9.5f, 0}, {NAN, 5.5f, NAN, 1}};
    for (int i = 0; i < COUNT(up); i++) {
        H(self, 0x2C) = up[i].t == 8.5f; F(self, 0x458) = up[i].v; nstate = 0;
        int r = func_0050A500(self);
        CASE(i, same(F(self, 0x458), up[i].want) && r == 7 && nstate == 0);
    }
    const float s = 0.1f, low = 0.01f;
    const struct step thin[] = {{1.455f, low, 1.455f - s, 0}, {1, low, 1 - s, 0}, {0.0625f, low, low, 1}, {-1, low, -1 + s, 0},
                                {0, low, low, 1}, {low, low, low, 1}, {NAN, low, NAN, 1}};
    H(self, 0x2C) = 0; B(self, 0x467) = 1;
    for (int i = 0; i < COUNT(thin); i++) {
        F(self, 0x458) = 5.5f; F(self, 0x45C) = thin[i].v; nstate = 0;
        func_0050A95C(self, 0, 0, 0);
        CASE(i, same(F(self, 0x45C), thin[i].want) && same(F(self, 0x458), 5.5f - 0.2f) && nstate == thin[i].arrived);
        if (nstate) CHECK(state_self == self + 0x418 && state_id == 0);
    }
    F(self, 0x45C) = 1.455f; nstate = 0;
    int n = 0;
    while (n < 100 && !nstate) { func_0050A95C(self, 0, 0, 0); n++; }
    CHECK(n == 15 && F(self, 0x45C) == low);
}

/* ---- 001282AC: a bat starts a flight: up, down or level by where the place is */
WORD(DAT_00128390, 0); uint32_t DAT_00128394; WORD(DAT_00128398, 0x3C088889); WORD(DAT_0012839c, 0x3F19999A);
WORD(DAT_001283a0, 0x3D4CCCCD); WORD(DAT_001283a4, 0xBD4CCCCD);
uint64_t func_0058A474(uint32_t p, uint32_t percent) { (void)p; CHECK(percent == 50); return 1; }
static void bat(void) {
    uint32_t self = mem(), goal = mem(); DAT_00128394 = mem(); U(DAT_00128394, 0xC) = 0x100;
    static const struct { float height, goal, speed; } t[] = {
        {0, 5, 0.05f}, {5, 0, -0.05f}, {5.5f, 5, 0.05f}, {5.75f, 5, -0.05f}, {5 + 0.6f, 5, 0}, {NAN, 5, 0}};
    for (int i = 0; i < COUNT(t); i++) {
        vec(self, 0x3D0, 1, t[i].height, 2); vec(goal, 0, 3, t[i].goal, 4); F(self, 0x3E0) = 9; U(self, 0x8EC) = 6;
        func_001282AC(self, goal);
        CASE(i, same(F(self, 0x3E0), t[i].speed));
        CASE(i, F(self, 0x8FC) == t[i].goal + 0.6f && F(self, 0x8F8) == 3 && F(self, 0x900) == 4 && U(self, 0x8EC) == 7);
        CASE(i, U(self, 0x8F4) == 0x1100 && U(self, 0x8E4) == 0x78 && U(self, 0x8E0) == 0 && F(self, 0x8F0) == 0);
    }
}

/* ---- 00318C78: 0.025 a frame towards 1, then it moves */
WORD(DAT_00318f50, 0x3CCCCCCD); WORD(DAT_00318f54, 0x3F800000); uint32_t DAT_00318f58; WORD(DAT_00318f5c, 0); WORD(DAT_00318f60, 0x3CA3D70A);
WORD(DAT_00318f64, 0x3A03126F); WORD(DAT_00318f68, 0xBA03126F); WORD(DAT_00318f6c, 0x41940000); WORD(DAT_00318f70, 0x16C16C1); WORD(DAT_00318f74, 0x44548000);
int func_00234D98(void) { CHECK(0); return 0; }
int func_00390098(void) { CHECK(0); return 0; }
int func_0052FBA0(void) { CHECK(0); return 0; }
int func_0052FBDC(void) { CHECK(0); return 0; }
int func_00665160(void) { CHECK(0); return 0; }
static void triforce(void) {
    uint32_t self = mem(), model = mem(), a = mem(), track = mem(); DAT_00318f58 = mem();
    U(self, 0x410) = model; U(self, 0x414) = a; U(a, 0x14) = track; F(track, 0x10) = 1;
    const float s = 0.025f;
    const struct step t[] = {{0, 1, s, 0}, {0.984375f, 1, 1, 1}, {1, 1, 1, 1}, {1.5f, 1, 1.5f - s, 0}, {1.015625f, 1, 1, 1},
                             {0.975f, 1, 1, 1}, {1.025f, 1, 1, 1}, {NAN, 1, NAN, 1}};
    for (int i = 0; i < COUNT(t); i++) {
        F(self, 0x4C8) = t[i].v; F(self, 0x4CC) = 0; vec(self, 0x3D0, 0, 1, 0);
        CASE(i, func_00318C78(self) == 0);
        CASE(i, same(F(self, 0x4C8), t[i].want) && same(F(model, 0x158), t[i].want));
        CASE(i, (F(self, 0x4CC) != 0) == t[i].arrived && (F(self, 0x3D4) != 1) == t[i].arrived);
    }
}

/* ---- 0031280C: the second approach, towards -0.3, a fifth of the way, at least 0.01 */
uint32_t DAT_00312b08, DAT_00312b28; WORD(DAT_00312b0c, 0x3C23D70A); WORD(DAT_00312b10, 0x7F7FFFFF); WORD(DAT_00312b14, 0xC0A00000);
WORD(DAT_00312b18, 0x3CA3D70A); WORD(DAT_00312b1c, 0); WORD(DAT_00312b20, 0xBE99999A); WORD(DAT_00312b24, 0x3E4CCCCD); WORD(DAT_00312b2c, 0x3F800000);
int func_001157FC(float *o, float *a, float *b) { (void)a; memset(o, 0, 0x30); o[3] = b[3]; return 0; }
int func_001E8268(void) { CHECK(0); return 0; }
int func_004904CC(float a, float b) { (void)a; (void)b; return 0; }
int func_00491E80(float *m, uint32_t x, uint32_t y, uint32_t z) { (void)m; (void)x; (void)y; (void)z; return 0; }
int func_004BCAE0(uint32_t p, int a) { (void)p; (void)a; return 0; }
int func_00588F08(uint32_t p) { (void)p; return (int)place; }
int func_00588F14(uint32_t p) { (void)p; return (int)facing; }
static void shop(void) {
    uint32_t self = mem(); DAT_00312b08 = mem(); DAT_00312b28 = mem(); U(DAT_00312b08, 0) = mem();
    const float t0 = -0.3f;
    const struct step t[] = {{-1.5f, t0, -1.26f, 0}, {0.7f, t0, 0.5f, 0}, {-0.296875f, t0, t0, 1}, {-0.3046875f, t0, t0, 1}, {t0, t0, t0, 1},
                             {-0.28125f, t0, -0.29125f, 0}, {-0.29000002f, t0, t0, 1}, {-0.31f, t0, t0, 1}, {NAN, t0, NAN, 1}};
    for (int i = 0; i < COUNT(t); i++) {
        F(self, 0xA2C) = t[i].v; B(self, 0xA38) = 0; vec(facing, 0, 1, 2, 3); vec(place, 0, 1, 2, 4);
        func_0031280C(self);
        float got = F(self, 0xA2C);
        CASE(i, isnan(t[i].want) ? isnan(got) : fabsf(got - t[i].want) <= 1e-6f);
        CASE(i, B(self, 0xA38) == t[i].arrived && same(F(self, 0x3D0), 1 + got));
    }
}

/* ---- 0027C590: a peg goes down to 0.975, a fifth of the way, at least 0.1 */
uint32_t DAT_0027c8e0, DAT_0027c918, DAT_0027c91c; WORD(DAT_0027c8e4, 0x3F79999A); WORD(DAT_0027c8e8, 0x3E4CCCCD); WORD(DAT_0027c8ec, 0x3DCCCCCD);
WORD(DAT_0027c8f0, 0x7F7FFFFF); WORD(DAT_0027c8f4, 0x3F834834); WORD(DAT_0027c8f8, 0x3F800000); WORD(DAT_0027c8fc, 0); WORD(DAT_0027c900, 0x6F5988);
static int nbody;
int func_0014DBF4(void) { CHECK(0); return 0; }
int func_0014E2A0(void) { CHECK(0); return 0; }
int func_0027BF7C(void) { CHECK(0); return 0; }
int func_002DFFF4(uint32_t m, uint32_t i) { (void)m; CHECK(i == 0); return next_state(0, 2); }
int func_0034CA20(void) { CHECK(0); return 0; }
int func_004A8304(uint32_t m, uint32_t b) { (void)m; CHECK(b == 0xB0D1); nbody++; return 0; }
int func_004CEA18(void) { CHECK(0); return 0; }
int func_00588BE4(uint32_t p) { (void)p; return 77; }
static void peg(void) {
    uint32_t self = mem(), item = mem(), model = mem(), list = mem(), at = mem();
    DAT_0027c8e0 = mem(); U(DAT_0027c8e0, 0) = w(lowalloc(0x3E000)); DAT_0027c918 = mem(); U(DAT_0027c918, 0) = 77; DAT_0027c91c = mem();
    U(self, 0x624) = 1; U(self, 0x628) = item; U(self, 0x478) = 1; U(self, 0x480) = list; U(list, 0) = at; vec(at, 4, 1, 20, 3); F(self, 0x620) = 1;
    U(item, 4) = model; U(item, 0x10) = 0xB0D1;
    const float t0 = 0.975f;
    const struct step t[] = {{0, t0, 0.195f, 0}, {2.975f, t0, 2.575f, 0}, {0.9375f, t0, t0, 1}, {1, t0, t0, 1}, {t0, t0, t0, 1},
                             {1.125f, t0, 1.025f, 0}, {1.075f, t0, t0, 1}, {0.875f, t0, t0, 1}, {NAN, t0, NAN, 1}};
    for (int i = 0; i < COUNT(t); i++) {
        B(item, 0) = 1; F(item, 0x24) = t[i].v; nstate = nbody = 0;
        func_0027C590(self);
        float got = F(item, 0x24);
        CASE(i, isnan(t[i].want) ? isnan(got) : fabsf(got - t[i].want) <= 1e-6f);
        CASE(i, B(item, 0) == 1 + t[i].arrived && nstate == t[i].arrived && nbody == t[i].arrived && same(F(model, 0x9C), 20 - got));
    }
}

/* ---- 0029FBDC: how fast the shadow of a Wallmaster follows (+0x8FC), three ways */
WORD(DAT_0029ff04, 0); WORD(DAT_0029ff08, 0x3F800000); WORD(DAT_0029ff0c, 0x41800000); WORD(DAT_0029ff10, 0x3D4CCCCD); uint32_t DAT_0029ff14;
WORD(DAT_0029ff18, 0x3D800000); WORD(DAT_0029ff1c, 0x41000000); WORD(DAT_0029ff20, 0x3C23D70A); WORD(DAT_002a0290, 0x3DCCCCCD);
WORD(DAT_002a0294, 0x3F4CCCCD); WORD(DAT_002a02a0, 0x3DCCCCCD); WORD(DAT_002a02a4, 0x3F666666); WORD(DAT_002a02a8, 0x3E800000);
WORD(DAT_002a02ac, 0x3ECCCCCD); WORD(DAT_002a02b0, 0x15555555); WORD(DAT_002a02b4, 0xB60B60); WORD(DAT_002a02b8, 0x3CF5C28F);
WORD(DAT_002a02bc, 0x3D75C28F); WORD(DAT_002a02c0, 0x3E4CCCCD); WORD(DAT_002a02c4, 0x3AD1B717); WORD(DAT_002a0480, 0x3D8F5C28);
WORD(DAT_002a0484, 0x3D75C28F); WORD(DAT_002a0488, 0x3A51B717); WORD(DAT_002a048c, 0x3F400000); WORD(iRam002a0298, 0); WORD(iRam002a029c, 0x3F666666);
static float follow, shade[3]; static uint32_t shade_of; static int nshade, nturned;
int func_001512B4(uint32_t o, float *at) { shade_of = o; memcpy(shade, at, 12); nshade++; return 0; }
int func_00291EB8(void) { CHECK(0); return 0; }
int func_002A11DC(void) { CHECK(0); return 0; }
int func_00392E48(void) { CHECK(0); return 0; }
int func_004905E0(void) { CHECK(0); return 0; }
int func_004D838C(uint32_t p, float *to, float a, float b, float s) { (void)p; (void)to; (void)a; (void)b; follow = s; return 0; }
int func_004F8738(void) { CHECK(0); return 0; }
int func_004FABDC(void) { CHECK(0); return 0; }
int func_0051D2F4(uint32_t p, int to, int a, int b, float s) { (void)p; (void)to; (void)a; (void)b; (void)s; nturned++; return 0; }
int func_00521078(uint32_t p) { (void)p; return 0; }
int func_0052108C(void) { CHECK(0); return 0; }
int func_0053F7A8(void) { CHECK(0); return 0; }
int func_00556E64(void) { CHECK(0); return 0; }
int func_0058A4BC(void) { CHECK(0); return 0; }
int func_00661FE4(void) { CHECK(0); return 0; }
static void shadow(void) {
    uint32_t self = mem(); DAT_0029ff14 = mem();
    const float a = 0.0008f, b = 0.2f, c = 0.0016f, ta = 0.06f, tb = 0.03f, tc = 0.2f;
    const struct { struct step s; int way; } t[] = {
        {{0, ta, a, 0}, 0}, {{0.125f, ta, 0.125f - a, 0}, 0}, {{ta - 0.0004f, ta, ta, 1}, 0}, {{ta + 0.0004f, ta, ta, 1}, 0}, {{ta, ta, ta, 1}, 0},
        {{-1, tb, -1 + b, 0}, 1}, {{1, tb, 1 - b, 0}, 1}, {{0, tb, tb, 1}, 1}, {{0.0625f, tb, tb, 1}, 1}, {{NAN, tb, NAN, 1}, 1},
        {{0, tc, c, 0}, 2}, {{0.5f, tc, 0.5f - c, 0}, 2}, {{tc, tc, tc, 1}, 2}};
    for (int i = 0; i < COUNT(t); i++) {
        U(self, 0x914) = t[i].way == 0 ? 10 : 0; U(self, 0x910) = 0;          /* a count still running, state 1, any other */
        H(self, 0x90A) = t[i].way == 1 ? 1 : 2; F(self, 0x3D4) = 50; F(self, 0xC) = 0; F(self, 0x8FC) = t[i].s.v;
        func_0029FBDC(self, 0, 0, 0);
        CASE(i, same(F(self, 0x8FC), t[i].s.want) && same(follow, t[i].s.want));
    }
    CHECK(nshade == 0 && nturned == 0);
    /* its place: where it is, at the hand's height, but not above +0x8F4 + (1 - 0.75 * how far the hand has come) * 16 */
    static const struct { uint32_t n, all; float hand, height; } at[] = {
        {0, 8, 50, 18}, {0, 8, 17, 17}, {4, 8, 50, 12}, {4, 8, 12, 12}, {4, 8, 11, 11}, {8, 8, 50, 6}, {8, 8, 5, 5}, {0, 0, 50, 18}};
    U(self, 0x95C) = 0x99; F(self, 0x960) = 11; F(self, 0x968) = 13; F(self, 0x8F4) = 2; H(self, 0x90A) = 2;
    for (int i = 0; i < COUNT(at); i++) {
        U(self, 0x910) = at[i].n; U(self, 0x914) = at[i].all; F(self, 0x918) = 0.125f; F(self, 0x3D4) = at[i].hand; F(self, 0x964) = 99;
        func_0029FBDC(self, 0, 0, 0);
        CASE(i, nshade == i + 1 && shade_of == 0x99 && shade[0] == 11 && shade[1] == at[i].height && shade[2] == 13);
        CASE(i, F(self, 0x964) == at[i].hand);
    }
}

int main(void) {
    line_up(); to_wall(); fire(); jelly(); effects(); lava(); bat(); triforce(); shop(); peg(); shadow();
    if (fails) printf("approach_test: %d checks failed\n", fails); else printf("approach_test: ok\n");
    return fails != 0;
}
