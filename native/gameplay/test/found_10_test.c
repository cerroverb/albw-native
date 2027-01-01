/* Checks for corrections of BOOT_LOG 250 (converted texts beside the game's code), expected values from the EU disassembly. In all of
 * them a called function finds something else in a local than the game has there:
 *   00525BE0 a thing at the hookshot's hook, no nearer to Link than the limit; its height stays (EU 525D60 str r4, [sp, #0x1c]).
 *   004FC244 the sound of a hit by fire: kind 1, or 1 in the byte that 004F5390 has just written (EU 4FC3F4..4FC40C).
 *   00269640 EnemyJewelRock turns to Link: the angle is made of a copy of all three words (EU 26984C stm sp, {r0, r1, r2}).
 *   002D7168 Link lifts the crossed swords: SE_PL_EVENT_CROSS_SWORD_UP (EU 2D807C add r0, pc, #0x98).
 *   0028DD64 does the first animation begin again? The byte alone, not the last byte of a stack address (EU 28DF14 bic, #0xff).
 *   003D5AD0 the function of a letter gets the place of its node (EU 3D5C58 mov r1, sp).
 *   002D3CD4 the warning for little energy, compared with a sign (EU 2D3F2C cmp ; 2D3F34 bgt).
 * poison() (poison.h) makes a lost argument a known wrong value. On -m64 the texts go through tools/ptr32.py --native, as
 * tools/link64.sh does it, and run on a stack below 4 GiB. */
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
#define S(a) ((const char *)(uintptr_t)(a))
static uint32_t mem(void) { return w(lowalloc(0x2000)); }
static int near_(float a, float b) { return fabsf(a - b) < 1e-4f; }
#define NEVER(f) int f(void) { CHECK(!"called: " #f); return 0; }

/* ---- the game's little functions */
int func_00115C54(float *o, float *a, float *b) { float r[3] = {a[0] + b[0], a[1] + b[1], a[2] + b[2]}; memcpy(o, r, 12); poison(); return 0; }
int func_00115C70(float *o, float *a, float *b) { float r[3] = {a[0] - b[0], a[1] - b[1], a[2] - b[2]}; memcpy(o, r, 12); poison(); return 0; }
int func_0068A3EC(float *v, float len) {
    float n = len / sqrtf(v[0] * v[0] + v[1] * v[1] + v[2] * v[2]); v[0] *= n; v[1] *= n; v[2] *= n; poison(); return 1;
}
float func_00115154(float *s, float *c, uint32_t angle) { CHECK(angle == 0x40000000); *s = 1; *c = 0; poison(); return 1; }
NEVER(func_00100174) NEVER(func_0052FBA0)

/* ---- a thing at the hook */
uint32_t func_00525BE0(uint32_t hook, float *place, float limit);
float DAT_00525d88 = 0.8f, DAT_00525d8c = 0.01f, DAT_00525d90 = -0.14f, DAT_00525d94 = 0;
uint32_t DAT_00525d98, DAT_00525d9c, DAT_00525da0, DAT_00525da4, DAT_00525da8;
static void carried(void) {
    static uint32_t link_; static float at[3] = {10, 1, 20};
    uint32_t hook = mem(), l = mem(); link_ = l; DAT_00525da0 = w(&link_); U(l, 0x1C) = w(at);
    B(hook, 0x4A0) = 1; U(hook, 0x3E8) = 0x40000000;
    for (int i = 0; i < 3; i++) {   /* the hook 1, 3 and 9 before Link and 2.5 above him; the thing is 0.8 further and 0.14 lower */
        float d = i == 0 ? 1 : i == 1 ? 3 : 9, *p = (float *)lowalloc(12);
        F(hook, 0x4CC) = at[0] + d; F(hook, 0x4D0) = at[1] + 2.5f; F(hook, 0x4D4) = at[2]; poison();
        CASE(i, func_00525BE0(hook, p, 5) == 1);
        CASE(i, near_(p[0], at[0] + (d + 0.8f < 5 ? 5 : d + 0.8f)) && near_(p[1], at[1] + 2.36f) && near_(p[2], at[2]));
    }
}

/* ---- an enemy is hurt */
uint32_t func_004FC244(uint32_t self, uint32_t hit, int frames, uint32_t a, int b);
static float s012[3]; float *albw_s012_get(void) { return s012; }
uint32_t DAT_004fc4b0, DAT_004fc4b4, DAT_004fc4bc = 0x6F5988, DAT_004fc4d0; float DAT_004fc4b8 = 1;
char s_SE_EN_DAMAGE_004fc4c0[] = "SE_EN_DAMAGE", s_SE_EN_DAMAGE_FIRE_004fc4d4[] = "SE_EN_DAMAGE_FIRE";
static const char *sound; static uint32_t enemy;
int func_004FB4FC(uint32_t s, uint32_t hit) { CHECK(s == enemy && hit); poison(); return 0; }
float func_004FA174(void) { poison(); return 0; }
int func_002AC2D4(uint32_t x) { (void)x; poison(); return 0; }
int func_002AFA70(uint32_t x, uint32_t info, int a, int b) { CHECK(info && a == 1 && b == 0); (void)x; poison(); return 0; }
int func_004F5494(uint32_t info) { memset((void *)(uintptr_t)info, 0, 0x44); B(info, 0x24) = 0x1F; poison(); return (int)info; }
int func_004F5390(uint32_t info, uint32_t hit, uint32_t dir, uint8_t n, uint32_t p, float y) {   /* EU 4F5368..4F5378 */
    (void)dir; (void)n; (void)p; (void)y; B(info, 0x25) = B(hit, 0x23); B(info, 0x24) = B(hit, 0x21); poison(); return (int)info;
}
int func_0014DBF4(uint32_t s, uint32_t name, uint32_t info, int z) {
    CHECK(s == enemy && U(name, 0) == 0x6F5988 && info && z == 0); sound = S(U(name, 4)); poison(); return 0;
}
static void hurt(void) {
    static float zero[3]; DAT_004fc4b4 = w(zero);
    for (int i = 0; i < 3 * 3; i++) {
        uint32_t hit = mem(); enemy = mem(); sound = ""; U(enemy, 0x43C) = mem(); U(enemy, 0x510) = mem();
        B(hit, 0x21) = (uint8_t)(1 + i % 3); B(hit, 0x23) = (uint8_t)(i / 3); H(hit, 0x30) = 4; poison();
        func_004FC244(enemy, hit, 12, 1, 0);
        CASE(i, !strcmp(sound, i % 3 == 0 || i / 3 == 1 ? "SE_EN_DAMAGE_FIRE" : "SE_EN_DAMAGE"));
        CASE(i, U(enemy, 0x65C) == 12 && U(enemy, 0x668) == 12);
    }
}

/* ---- a rock looks for Link */
uint32_t func_00269640(uint32_t self, uint32_t kind, uint32_t hit);
uint32_t DAT_00269950 = 0x8CC, DAT_00269954, DAT_00269958, DAT_0026995c = 0x42100000;
static float link_at[3], rock_at[3]; static int state;
uint32_t func_00520FC0(void) { poison(); return w(link_at); }
int func_0068C690(float *v) {
    CHECK(near_(v[0], link_at[0] - rock_at[0]) && near_(v[1], link_at[1] - rock_at[1]) && near_(v[2], link_at[2] - rock_at[2]));
    int a = v[0] == 0 && v[2] == 0 ? 0x40000000 : (int)(atan2(v[0], v[2]) / 3.14159265358979 * 2147483647.0); poison(); return a;
}
int func_0058E2B8(int *a) { int x = *a; poison(); return x < 0 ? -x : x; }
uint64_t func_0058A474(uint32_t s, uint32_t percent) { CHECK(s == enemy && percent == 0x32); poison(); return 1; }
int func_00660718(uint32_t machine, uint8_t to) { CHECK(machine == enemy + 0x8C8); state = to; poison(); return 0; }
NEVER(func_003C33F0) NEVER(func_0053A900)
static void rock(void) {
    static uint32_t game; uint32_t limits = mem(), g = mem(); game = g; DAT_00269954 = w(&game); DAT_00269958 = limits; U(limits, 0x64) = 0x18000000;
    for (int i = 0; i < 4; i++) {   /* Link in front of it, behind it, to its right, in front but far away */
        static const float X[] = {0.5f, 0.5f, 3, 0}, Z[] = {3, -3, 0.5f, 9};
        enemy = mem(); state = -1; H(enemy, 0x508) = 5; U(enemy, 0xB28) = 1; B(enemy, 0xBA6) = 1; B(enemy, 0xBA7) = 1; U(enemy, 0x9A8) = 1;
        U(enemy, 0x43C) = mem(); U(enemy, 0x510) = mem();
        rock_at[0] = 7; rock_at[1] = 2; rock_at[2] = -4; memcpy((void *)(uintptr_t)(enemy + 0x3D0), rock_at, 12);
        link_at[0] = 7 + X[i]; link_at[1] = 2.5f; link_at[2] = -4 + Z[i]; poison();
        CASE(i, func_00269640(enemy, 3, mem()) == 0 && state == (i ? -1 : 8) && U(enemy, 0x9A8) == (i ? 0u : 1u));
    }
}

/* ---- the crossed swords */
uint32_t func_002D7168(uint32_t self, uint32_t request, uint32_t a, uint32_t b);
uint32_t _DAT_002d74d4 = 0x3F800000, DAT_002d74f4, DAT_002d7ac8, DAT_002d7acc, DAT_002d7ad0, DAT_002d7ad4, DAT_002d7ad8, DAT_002d7adc;
uint32_t DAT_002d7ae0;
uint32_t DAT_002d74f0 = 0x6F5988, DAT_002d7ae4, DAT_002d7aec, DAT_002d8038, DAT_002d803c, DAT_002d8040, DAT_002d8044, DAT_002d8048, DAT_002d804c;
uint32_t DAT_002d8050, _DAT_002d8054, DAT_002d8070, DAT_002d8074; float DAT_002d7510, DAT_002d7ae8, DAT_002d8078;
char s_SE_PL_EVENT_SWORD_UP_002d74f8[] = "a", s_SE_PL_EVENT_SWORD_UP_AFTER_TRIFO_002d7a88[] = "b", s_TriForceGetPose_002d7ab8[] = "c";
char s_TriForceGet_002d7aac[] = "d", s__SE_PL_EVENT_TRIFORCE_UP_002d74d7[] = "@e", s__SE_S_WARP_HOLE_SAGE_IN_002d8057[] = "@f";
static uint32_t anims, sounds; static int nanim, pose;
uint32_t func_0028D580(uint32_t a, int id, uint8_t x, uint8_t y, uint32_t blend) {
    CHECK(a == anims + (nanim ? 0x5C : 0x3C) && id == 0x89 && x == 1 && y == 1 && blend == 6); nanim++; poison(); return 0;
}
int func_004EA104(uint32_t s, uint32_t name, int z) { CHECK(s == 0x55 && U(name, 0) == 0x6F5988 && z == 0); sound = S(U(name, 4)); poison(); return 0; }
int func_0028C8EC(uint32_t a, int p) { CHECK(a == anims); pose = p; poison(); return 0; }
NEVER(func_00115D70) NEVER(func_0019C330) NEVER(func_001DC3C4) NEVER(func_001DC844) NEVER(func_001DE2B0) NEVER(func_001DE330)
NEVER(func_002904EC) NEVER(func_002919DC) NEVER(func_00297298) NEVER(func_002FD11C) NEVER(func_003879AC) NEVER(func_004A1B9C)
NEVER(func_004EB178) NEVER(func_0053EE20) NEVER(func_005469FC) NEVER(func_00581B9C) NEVER(func_00582250)
static void swords(void) {
    uint32_t self = mem(), request = mem(); anims = mem(); U(self, 0x4C) = anims; H(request, 2) = 0x8E; H(request, 8) = 0x89;
    sounds = 0x55; DAT_002d74f4 = w(&sounds); sound = ""; poison(); func_002D7168(self, request, 0, 0);
    CHECK(!strcmp(sound, "SE_PL_EVENT_CROSS_SWORD_UP") && nanim == 2 && pose == 3 && F(anims, 0x100) == 1 && H(self, 0x124) == 0x89);
}

/* ---- Link's first animation */
uint32_t func_0028DD64(uint32_t self, uint32_t a, uint32_t model, int upper);
uint8_t DAT_0028df88[16], DAT_0028df98[16]; float DAT_0028dfc0 = 0, DAT_0028dfc8 = -1; uint32_t DAT_0028dfc4 = 0x3F800000;
uint32_t DAT_0028dfa8 = 0x6F5988, DAT_0028dfac, DAT_0028dfb0, DAT_0028dfb4, DAT_0028dfb8, DAT_0028dfbc;
static int again, nasked;
int func_0010BAB4(uint32_t n) { CHECK(n == 0xA8); poison(); return 0; }
int func_0016A2A4(uint32_t p, uint32_t i, uint32_t res) { CHECK(p == 0 && res == 0x100 + i); poison(); return 0; }
int func_0016A02C(uint32_t p, int a, int b, int c) { CHECK(p == 0 && a == 0x20 && b == 0x80 && c == 0); poison(); return 0; }
int func_00584D1C(uint32_t model, uint32_t p, uint32_t names) { CHECK(model && p == 0 && names == 0x77); poison(); return 0; }
int func_0016898C(uint32_t p, uint32_t request) {
    uint32_t one = U(request, 8);
    CHECK(p == 0 && U(request, 0) == 1 && U(request, 4) == 3 && U(one, 0) == 0 && F(one, 4) == 2 && F(one, 0xC) == 30);
    again = B(one, 0x14); nasked++; poison(); return 0;
}
int func_00168E9C(uint32_t p, uint32_t model, uint32_t z) { CHECK(p == 0 && model && z == 0); poison(); return 0; }
NEVER(func_0016A2FC) NEVER(func_00564A78)
static __attribute__((noinline)) void begin(int deep, uint32_t self, uint32_t model) {
    volatile char room[24 * deep + 24]; room[0] = 1; func_0028DD64(self, 0, model, 0); room[1] = 1;   /* the frame at many places of the stack */
}
static void animation(void) {
    static uint32_t manager; uint32_t m = mem(), list = mem(), table = mem(), model = mem();
    manager = m; DAT_0028dfac = w(&manager); U(m, 0x10) = list;
    for (uint32_t i = 0; i < 0xB0; i++) U(list, 0x110 + 4 * i) = 0x100 + i;
    DAT_0028dfb8 = 0x77; DAT_0028dfbc = table; F(table, 0x10) = 2; F(table, 0x14) = 30;
    for (int i = 0; i < 24; i++) {
        B(table, 8) = (uint8_t)(i & 1); again = -1; nasked = 0; begin(i, mem(), model); CASE(i, again == (i & 1) && nasked == 1);
    }
}

/* ---- letters of a regular expression */
int func_003D5AD0(uint32_t self, uint32_t memory, uint32_t text, uint32_t n);
uint32_t DAT_003d5d14; static uint32_t parser, node; static int nstar, nletter;
uint32_t func_003DA498(uint32_t memory, int n) { CHECK(memory == 0x66 && n == 1); node = mem(); poison(); return node; }
static int is_place(uint32_t p) { return p > 0x10000 && p != POISON && U(p, 0) == node; }
int func_003D6330(uint32_t s, uint32_t place) { CHECK(s == parser && is_place(place)); nletter++; U(s, 0x10)++; poison(); return 0; }
static int star(uint32_t s, uint32_t place) { CASE(1, s == parser && is_place(place)); nstar++; U(s, 0x10)++; poison(); return 0; }
static void letters(void) {
    static uint16_t text[] = {0x3042, '*', '?', 0x3044}; uint32_t first = mem(), table = mem();
    parser = mem(); U(parser, 0) = first; DAT_003d5d14 = table + 0x100;
    U(table, '*' * 8) = w((void *)star); U(table, '?' * 8) = w((void *)star); poison();
    CHECK(func_003D5AD0(parser, 0x66, w(text), 4) == 0 && nstar == 2 && nletter == 2 && B(node, 8) == 0x12 && U(parser, 0) == node);
}

/* ---- little energy left */
int func_002D3CD4(uint32_t gauge, uint32_t request, int empty, int stop);
uint32_t DAT_002d3fa4, DAT_002d3fb0 = 0x6F5988, DAT_002d3ff4 = 0x3E99999A, _DAT_002d3ff8 = 0x3DCCCCCD, _DAT_002d3fb8 = 0x3DCCCCCD;
float DAT_002d3fa8 = 1, DAT_002d3fac = 0, DAT_002d3fb4 = 3.4028235e38f, DAT_002d3fe8 = 15, DAT_002d3fec = 10, DAT_002d3ff0 = 60;
char s_SE_S_MAGIC_RECOVER_002d3fd4[] = "R", s_SE_S_MAGIC_WARNING_002d4014[] = "SE_S_MAGIC_WARNING", s__SE_S_MAGIC_RECOVER_FIN_002d3fbb[] = "@RF";
char s__SE_S_MAGIC_WARNING_FAST_002d3ffb[] = "@SE_S_MAGIC_WARNING_FAST", s_cf_002d3fbb[] = "@RF", s_cf_002d3ffb[] = "@SE_S_MAGIC_WARNING_FAST";
int func_00587F74(uint32_t s, uint32_t name, int z) { CHECK(s == 0x55 && U(name, 0) == 0x6F5988 && z == 0); sound = S(U(name, 4)); poison(); return 0; }
NEVER(func_00587B50)
static void energy(void) {
    static const float LEFT[] = {900, 300, 200, 100, 80, 1, 0, -1, -25};
    static uint32_t player = 0x55; DAT_002d3fa4 = w(&player);
    for (int i = 0; i < 9 * 3; i++) {
        uint32_t gauge = mem(), request = mem(); int n = i % 3 == 0 ? 0 : i % 3 == 1 ? 8 : 3; float f = LEFT[i / 3] / 900;
        F(gauge, 0x10) = LEFT[i / 3]; U(gauge, 0x18) = (uint32_t)n; B(gauge, 0x38) = 1; B(request, 1) = 1; sound = ""; poison();
        CASE(i, func_002D3CD4(gauge, request, 0, 0) == 0 && U(gauge, 0x18) == (uint32_t)n + 1);
        CASE(i, !strcmp(sound, f <= 0.1f ? n % 8 ? "" : "SE_S_MAGIC_WARNING_FAST" : f <= 0.3f && n % 16 == 0 ? "SE_S_MAGIC_WARNING" : ""));
    }
}

static void *run_all(void *x) { carried(); hurt(); rock(); swords(); animation(); letters(); energy(); return x; }
int main(void) {
    setvbuf(stdout, NULL, _IONBF, 0);
#if defined(__x86_64__)
    pthread_attr_t a; pthread_t t; pthread_attr_init(&a); pthread_attr_setstack(&a, lowalloc(1 << 20), 1 << 20);
    if (pthread_create(&t, &a, run_all, NULL)) return 2;
    pthread_join(t, NULL);
#else
    run_all(NULL);
#endif
    if (!fails) printf("found_10: ok\n");
    return fails != 0;
}
