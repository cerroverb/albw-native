/* The weight of a point that an actor gives the camera to look at (BOOT_LOG 249).
 * 001E8440 (camera, point, weight) and 001E8500 (.., distance) take the weight as a whole number in r2. The converted texts of the
 * two and of what they call name it "float param_3" and only move or compare its bits; 002E11AC keeps the largest of the frame at
 * +0x1C of the camera's focus and 002E15CC reads it as a count: the focus moves by count * 0.05 of the rest per frame, at most all of
 * it (EU 002E15E0 ldr r0, [r4, #0x1c] ; 002E1608 vcvt.f32.u32 ; 002E160C vmul by 0.05 ; 002E161C vmovhs, at most 1). Ten callers
 * wrote the number itself, and C made a float of it: 1 became 0x3F800000, a count above a thousand million.
 * What each caller passes, from the EU disassembly:
 *   0021EF8C EnemySandBoss      0021F010 mov r2, #1      0021F024 bl 001E8440   (x, y + 4.5, z)
 *   00267404 EnemyJewelRock     00267490 mov r2, #1      002674A0 bl 001E8440   half way between it and Link
 *   002A2A34 EnemyHagureBoss    002A2A90 mov r2, #1      002A2A9C bl 001E8440   its place + a constant
 *   0034B340 TagCameraAdjuster  0034B3F8 mov r2, #1      0034B408 bl 001E8440   its place, +8
 *   0032D154 EnemyBlackShueyes  0032D4A4 mov r2, #1      0032D4AC bl 001E8440   its place, +0x3D0
 *   0015B77C EnemyMedium        0015B854 mov r2, #1      0015B860 bl 001E8500   (hit x, y, hit z), 5
 *   002E8400 EnemyMediumGanon   002E85E8 mov r2, #0xa    002E85F4 bl 001E8500   its focus, +0xBFC, 5
 *                               002E881C mov r2, #0x64   002E8828 bl 001E8500   its focus + a constant, 5
 *   00224658 EnemyTogegoma      00224674 mov r2, #1      00224684 bl 001E8440   its place, +0x3D0 (matched C++: right on i386 only)
 *   00328634, 00328730, 00328738 the end of a fight with Shadow Link: 00328668 and 00328794 mov r2, #0x64,
 *                               the place, +0x94C, of the actor that 005845D8 gives
 * The stand-ins for 001E8440 and 001E8500 look at the word and let the port's 002E15CC do one frame with it: 0.05, 0.5 or all of
 * the rest. With the old texts the word is wrong in all eleven calls, and the step in those of 1 and 10. On -m64 the files go
 * through tools/ptr32.py --native, as tools/link64.sh does it, and run on a stack below 4 GiB. */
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
static uint32_t point(float x, float y, float z) { uint32_t m = mem(); F(m, 0) = x; F(m, 4) = y; F(m, 8) = z; return m; }
static void put(uint32_t at, float x, float y, float z) { F(at, 0) = x; F(at, 4) = y; F(at, 8) = z; }
#define NEVER(name) int name(void) { CHECK(!"called"); return 0; }
#define QUIET(name) int name(void) { poison(); return 0; }

/* ---- the camera */
float DAT_002e18b8 = 1, DAT_002e18bc = 3.40282347e+38f, DAT_002e18c0 = 0, DAT_002e18c4 = 0.05f, DAT_002e18c8 = 0.005f, DAT_002e18cc = -3.40282347e+38f;
float DAT_002e18d4 = 0.5f, DAT_002e18d8 = 1.5f, DAT_002e18dc = 5; uint32_t DAT_002e18d0;
void func_002E15CC(float *focus, float *at, float *dist, int run, int done, int cut, float a, float b, float c);
static struct { uint32_t cam, weight; float at[3], dist, step; int n; } got;
static void look(uint32_t cam, const float *at, float weight, float dist) {
    float *focus = lowalloc(0x40), *eye = lowalloc(0x10);
    got.n++; got.cam = cam; got.dist = dist; memcpy(got.at, at, 12); memcpy(&got.weight, &weight, 4);
    memcpy(focus, at, 12); memcpy(focus + 3, at, 12); memcpy(focus + 7, &weight, 4); focus[8] = dist;         /* as 002E11AC does */
    func_002E15CC(focus, eye, eye + 3, 1, 1, 0, 0, 0, 0);
    got.step = focus[6]; CHECK(focus[7] == 0);
    poison();
}
int func_001E8440(uint32_t cam, float *at, float weight) { look(cam, at, weight, 3); return 0; }
int func_001E8500(uint32_t cam, float *at, float weight, float dist) { look(cam, at, weight, dist); return 0; }
static uint32_t cam, scene;
static void gave(const char *who, uint32_t weight, float step, float x, float y, float z, float dist) {
    int ok = got.n == 1 && got.cam == cam && got.weight == weight && got.step == step && got.dist == dist && got.at[0] == x && got.at[1] == y && got.at[2] == z;
    if (!ok) {
        printf("FAIL %s: %d calls, weight 0x%X (0x%X wanted), step %g (%g), distance %g (%g), at %g %g %g (%g %g %g)\n", who, got.n, got.weight, weight,
               got.step, step, got.dist, dist, got.at[0], got.at[1], got.at[2], x, y, z);
        fails++;
    }
    memset(&got, 0, sizeof got); poison();
}
static void nothing(void) { CHECK(got.n == 0); memset(&got, 0, sizeof got); poison(); }

/* ---- what the actors share */
static uint32_t link_, base_self; static int nbase, demo;
uint32_t func_00520FC0(void) { poison(); return link_; }
int func_00556E64(uint32_t p) { CHECK(p); poison(); return demo; }
/* (the texts hand on r2 and r3 as well, whatever they hold; the callers in the game do not set them) */
int func_004F68AC(uint32_t self, uint32_t a, uint32_t b, float *c) { (void)b; (void)c; base_self = self; CHECK(a == 7); nbase++; poison(); return 0x4F; }
#define BASE(self) do { CHECK(nbase == 1 && base_self == (self)); nbase = 0; poison(); } while (0)

uint32_t func_0021EF8C(uint32_t self, uint32_t a, uint32_t b, float *c);
uint32_t DAT_0021f054 = 0x8C4, DAT_0021f058, DAT_0021f05c; float DAT_0021f060 = 4.5f;
static void sand(void) {
    uint32_t self = mem(); put(self + 0x3D0, 1, 2, 3); F(self, 0xC) = 10; B(self, 0xAFD) = 1;
    DAT_0021f058 = word(mem()); DAT_0021f05c = word(scene);
    for (int state = 0; state < 6; state++) {                                  /* 0, 2, 3 and 4 end before the base class's step */
        B(self, 0x8C4) = (uint8_t)state; poison();
        uint32_t r = func_0021EF8C(self, 7, 8, NULL);
        if (state == 1 || state == 5) { CHECK(r == 0x4F); BASE(self); gave("0021EF8C", 1, 0.05f, 1, 14.5f, 3, 3); }
        else { CHECK(nbase == 0); nothing(); }                                 /* (the state is left in r0, nobody reads it) */
    }
    demo = 1; poison(); func_0021EF8C(self, 7, 8, NULL); demo = 0; BASE(self); nothing();
}

uint32_t func_00267404(uint32_t self, uint32_t a, uint32_t b, float *c);
float DAT_002674b8 = 0.5f; uint32_t DAT_002674bc;
static void jewel(void) {
    uint32_t self = mem(); put(self + 0x3D0, 1, 2, 3); DAT_002674bc = word(scene);
    for (int state = 0xE; state < 0x16; state++) {
        B(self, 0x8CC) = (uint8_t)state; poison(); func_00267404(self, 7, 8, NULL); BASE(self);
        if (state == 0xF || state == 0x11 || state == 0x12 || state == 0x14) nothing(); else gave("00267404", 1, 0.05f, 10.5f, 16, 21.5f, 3);
    }
}

void func_00224658(uint32_t self, uint32_t a);
uint32_t data_00708998[1]; static int nlast;
int func_0014E138(uint32_t self, uint32_t a) { CHECK(self && a == 7); nlast++; poison(); return 0; }
static void togegoma(void) {
    uint32_t self = mem(); put(self + 0x3D0, 1, 2, 3); data_00708998[0] = scene; nlast = 0;
    poison(); func_00224658(self, 7); nothing();
    B(self, 0x46C) = 1; poison(); func_00224658(self, 7); gave("00224658", 1, 0.05f, 1, 2, 3, 3); CHECK(nlast == 2);
}

uint32_t func_002A2A34(uint32_t self, uint32_t a, uint32_t b, float *c);
uint32_t DAT_002a2ab4, DAT_002a2ab8, DAT_002a2abc;
static void hagure(void) {
    uint32_t self = mem(); put(self + 0x3D0, 1, 2, 3); DAT_002a2ab4 = word(mem()); DAT_002a2ab8 = word(scene); DAT_002a2abc = point(0.5f, 1.5f, 2.5f);
    for (int state = 0; state < 0x13; state++) {
        B(self, 0x9E4) = (uint8_t)state; poison(); func_002A2A34(self, 7, 8, NULL); BASE(self);
        if (state == 0 || state == 0xE || state == 0xF || state == 0x12) nothing(); else gave("002A2A34", 1, 0.05f, 1.5f, 3.5f, 5.5f, 3);
    }
}

/* ---- the end of a fight with Shadow Link */
void func_00328634(uint32_t self); void func_00328730(uint32_t owner); void func_00328738(uint32_t self);
uint32_t DAT_003286e0, DAT_003286e4, DAT_003286ec = 0, DAT_003286f0, DAT_003286f4, DAT_00328868, DAT_0032886c, DAT_00328870, DAT_00328874, DAT_00328878;
float DAT_003286e8 = -1;
static uint32_t fighter; static int nset, nmove;
uint32_t func_005845D8(uint32_t fight) { CHECK(fight == 0x77); poison(); return fighter; }
int func_00120FBC(uint32_t c, uint32_t *rail, uint32_t from, uint32_t to, int a, int b, float *v) { CHECK(c == cam && rail && from == DAT_003286f4 && to == DAT_003286f0 && !a && !b && v[0] == -1 && v[1] == 0 && v[2] == -1); nset++; poison(); return 0; }
QUIET(func_002E1B70) QUIET(func_004ED740)
static int move(uint32_t rail, float *at, uint32_t *m, uint32_t up) {
    CHECK(rail && at[0] == 4 && at[1] == 5 && at[2] == 6 && up == 0x5555); nmove++;
    static const uint32_t C[] = {0xE8, 0x1A4, 0x1A8, 0xE4, 0x198, 0x19C, 0x1A0};                               /* the camera's axes; the rest is a constant */
    for (int i = 0; i < 11; i++) CHECK(m[i] == (i < 7 ? 0xC000 + C[i] : 0xD000 + (uint32_t)i * 4));
    poison(); return 0;
}
static void shadow(void) {
    uint32_t self = mem(), owner = mem(), rail = mem(), vt = mem(), target = mem();
    fighter = mem(); put(fighter + 0x94C, 7, 8, 9); DAT_003286e0 = DAT_0032886c = word(0x77); DAT_003286e4 = DAT_00328868 = word(scene); DAT_003286f0 = mem(); DAT_003286f4 = mem();
    func_00328634(self); CHECK(nset == 1); gave("00328634", 100, 1, 7, 8, 9, 3);
    U(owner, 0x2F0) = self; U(self, 0x10) = rail; U(rail, 0) = vt; U(vt, 0x3C) = w(move); U(target, 0x1C) = point(4, 0, 6); DAT_00328870 = word(target); DAT_00328878 = 0x5555;
    DAT_00328874 = mem(); for (uint32_t o = 0; o < 0x2C; o += 4) U(DAT_00328874, o) = 0xD000 + o;
    for (uint32_t o = 0xE4; o < 0x1C0; o += 4) U(cam, o) = 0xC000 + o;
    F(cam, 0x1C0) = 5;
    for (int k = 0; k < 2; k++) {
        U(self, 0x18) = 0; U(self, 0x28) = 2; B(self, 0x2C) = 0; nmove = 0;
        for (uint32_t frame = 0; frame < 3; frame++) {                          /* the second frame ends the wait and starts the way back */
            F(fighter, 0x94C) = 7 + (float)frame; poison();
            if (k) func_00328738(self); else func_00328730(owner);
            CHECK(U(self, 0x18) == frame + 1 && B(self, 0x2C) == (frame > 0) && nmove == (frame > 0));
            if (frame) nothing(); else gave(k ? "00328738" : "00328730", 100, 1, 7, 8, 9, 3);
        }
    }
}

/* ---- EnemyBlackShueyes */
void func_0032D154(uint32_t self);
uint32_t DAT_0032d500, DAT_0032d504, DAT_0032d510, DAT_0032d518, DAT_0032d51c, DAT_0032d520, DAT_0032d528, DAT_0032d52c = 0x508; float DAT_0032d508 = 0.2f, DAT_0032d50c = 1, DAT_0032d514 = 0.5f, DAT_0032d524 = 0.4f;
static uint32_t shueyes; static int nstate;
static int state_step(uint32_t self) { CHECK(self == shueyes); nstate++; poison(); return 0; }
int func_004F70A8(uint32_t self) { CHECK(self == shueyes); poison(); return 1; }
QUIET(func_00329078) QUIET(func_0032A0A8) QUIET(func_0032A210) QUIET(func_0032BD84) QUIET(func_004F48F0) QUIET(func_004F5588) QUIET(func_004F5BD8) QUIET(func_004F9458) QUIET(func_0051D2F4)
NEVER(func_00352210) NEVER(func_004D80A4) NEVER(func_004F8998) NEVER(func_0051E84C) NEVER(func_00665670)
static void black(void) {
    uint32_t self = shueyes = mem(), states = mem(); put(self + 0x3D0, 1, 2, 3); DAT_0032d500 = mem(); DAT_0032d528 = word(scene);
    U(self, 0xBC4) = states; U(self, 0xBBC) = self;
    for (int state = 0; state < 2; state++) {                                  /* no camera in state 0 */
        U(states, state * 8) = w(state_step); B(self, 0xBAC) = (uint8_t)state; H(self, 0x508) = 5; U(self, 0xC78) = 5; B(self, 0x859) = 9; nstate = 0; poison();
        func_0032D154(self); CHECK(nstate == 1 && B(self, 0x859) == 1);
        if (state) gave("0032D154", 1, 0.05f, 1, 2, 3, 3); else nothing();
    }
}

/* ---- TagCameraAdjuster */
uint32_t func_0034B340(uint32_t self, uint32_t a);
uint32_t DAT_0034b41c, DAT_0034b420, DAT_0034b424 = 0x1100, DAT_0034b428, DAT_0034b42c = 0x423, DAT_0034b430;
static uint32_t watched;
static int is_a(uint32_t self, uint32_t type) { CHECK(self == watched && type == DAT_0034b424); poison(); return 1; }
uint32_t func_0052FBA0(uint32_t list, uint32_t id) { (void)list; CHECK(id == 0x99 || id == 0); poison(); return id ? watched : 0; }
NEVER(func_00100174)
int func_004ECEFC(uint32_t self) { base_self = self; nbase++; poison(); return 0; }
static void adjuster(void) {
    uint32_t self = mem(), vt = mem(); put(self + 8, 1, 2, 3); DAT_0034b41c = word(mem()); DAT_0034b420 = word(1); DAT_0034b430 = word(scene);
    watched = mem(); U(watched, 0) = vt; U(vt, 0) = w(is_a); U(self, 0x320) = 0x99;
    func_0034B340(self, 7); BASE(self); gave("0034B340, always", 1, 0.05f, 1, 2, 3, 3);
    B(self, 0x325) = 1; func_0034B340(self, 7); BASE(self); nothing();
    B(self, 0x324) = 1; func_0034B340(self, 7); BASE(self); nothing();          /* the actor it watches is not in its state */
    B(watched, 0x423) = 2; func_0034B340(self, 7); BASE(self); CHECK(B(self, 0x326) == 2 && B(self, 0x327) == 1); gave("0034B340, watching", 1, 0.05f, 1, 2, 3, 3);
}

/* ---- EnemyMedium */
uint32_t func_0015B77C(uint32_t self, uint32_t a, uint32_t b, float *c);
uint32_t DAT_0015b878, DAT_0015b87c; float DAT_0015b880 = 5;
static float s012[3];
float *albw_s012_get(void) { return s012; }
int func_00520FD4(void) { poison(); return demo; }
int func_0068C690(float *v) { CHECK(v); poison(); return 0x1234; }
float func_0054F774(uint32_t out, uint32_t from, uint32_t angle, uint32_t hit) { CHECK(out == from && angle == 0x1234 && hit == 0); s012[2] = 13; poison(); return 11; }
static void medium(void) {
    uint32_t self = mem(); F(self, 0xC) = 12; H(self, 0x508) = 1; B(self, 0x8C0) = 1; H(self, 0x2E) = 0x100; DAT_0015b878 = word(scene); DAT_0015b87c = word(mem());
    func_0015B77C(self, 7, 8, NULL); BASE(self); gave("0015B77C", 1, 0.05f, 11, 12, 13, 5);
    H(self, 0x508) = 0; func_0015B77C(self, 7, 8, NULL); BASE(self); nothing();
}

/* ---- EnemyMediumGanon */
uint32_t func_002E8400(uint32_t self, uint32_t a, float *b, float *c);
uint32_t uRam002e870c, DAT_002e86ec, DAT_002e86f0, DAT_002e86f4, DAT_002e86fc = 0x3E000000, DAT_002e8700 = 0x40A00000, DAT_002e8704, DAT_002e8844 = 0x508, DAT_002e8848;
float DAT_002e86e8 = 1, DAT_002e86f8 = 0.5f, DAT_002e8708 = 0, DAT_002e8710 = 0, DAT_002e8714 = 0.35f;
QUIET(func_0052FD14) QUIET(func_004ED678) QUIET(func_004ED714)
NEVER(func_004CE804) NEVER(func_004CF478) NEVER(func_00522DDC) NEVER(func_0028F7B8) NEVER(func_00556AF8)
int func_0068A560(float *out, float *a, float *b, float t) { CHECK(a[0] == 20 && b[0] == 1 && t == 1); out[0] = 31; out[1] = 32; out[2] = 33; poison(); return 0; }
int func_004D838C(float *v, float *to, float a, float b, float c) { CHECK(a == 0.125f && b == 0 && c == 0.5f); memcpy(v, to, 12); poison(); return 0; }
static void ganon(void) {
    uint32_t self = mem(); put(self + 0x3D0, 1, 2, 3); put(self + 0xDDC, 1, 2, 3); H(self, 0x508) = 1; F(self, 0xB90) = 1;
    DAT_002e86ec = word(mem()); DAT_002e86f0 = word(scene); DAT_002e86f4 = word(0); DAT_002e8704 = word(mem()); DAT_002e8848 = point(0.25f, 0.5f, 0.75f);
    func_002E8400(self, 7, NULL, NULL); BASE(self); gave("002E8400, +0xE0C clear", 100, 1, 31.25f, 32.5f, 33.75f, 5);
    B(self, 0xE0C) = 1; func_002E8400(self, 7, NULL, NULL); BASE(self); gave("002E8400, +0xE0C set", 10, 0.5f, 31, 32, 33, 5);
}

static void *all(void *arg) {
    static const struct { const char *name; void (*run)(void); } T[] = {{"EnemySandBoss", sand}, {"EnemyJewelRock", jewel}, {"EnemyHagureBoss", hagure}, {"EnemyTogegoma", togegoma}, {"Shadow Link", shadow},
        {"EnemyBlackShueyes", black}, {"TagCameraAdjuster", adjuster}, {"EnemyMedium", medium}, {"EnemyMediumGanon", ganon}};
    DAT_002e18d0 = mem(); cam = mem(); scene = mem(); U(scene, 0x18) = cam; link_ = point(20, 30, 40); memset(&got, 0, sizeof got);
    for (unsigned i = 0; i < sizeof T / sizeof *T; i++) { int k = fails; T[i].run(); printf("  %s: %d failures\n", T[i].name, fails - k); fflush(stdout); }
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
    printf("camera_focus_test: %s (%d failures)\n", fails ? "FAILED" : "ok", fails);
    return fails != 0;
}
