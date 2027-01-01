/* Checks for what the converted texts did otherwise than the game (BOOT_LOG 250), expected values from the EU disassembly:
 *   the enemies' reactions, a byte minus a number compared without a sign (sub; cmp; bls / bhi); the texts compared an int:
 *   002AD0E4 does the enemy fall, here, into a hole, water, lava or quicksand? Only one that falls already is left out (EU 2AD0E0..2AD0E8).
 *   002ACD14 the end of a reaction: every state but the falls sets the speed (EU 2ACD20..2ACD2C); when the enemy falls, that is
 *            the answer (EU 2ACD68).
 *   002AC514 thrown up: the lava sound (and the high jump) only for an enemy that fell before (EU 2AC53C..2AC550, 2AC5F8..2AC63C).
 *   002AFEF0 a knock-back: the states 5..10 pass a 1 on to 002AD550, no other does (EU 2AFF28..2AFF3C, 2B0318..2B0324).
 *   a vector on the stack that the texts lost, whole or in part:
 *   00280BB8 a floor tile that rises or falls hands {0, height, 0} to 0014EEB8 (EU 280CF8..280D1C).
 *   0022C178 EnemyWirtBody: all three words of the place at +0x950 go to 001512B4 (EU 22C5C4..22C64C).
 * poison() (poison.h) makes what nobody wrote a known wrong value. On -m64 the texts go through tools/ptr32.py --native, as
 * tools/link64.sh does it, and run on a stack below 4 GiB. */
#include <math.h>
#include <pthread.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include "lowmem.h"
#include "poison.h"

static int fails;
#define CHECK(c) do { static int shown; if (!(c)) { if (!shown++) printf("FAIL %s:%d %s\n", __FILE__, __LINE__, #c); fails++; } } while (0)
static uint32_t w(const void *p) { return (uint32_t)(uintptr_t)p; }
#define F(o, off) (*(float *)(uintptr_t)((o) + (off)))
#define U(o, off) (*(uint32_t *)(uintptr_t)((o) + (off)))
#define H(o, off) (*(int16_t *)(uintptr_t)((o) + (off)))
#define B(o, off) (*(uint8_t *)(uintptr_t)((o) + (off)))
static uint32_t mem(void) { return w(lowalloc(0x2000)); }
static uint32_t word(uint32_t x) { uint32_t m = mem(); U(m, 0) = x; return m; }
static uint32_t vec(float x, float y, float z) { uint32_t m = mem(); F(m, 0) = x; F(m, 4) = y; F(m, 8) = z; return m; }
static int falls(int state) { return state >= 0x15 && state <= 0x1C; }

/* ---- the enemies' reactions: r (state +4, the one before +5, the enemy +0x34), e (the enemy) */
static uint32_t r, e, ground, reaction_end; static int state, nstate, nspeed, stun, nstun, jumps_high, own;
static const char *sound[2]; static int nsound;
int func_006624F4(uint32_t sm, uint32_t to) { CHECK(sm == r); state = to & 0xFF; nstate++; poison(); return 0; }
int func_002AB3E0(uint32_t sm) { CHECK(sm == r); reaction_end++; poison(); return 77; }
int func_004F5494(uint32_t p) { CHECK(p == r + 0xEC); poison(); return 0; }
int func_004FB0D8(uint32_t enemy, uint32_t speed) { CHECK(enemy == e && speed == r + 0x40); nspeed++; poison(); return 0; }
uint32_t func_002AB248(uint32_t at, uint32_t height, uint32_t q) {
    (void)q; CHECK(at != 0); if (height) F(height, 0) = 0.5f;
    poison(); return ground;
}
uint32_t func_00392E48(uint32_t at, int a, uint32_t height, uint32_t q) {
    (void)a; (void)q; CHECK(at && height); poison();
    return F(at, 0) > 5.5f ? ground : 4;                                                               /* the hole is on his right */
}
int func_004D80A4(uint32_t out, uint32_t a, float len) {
    F(out, 0) = len * (float)sin(a * (M_PI / 2147483648.0)); F(out, 8) = len * (float)cos(a * (M_PI / 2147483648.0)); poison(); return 0;
}
int func_00115D88(uint32_t out, uint32_t in, float n) { for (int i = 0; i < 12; i += 4) F(out, i) = F(in, i) / n; return 0; }
int func_00100174(uint32_t guard) { U(guard, 0) = 1; poison(); return 0; }
int func_004F5520(uint32_t p) { CHECK(p != 0); poison(); return 0; }
static int own_state(uint32_t enemy, int fall, uint32_t p) { CHECK(enemy == e && fall == 0x17 && p); poison(); return own; }
int func_002AD550(uint32_t sm, uint32_t n, int timer) { CHECK(sm == r && n == 40); stun = timer; nstun++; poison(); return 0; }
int func_002AE780(uint32_t sm) { CHECK(sm == r); poison(); return 0; }
int func_004F7D10(void) { poison(); return jumps_high; }
int func_00150A84(uint32_t enemy, uint32_t name, int a) {
    CHECK(enemy == e && a == 0); if (nsound < 2) sound[nsound] = (const char *)(uintptr_t)U(name, 4); nsound++; poison(); return 0;
}
int func_002ADFE4(uint32_t sm, int a, int b, int c, int d) { CHECK(sm == r && a == 11 && b == 1 && c == 1 && d == 1); poison(); return 0; }
int func_004FB2F0(uint32_t enemy, float x) { (void)x; CHECK(enemy == e); poison(); return 0; }
int func_004FC07C(uint32_t enemy, int a, uint32_t b, int c) { (void)a; (void)b; (void)c; CHECK(enemy == e); poison(); return 0; }
int func_004FABDC(uint32_t enemy, int a, uint32_t b, int c) { (void)a; (void)b; (void)c; CHECK(enemy == e); poison(); return 0; }
int func_004FA890(uint32_t enemy) { CHECK(enemy == e); poison(); return 0; }
int func_002AC858(uint32_t a, float b) { (void)a; (void)b; CHECK(0); return 0; }
int func_004FD0B4(uint32_t a) { (void)a; CHECK(0); return 0; }
int func_004FD268(uint32_t a) { (void)a; CHECK(0); return 0; }
int func_0051D0B0(uint32_t a, uint32_t b, uint32_t c, float d) { (void)a; (void)b; (void)c; (void)d; CHECK(0); return 0; }
int func_00521018(uint32_t a) { (void)a; CHECK(0); return 0; }

float DAT_002ad45c = 0, DAT_002ad47c = 0.81f, DAT_002ad480 = 0.6f;
uint32_t DAT_002ad460, DAT_002ad464, DAT_002ad468, DAT_002ad46c, DAT_002ad470, DAT_002ad474, DAT_002ad478 = 0x508, DAT_002ad484;
float DAT_002ac70c = 0.67f, DAT_002ac710 = 0.871f, DAT_002ac718 = 0, DAT_002ac71c = 0.028f, DAT_002ac720 = 2, DAT_002ac750 = 1 / 17.f;
uint32_t DAT_002ac714 = 0x3C888889, DAT_002ac724 = 0x44, DAT_002ac754 = 0x77D, DAT_002ac758 = 0x3DCCCCCD, _DAT_002ac758 = 0x3DCCCCCD;
char s_SE_EN_DAMAGE_FIRE_002ac73c[] = "fire", s_SE_EN_DAMAGE_LAVA_002ac728[] = "lava", s__SE_EN_FR_LAUNCH_002ac75b[] = "=launch";
float DAT_002b0360 = 0x1p-24f, DAT_002b0364 = 0, DAT_002b0368 = 1, DAT_002b0370 = 0.12f, DAT_002b037c = 0.028f, DAT_002b04c0 = 0.94f;
uint32_t DAT_002b036c, DAT_002b0374 = 0x35555520, DAT_002b0378, DAT_002b0380;

int func_002AD0E4(uint32_t sm, int a, uint32_t at, uint32_t q, int more);
int func_002ACD14(uint32_t sm, int may_fall, int again);
int func_002AC514(uint32_t sm);
int func_002AFEF0(uint32_t sm, uint32_t a, uint32_t b, int c, int d, float speed);
static void enemy(int now, int before) {
    r = mem(); e = mem(); U(r, 0x34) = e; B(r, 4) = now; B(r, 5) = before; H(e, 0x508) = 3; F(e, 0x4C4) = 1; F(e, 0x3D0) = 5; F(e, 0x3D8) = 7;
    U(e, 0) = mem(); U(U(e, 0), 0x5C) = w(own_state); state = -1; nstate = nspeed = nstun = nsound = reaction_end = 0;
}
static void reactions(void) {
    static const int FALL[4] = {0x15, 0x17, 0x19, 0x1B};
    DAT_002ad460 = word(1); DAT_002ad464 = mem(); DAT_002ad484 = vec(0, 0, 0);
    DAT_002b036c = mem(); DAT_002b0378 = word(mem()); DAT_002b0380 = vec(1, 1, 1);
    for (int s = 0; s < 0x21; s++) {
        for (ground = 0; ground < 5; ground++) {                                                      /* 4: it can stand here */
            enemy(s, 0); poison();
            int began = func_002AD0E4(r, 1, 0, 0, 0), want = !falls(s) && ground < 4;
            CHECK(began == want && nstate == want && (!want || state == FALL[ground]));
            CHECK(U(r, 0x1C0) == (want ? 0x3F000000u : 0) && F(r, 0x1B8) == 0);
            CHECK(!want || (fabsf(F(r, 0x1B4) - (ground == 1 ? 5.81f : 5.6f)) < 1e-3f && fabsf(F(r, 0x1BC) - 7) < 1e-3f));
        }
        for (int kind = 0; kind < 8; kind++) {                                                        /* the enemy's +0x7FC */
            enemy(s, 0); B(e, 0x7FC) = kind; U(r, 0x2C) = 1; poison();
            CHECK(func_002ACD14(r, 1, 1) == 77 && reaction_end == 1 && nstate == 0);
            CHECK(nspeed == ((kind == 0 || kind == 5) && !falls(s)));
        }
        for (ground = 0; ground < 5; ground += 4) {                                                   /* its time is over: it may fall */
            enemy(s, 0); poison();
            int fell = !falls(s) && ground == 0;
            CHECK(func_002ACD14(r, 1, 1) == (fell ? 1 : 77) && reaction_end == !fell && nstate == 1);  /* EU 2ACD68, 2ACDD4: 002AD0E4's answer */
        }
        for (jumps_high = 0; jumps_high < 2; jumps_high++) {
            enemy(0x1D, s); B(e, 0x77D) = 0xFF; H(r, 0x18C) = -1; poison();
            func_002AC514(r);
            CHECK(nsound == 2 && !strcmp(sound[0], falls(s) ? "lava" : "fire") && !strcmp(sound[1], "launch"));
            CHECK(F(r, 0x40) == (falls(s) && jumps_high ? 0.871f : 0.67f));
        }
        enemy(s, 0); B(r, 0x24) = 1; U(e, 0x59C) = 0x80000; poison();
        CHECK(func_002AFEF0(r, 0, 40, 0, 0, 1) == 77);
        CHECK(nstun == 1 && stun == (s >= 5 && s <= 10) && B(r, 0x24) == 2 && U(r, 0x2C) == 40);
    }
    ground = 1;
    for (own = 0; own < 0x40; own++) {                                                                /* EU 2AD4D0..2AD51C */
        enemy(0, 0); B(e, 0x7FC) = 5; poison();
        CHECK(func_002AD0E4(r, 1, 0, 0, 0) == falls(own) && nstate == falls(own) && (!nstate || state == own));
    }
}

/* ---- the floor tile */
int func_00280BB8(uint32_t self);
uint32_t DAT_00280d4c = 0x41C, DAT_00280d50 = 0, DAT_00280d54 = 0xDDF;
static uint32_t tile, body; static float height; static int nmove, nground, nsteps;
static int step(uint32_t self) { CHECK(self == tile); nsteps++; poison(); return 0; }
int func_00352210(uint32_t a, uint32_t b, float c) { (void)a; (void)b; (void)c; CHECK(0); return 0; }
float func_004D8AEC(uint32_t m, uint32_t a, uint32_t at) { (void)a; CHECK(m && at == tile + 0x3D0); poison(); return 0; }
int func_004CEAF0(uint32_t m) { CHECK(m == U(tile, 0x40C)); poison(); return 0; }
int func_004356B4(uint32_t o) { CHECK(o == body); nmove++; poison(); return 0; }
int func_0014EEB8(uint32_t self, uint32_t at, uint32_t kinds, float h) {
    CHECK(self == tile && kinds == 0xDDF && h == height);
    CHECK(F(at, 0) == 0); CHECK(F(at, 4) == height); CHECK(F(at, 8) == 0); nground++; poison(); return 0;
}
int func_0014E2A0(uint32_t self, uint32_t o, uint32_t at, uint32_t kinds, uint32_t a, int b) {
    CHECK(self == tile && o == body && at == tile + 0x474 && kinds == 0x1000 && a == 0 && b == 0); poison(); return 5;
}
static uint32_t light; static float place[3]; static int nlight;
int func_001512B4(uint32_t o, uint32_t at) {
    CHECK(o == light); for (int i = 0; i < 3; i++) place[i] = F(at, 4 * i);
    nlight++; poison(); return 1;
}
static void floor_tile(void) {
    for (int s = 0; s < 4; s++) {
        tile = mem(); body = mem(); light = U(tile, 0x414) = mem(); U(tile, 0x40C) = mem(); U(tile, 0x410) = body; height = F(body, 0x58) = 0.5f + s;
        U(tile, 0x42C) = tile; U(tile, 0x434) = mem(); U(U(tile, 0x434), 8 * s) = w(step); B(tile, 0x41C) = s;
        F(tile, 0x3D0) = 3; F(tile, 0x3E0) = 0.25f; nmove = nground = nsteps = nlight = 0; poison();
        CHECK(func_00280BB8(tile) == 5 && nsteps == 1 && nmove == 1 && nlight == 1 && nground == (s >= 2));
        CHECK(F(body, 4) == 3 && F(body, 8) == 0.25f && U(tile, 0x418) == 1);
    }
}

/* ---- EnemyWirtBody */
int func_0022C178(uint32_t self);
uint32_t DAT_0022c600, DAT_0022c604, DAT_0022c608, DAT_0022c610, DAT_0022c614, DAT_0022c618, DAT_0022c61c, DAT_0022c634,
    DAT_0022c638, DAT_0022c63c, DAT_0022c644, DAT_0022c738, DAT_0022c73c, DAT_0022c628 = 0x3A83126F, DAT_0022c740 = 0x3E4CCCCD, DAT_0022c744 = 0x3ECCCCCD;
float DAT_0022c60c = 0.6f, DAT_0022c620 = 0.1f, DAT_0022c624 = 0, DAT_0022c62c = 0.01f, DAT_0022c630 = -0.01f, DAT_0022c640 = 1;
static uint32_t wirt;
#define SELF(name) int name(uint32_t self) { CHECK(self == wirt); poison(); return 0; }
SELF(func_0022AE40) SELF(func_0022C748) SELF(func_004F48F0) SELF(func_004F5588) SELF(func_00521078)
int func_004F70A8(uint32_t self) { CHECK(self == wirt); poison(); return 1; }
int func_0022A698(uint32_t self, int a) { CHECK(self == wirt && a == 0); poison(); return 0; }
int func_004F5BD8(uint32_t self, uint32_t a, uint32_t b, uint32_t c) { (void)c; CHECK(self == wirt && !a && !b); poison(); return 0; }
int func_004F8998(uint32_t self, int a, uint32_t b) { CHECK(self == wirt && !a && !b); poison(); return 0; }
int func_004F8864(uint32_t self, uint32_t a, uint32_t b, float c) { CHECK(self == wirt && a == DAT_0022c63c && !b && c == 1); poison(); return 0; }
int func_004F88A0(uint32_t self, uint32_t a) { (void)a; CHECK(self == wirt); poison(); return 0; }
int func_004F8964(uint32_t a, int b, float c) { (void)a; (void)b; (void)c; CHECK(0); return 0; }
float func_004F944C(void) { CHECK(0); return 0; }
float func_0058A404(uint32_t self) { CHECK(self == wirt); poison(); return 1; }
int func_0065E8B8(uint32_t a, uint32_t b) { (void)a; (void)b; CHECK(0); return 0; }
int func_00168E9C(uint32_t a, uint32_t b, uint32_t c) { (void)a; (void)b; (void)c; CHECK(0); return 0; }
int func_00169A80(uint32_t a, uint32_t b, uint32_t c, uint32_t d) { (void)a; (void)b; (void)c; (void)d; CHECK(0); return 0; }
int func_002917A4(uint32_t a, uint32_t b, uint32_t c, float d) { (void)a; (void)b; (void)c; (void)d; CHECK(0); return 0; }
int func_00291A38(uint32_t a, uint32_t b, float c) { (void)a; (void)b; (void)c; CHECK(0); return 0; }
static void wirt_light(void) {
    uint32_t *V[] = {&DAT_0022c600, &DAT_0022c604, &DAT_0022c608, &DAT_0022c614, &DAT_0022c618, &DAT_0022c61c, &DAT_0022c63c};
    for (unsigned i = 0; i < sizeof V / sizeof *V; i++) *V[i] = vec(0, 0, 0);
    DAT_0022c634 = vec(1, 2, 3); DAT_0022c738 = vec(4, 5, 6); DAT_0022c638 = vec(0, 1, 0);
    DAT_0022c73c = vec(0, -1, 0); DAT_0022c644 = vec(0.5f, 0.25f, -0.5f);
    for (int i = 0; i < 4; i++) {                                                                     /* +0xD06: which size, +0xD09 */
        wirt = tile = mem(); light = U(wirt, 0xAB0) = mem(); U(wirt, 0x910) = wirt; U(wirt, 0x918) = mem(); U(U(wirt, 0x918), 0) = w(step);
        B(wirt, 0xD06) = i & 1; B(wirt, 0xD09) = i >> 1; F(wirt, 0x3D8) = 100; F(wirt, 0xCCC) = 200;
        F(wirt, 0x950) = 10; F(wirt, 0x954) = 20; F(wirt, 0x958) = 30; nlight = nsteps = 0; poison();
        func_0022C178(wirt);
        CHECK(nlight == 1 && nsteps == 1);
        CHECK(place[0] == 10.5f); CHECK(place[1] == 20.25f - (i & 1 ? 2 : 5)); CHECK(place[2] == 29.5f);
        CHECK(F(wirt, 0x454) == 200 && F(wirt, 0x46C) == 200 && F(wirt, 0x450) == (i >> 1 ? 1 : -1));
    }
}

static void *run_all(void *x) { reactions(); floor_tile(); wirt_light(); return x; }
int main(void) {
#if defined(__x86_64__)
    pthread_attr_t a; pthread_t t; pthread_attr_init(&a); pthread_attr_setstack(&a, lowalloc(1 << 20), 1 << 20);
    if (pthread_create(&t, &a, run_all, NULL)) return 2;
    pthread_join(t, NULL);
#else
    run_all(NULL);
#endif
    if (fails) printf("found_2: %d checks failed\n", fails); else printf("found_2: ok\n");
    return fails != 0;
}
