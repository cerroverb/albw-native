/* Checks for corrections of BOOT_LOG 250 (converted texts beside the game's code), expected values from the EU disassembly:
 *   00346E10 Link with the hammer: the strike can be left once 12 frames or fewer of its motion are to come, compared as bits
 *            with a sign (EU 3476C4 cmp ; 3476C8 bgt, 3478AC cmp ; 3478B0 ble). In the text a number below 0 was above 12.
 *   0013FE38 a rolling rock touches a wall: a sound for a contact harder than 0.06 (EU 140090 cmp ; 140094 ble), the same.
 *   0014D8A4 a spring comes to rest: the root is a float (EU 14D978 vsqrt.f32 ; 14D97C vcmpe.f32), in the text it was a double.
 *   002E3DF4 the depth by which effects are drawn: the order of its additions (EU 2E3EF4..2E3F28).
 * poison() (poison.h) makes a lost result a known wrong value. On -m64 the texts go through tools/ptr32.py --native, as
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
#define B(o, off) (*(uint8_t *)(uintptr_t)((o) + (off)))
static uint32_t mem(void) { return w(lowalloc(0x2000)); }
#define NO(n) int func_##n(void) { CHECK(!"called " #n); return 0; }

/* ---- Link with the hammer */
uint32_t func_00346E10(uint32_t self, int state, int first);
uint32_t DAT_003471a8 = 0x3F99999A, DAT_003471ac = 0x3F666666, DAT_003471b0 = 0x3DA3D70A, DAT_003471b4, DAT_003471b8 = 0x3DCCCCCD,
    DAT_003471bc, DAT_003471c0 = 0x3F800000, DAT_003471c4 = 0x3F000000, DAT_003471c8, DAT_003471cc, DAT_003471d0, DAT_003471d4,
    DAT_003471d8, DAT_003471dc, DAT_003471e0, DAT_003471e4, DAT_00347524 = 0x41B00000, DAT_00347528, _DAT_0034752c, DAT_0034754c,
    DAT_00347568, DAT_0034756c, DAT_00347570, DAT_00347574, DAT_00347578, DAT_0034757c, DAT_00347580, DAT_0034790c, DAT_00347910,
    DAT_00347914, DAT_00347918, DAT_0034791c, _DAT_00347920 = 0x41400000;
char s_ASE_PL_Hammer_HIT_GROUND_Lv2_0034752f[1], s_SE_PL_Hammer_HIT_GROUND_00347550[1], s__ASE_S_NG_00347922[4];
NO(00110D44) NO(00114608) NO(001D9CA8) NO(0028D580) NO(0028D7A4) NO(002D3B54) NO(002D56A8) NO(002D5A38) NO(004356B4) NO(004A7620)
NO(004A9120) NO(004A9948) NO(004D8054) NO(004EA104) NO(004ED46C) NO(0051D2CC) NO(00546494) NO(005462CC) NO(0054CD88) NO(0054CFF4)
NO(005841A8) NO(00587F74) NO(0058E2B8)
static uint32_t link_, motion; static float total, now; static int ended, next;
int func_002D439C(uint32_t o, uint32_t v) { CHECK(o == 0x70 && v == link_ + 0x164); poison(); return 0; }
int func_0052E5E4(uint32_t o, int n) { CHECK(o == U(link_, 0x28) && n == 6); poison(); return 1; }
int func_002D55E8(uint32_t s) { CHECK(s == link_); poison(); return 0; }
int func_002D55D0(uint32_t s, uint32_t to) { CHECK(s == link_ && next == -1); next = (int)to; poison(); return 0; }
int func_0053EE40(uint32_t m, float at) { CHECK(m == motion + 0x5C && at == 22); poison(); return 0; }
int func_0053EDD8(uint32_t m) { CHECK(m == motion + 0x5C); poison(); return ended; }
static uint32_t which;
float func_0053EDC8(uint32_t m) { CHECK(m == motion + which); poison(); return total; }
float func_0053EE30(uint32_t m) { CHECK(m == motion + which); poison(); return now; }
static void hammer(void) {
    static const float NOW[] = {0, 10, 17.5f, 17.75f, 18, 25, 29.5f, 30, 30.25f, 31, 45};          /* of 30 */
    for (unsigned i = 0; i < 8 * sizeof NOW / sizeof *NOW; i++) {
        link_ = mem(); motion = mem(); uint32_t actor = mem(), pad = mem(); int strike = i & 1, moves = i >> 1 & 1;
        now = NOW[i / 8]; total = 30; ended = 0; next = -1; which = strike ? 0x5C : 0x3C;
        U(link_, 0x28) = mem(); U(link_, 0x2C) = mem(); U(link_, 0x30) = mem(); U(link_, 0x3C) = mem(); U(link_, 0x48) = pad;
        U(link_, 0x4C) = motion; U(link_, 0x50) = actor; U(link_, 0x70) = 0x70; B(actor, 0x4B9) = 1; B(actor, 0x324) = 1;
        F(pad, 0x24) = strike || moves ? 0.5f : 0; F(link_, 0x134) = 0.25f; U(link_, 0x144) = i >> 2 & 1 && !strike;
        poison(); func_00346E10(link_, strike ? 0x38 : 0x39, 1);
        int can = total - now <= 12 && !U(link_, 0x144);
        CASE(i, next == (can ? strike || moves : -1) && F(link_, 0x138) == 0.25f);
    }
}

/* ---- a rolling rock at a wall */
int func_0013FE38(uint32_t self, uint32_t contact);
uint32_t DAT_00140120, DAT_00140124, DAT_00140128, DAT_0014012c, DAT_00140130, DAT_00140134 = 0x3F800000, DAT_00140138 = 0x6F5988,
    DAT_0014013c = 0x3F34FDF4, DAT_00140140, DAT_00140144 = 0x3E428F5C, DAT_00140148, _DAT_0014015c = 0x40A00000,
    DAT_00140174 = 0x3DCCCCCD, _DAT_00140178 = 0x3D75C28F, DAT_00140190 = 0x41200000;
char s_SE_GoroIwa_LAND_0014014c[1], s__SE_IronBall_LAND_L_0014015f[4],
    s_u_SE_GoroIwa_HIT_WALL_0014017a[] = "u=SE_GoroIwa_HIT_WALL";
NO(00100174) NO(00150A84) NO(001BF70C) NO(00588BE4)
static uint32_t rock, contact, handle; static int sounds, louds; static float loud;
int func_0052FBA0(uint32_t m, uint32_t id) { CHECK(m == 0x1000 + 0x3DBBC && id == 0x28); poison(); return 0; }
int func_001507A8(uint32_t s, uint32_t c) { CHECK(s == rock && c == contact); poison(); return 1; }
int func_0052108C(uint32_t s) { CHECK(s == rock); poison(); return 0; }
int func_0010A464(uint32_t h) { handle = h; poison(); return (int)h; }
int func_0014DBF4(uint32_t s, uint32_t name, uint32_t v, uint32_t h) {
    CHECK(s == rock && !strcmp((char *)(uintptr_t)U(name, 4), "SE_GoroIwa_HIT_WALL") && v == contact + 0x10 && h == handle);
    sounds++; poison(); return 0;
}
int func_00539200(uint32_t h) { CHECK(h == handle); poison(); return 1; }
int func_0025B860(uint32_t h, int z, float v, float ten) {
    CHECK(h == handle && z == 0); (void)ten; loud = v; louds++; poison(); return 0;
}
int func_0025B874(uint32_t h) { CHECK(h == handle); poison(); return 0; }
static void wall(void) {
    static const float HARD[] = {0, 0.05f, 0.06f, 0.0625f, 0.09f, 0.1f, 3, -0.0f, -0.01f, -0.06f, -0.5f, -20};
    static uint32_t manager = 0x1000;
    DAT_00140120 = w(&manager);
    for (unsigned i = 0; i < 2 * sizeof HARD / sizeof *HARD; i++) {
        rock = mem(); contact = mem(); sounds = louds = 0; float h = HARD[i / 2]; int new_ = !(i & 1);
        U(contact, 0x28) = 0x28; U(contact, 0x20) = 0x10; F(contact, 8) = 0.05f; F(contact, 0x1C) = h;
        B(rock, 0x51D) = 1; B(rock, 0x522) = !new_; poison();
        CASE(i, func_0013FE38(rock, contact) == 1 && B(rock, 0x520) == 1);
        CASE(i, sounds == (new_ && h > 0.06f) && louds == sounds);
        if (sounds) CASE(i, loud == (h * 10 > 1 ? 1 : h * 10));
    }
}

/* ---- a spring */
int func_0014D8A4(uint32_t point, uint32_t target, float pull, float damp, float limit);
static void spring(void) {
    uint32_t p = mem(), t = mem();
    for (int i = 0; i < 400; i++) {
        float v = 0.01f + i * 0.0137f;                                         /* at the target with the speed v along one axis */
        for (int k = 0; k < 3; k++) { F(p, 4 * k) = F(t, 4 * k) = 0; F(p, 12 + 4 * k) = k == i % 3 ? v : 0; }
        volatile float square = v * v; float speed = sqrtf(square);
        CASE(i, func_0014D8A4(p, t, 0.5f, 1, v) == (speed < v) && F(p, 4 * (i % 3)) == v);
        F(p, 4 * (i % 3)) = 0; CASE(i, func_0014D8A4(p, t, 0.5f, 1, v * 1.01f) == 1);
        F(p, 4 * (i % 3)) = 0; CASE(i, func_0014D8A4(p, t, 0.5f, 1, v * 0.99f) == 0);
    }
}

/* ---- how deep an effect is */
void func_002E3DF4(uint32_t self);
uint32_t DAT_002e42ec, DAT_002e42f0, DAT_002e42f4, DAT_002e42f8, DAT_002e42fc;
static uint32_t system_, camera;
NO(003CC030) NO(003F8250)
int func_003F6FBC(uint32_t s) { CHECK(s == system_); poison(); return 0; }
int func_0051E6AC(uint32_t s) { CHECK(s == 0x99); poison(); return (int)camera; }
static void depth(void) {
    static uint32_t zero, cam = 0x99; uint32_t a = mem(), b = mem(), self = mem(), list = mem(), items = mem(), fx = mem();
    DAT_002e42ec = w(&zero); DAT_002e42f0 = w(&a); DAT_002e42f4 = w(&b); DAT_002e42f8 = w(&cam); system_ = mem(); camera = mem();
    U(self, 0x10) = system_; U(self, 0x94) = U(self, 0x98) = mem(); U(system_, 0x120) = fx;
    for (int i = 0; i < 12; i++) U(self, 0x34 + 8 * i) = list;
    U(list, 4) = 1; U(list, 8) = items;
    int other = 0;
    for (int i = 0; i < 300; i++) {
        float n[3] = {sinf(i * 0.7f), -0.6f + i * 0.0007f, cosf(i * 0.7f)}, d = 31.7f + i * 0.31f;
        float at[3] = {i * 0.173f, 2.3f - i * 0.013f, 17.7f - i * 0.119f};
        for (int k = 0; k < 3; k++) F(camera, 0x20 + 4 * k) = n[k];
        F(camera, 0x2C) = d; F(fx, 0x1A8) = at[0]; F(fx, 0x1B8) = at[1]; F(fx, 0x1C8) = at[2]; U(list, 0) = 0; poison();
        func_002E3DF4(self);
        volatile float yz = n[1] * at[1], z = n[2] * at[2], dx = n[0] * at[0], want, text;
        text = yz + z; text = text + d; text = text + dx;
        yz = yz + z; dx = d + dx; want = yz + dx; other += want != text;
        CASE(i, U(list, 0) == 1 && U(items, 0) == fx && F(items, 4) == want);
    }
    CHECK(other > 20);                                                         /* (the values tell the two orders apart) */
}

static void *run_all(void *x) { hammer(); wall(); spring(); depth(); return x; }
int main(void) {
    setvbuf(stdout, NULL, _IONBF, 0);
#if defined(__x86_64__)
    pthread_attr_t a; pthread_t t; pthread_attr_init(&a); pthread_attr_setstack(&a, lowalloc(1 << 20), 1 << 20);
    if (pthread_create(&t, &a, run_all, NULL)) return 2;
    pthread_join(t, NULL);
#else
    run_all(NULL);
#endif
    if (!fails) printf("found_12: ok\n");
    return fails != 0;
}
