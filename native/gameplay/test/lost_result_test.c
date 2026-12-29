/* Checks for the other converted texts that dropped the result of a call (BOOT_LOG 241; the first ones are in
 * lost_value_test.c). The ARM hands it on in s0 or r0, the texts went on with an unset local:
 *   00590570 acosf: the square root (00601AA0), so every angle under 60 degrees was 0 and every one over 120 was 180
 *   00587970 .. 00587EB4, the six starts of a menu sound: its pan (00588004)
 *   0034D780, the wall camera: its distance (00554D78, whose text returned nothing)
 *   0050E4E8, 0050ECC8, Yuga before his fights: the frame of his animation (00583BC8)
 * Expected values from the EU disassembly (00590548, 00587948.., 0034D758, 00554D50, 0050E4C0, 0050ECA0). */
#include <math.h>
#include <pthread.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include "lowmem.h"

static int fails;
#define CHECK(c) do { if (!(c)) { printf("FAIL %s:%d %s\n", __FILE__, __LINE__, #c); fails++; } } while (0)
static uint32_t w(const void *p) { return (uint32_t)(uintptr_t)p; }
#define F(o, off) (*(float *)(uintptr_t)((o) + (off)))
#define U(o, off) (*(uint32_t *)(uintptr_t)((o) + (off)))
#define S(o, off) (*(int16_t *)(uintptr_t)((o) + (off)))
#define B(o, off) (*(uint8_t *)(uintptr_t)((o) + (off)))
static uint32_t mem(void) { return w(lowalloc(0x1000)); }

/* ---- 00590570: acosf, with its own constants (EU 0059063C) */
float func_00590570(float x);
uint32_t DAT_0059063c = 0, DAT_00590640 = 0x3FC90FDB, DAT_00590644 = 0x3F800000, DAT_00590648 = 0x3F000000;
uint32_t DAT_0059064c = 0x40490000, DAT_00590650 = 0x3A7DAA22, DAT_00590654 = 0xC0000000, DAT_00590658 = 0x3FC90000;
uint32_t DAT_0059065c = 0x39FDAA22, DAT_00590660 = 0x3D1CFE24, DAT_00590664 = 0x3CD88AC7, DAT_00590668 = 0x3D38671E;
uint32_t DAT_0059066c = 0x3D99931B, DAT_00590670 = 0x3E2AAAAF;
static int err;
int func_00100986(uint32_t e) { err = (int)e; return 0; }
uint32_t func_00601AA0(uint32_t bits) { float x; memcpy(&x, &bits, 4); x = sqrtf(x); memcpy(&bits, &x, 4); return bits; }
static void angles(void) {
    for (int i = -1000; i <= 1000; i++) {
        float x = (float)i / 1000, a = func_00590570(x);
        if (!(fabsf(a - acosf(x)) <= 5e-7f)) { printf("FAIL acos(%g) = %g, not %g\n", x, a, acosf(x)); fails++; i += 199; }
    }
    CHECK(err == 0 && isnan(func_00590570(1.5f)) && err == 1);
}

/* ---- the menu sounds */
uint32_t func_00587970(uint32_t p, uint32_t label, uint32_t pane, uint32_t handle);
uint32_t func_00587A78(uint32_t p, uint32_t id, uint32_t pane, uint32_t handle);
uint32_t func_00587BE0(uint32_t p, uint32_t label, uint32_t pane, uint32_t handle);
uint32_t func_00587CE8(uint32_t p, uint32_t label, uint32_t pos, uint32_t handle);
uint32_t func_00587DDC(uint32_t p, uint32_t id, uint32_t pane, uint32_t handle);
uint32_t func_00587EB4(uint32_t p, uint32_t id, uint32_t pos, uint32_t handle);
static uint32_t self, pos, handle;
static float pan; static int nset;
static uint32_t terminate(uint32_t p) { (void)p; return 0; }                  /* SafeString's virtual at +8 */
int func_0010A464(uint32_t p) { (void)p; return 0; }
int func_0025B874(uint32_t p) { (void)p; return 0; }
int func_0025B6A8(uint32_t h, uint32_t v) { CHECK(h == handle && v == 0x700); return 0; }
int func_0025BAE4(uint32_t p, uint32_t id) { CHECK(p == 0x40404 && id == 5); return 0x700; }
int func_0025BE98(uint32_t p, uint32_t id) { CHECK(p == 0x40404 && id == 5); return 0x700; }
int func_005697E0(uint32_t p, uint32_t id, uint32_t *out) { CHECK(p == 0x900 && id == 5); out[0] = 4; return 1; }
int func_0056D3E4(uint32_t p, uint32_t s) { CHECK(p == 0x900 && s == 0x5EA); return 5; }
int func_0057F260(uint32_t p) { CHECK(p == 0x140140); return 0x900; }
float func_00588004(uint32_t p, uint32_t at) { CHECK(p == self && at == pos); return -0.375f; }
int func_0025B810(uint32_t h, uint32_t ms, float x) { CHECK(h == handle && ms == 0); pan = x; nset++; return 0; }
static void menu_sounds(void) {
    uint32_t engine = mem(), label = mem(), vt = mem(), holder = mem(), node = mem(), obj = mem();
    self = mem(); pos = mem(); handle = mem();
    U(self, 0x24) = engine; U(engine, 0x140) = 0x140140; U(self, 0x40) = 0x40404;
    U(label, 0) = vt; U(vt, 8) = w((const void *)(uintptr_t)terminate); U(label, 4) = 0x5EA;
    U(holder, 0x1C) = node; U(node, 0) = obj; U(obj, 0x10) = pos;             /* a pane, as four of them take it */
    for (int i = 0; i < 6; i++) {
        pan = 77; nset = 0;
        uint32_t r = i == 0 ? func_00587970(self, label, holder, handle) : i == 1 ? func_00587A78(self, 5, holder, handle)
                   : i == 2 ? func_00587BE0(self, label, holder, handle) : i == 3 ? func_00587CE8(self, label, pos, handle)
                   : i == 4 ? func_00587DDC(self, 5, holder, handle) : func_00587EB4(self, 5, pos, handle);
        CHECK(r == 1 && nset == 1 && pan == -0.375f);
    }
    nset = 0;                                                                 /* no pane: nothing to set */
    CHECK(func_00587970(self, label, 0, handle) == 1 && func_00587DDC(self, 5, 0, handle) == 1 && nset == 0);
}

/* ---- the wall camera */
float func_00554D78(uint32_t p);
uint32_t func_0034D780(uint32_t cam, float *view, uint32_t in);
uint32_t DAT_00554d90 = 0x29E, DAT_00554d94;                                  /* offset of the kind; the table (rows of 0x14) */
uint32_t DAT_0034db7c, DAT_0034db8c, DAT_0034db9c, DAT_0034dc60;              /* pointers */
uint32_t DAT_0034db80 = 0x4B360B61, DAT_0034db84 = 0, DAT_0034db88 = 0x29E, DAT_0034db90 = 0x33B40000, DAT_0034db94 = 0x7F49F49F,
         DAT_0034db98 = 0xBF800000;
static uint32_t link, other, cam; static float dist[4]; static int nview, nyaw;
uint64_t func_00114608(uint32_t a, uint32_t b) { (void)a; (void)b; return 0x1111; }
int func_00115C70(float *o, float *a, float *b) { for (int i = 0; i < 3; i++) o[i] = a[i] - b[i]; return 0; }
int func_0029F948(uint32_t p, int a, int b) { (void)p; (void)a; (void)b; return 0; }
int func_0031E300(int p) { (void)p; return 0; }
int func_0034DC88(uint32_t p, float *a, int b) { (void)a; (void)b; CHECK(p == cam); return 0; }
int func_0036FA1C(uint32_t p, uint32_t a) { (void)p; (void)a; return 0; }
int func_004904CC(float x, float z) { (void)x; (void)z; return nyaw++ == 2 ? 0x7FFFFFF0 : 0x100; }     /* 180 degrees apart */
void func_0051D0B0(uint32_t p, uint32_t a, uint32_t b, float c) { (void)p; (void)a; (void)b; (void)c; }
int func_0052E440(uint32_t p) { CHECK(p == 0x700001); return (int)link; }
int func_00581C5C(uint32_t p) { CHECK(p == 0x700002); return (int)other; }
int func_0058E2B8(int *p) { return *p < 0 ? -*p : *p; }
int func_0066FA50(uint32_t p, float *v, uint32_t in, uint32_t only_look, float d) {
    (void)v; (void)in;
    CHECK(p == cam && only_look == 1 && nview < 4);
    dist[nview++ & 3] = d;
    return 0;                                                                 /* not free: tries the other way round */
}
static void wall_camera(void) {
    uint32_t in = mem(), wall = mem(), row = mem(), rail = mem(), far = mem(), to = mem(), kind = mem();
    cam = mem(); link = mem(); other = mem();
    /* 00554D78 takes the camera part at +0x98; its +0x1C is the object that says which wall it is */
    DAT_00554d94 = row; F(row, 4) = 9.5f; U(cam, 0x98 + 0x1C) = kind; U(kind, 0x94) = far; F(far, 0x18) = 12.5f;
    S(kind, 0x29E) = 0;  CHECK(func_00554D78(cam + 0x98) == 9.5f);            /* the first row of the table */
    S(kind, 0x29E) = 1;  CHECK(func_00554D78(cam + 0x98) == 12.5f);
    S(kind, 0x29E) = -1; CHECK(func_00554D78(cam + 0x98) == 12.5f);
    U(to, 0) = 0x700001; U(to, 4) = 0x10; U(to, 8) = 0x700002; U(to, 0xC) = 0x100;
    DAT_0034db7c = to; DAT_0034db8c = to + 4; DAT_0034db9c = to + 8; DAT_0034dc60 = to + 0xC;
    B(cam, 0x20) = 1; S(cam, 0x29E) = -1; U(cam, 0x94) = rail; U(in, 0x20) = wall; F(other, 0x3C4) = 100;
    static float view[6];
    float *v = lowalloc(sizeof view);
    v[4] = 3; F(link, 0) = 1; F(link, 4) = 2;
    func_0034D780(cam, v, in);
    CHECK(nview == 2 && dist[0] == 12.5f && dist[1] == 12.5f);                /* both looks at the camera's distance */
    CHECK(v[3] == 0 && v[4] == 3 && v[5] == 0);                               /* and the view as it was */
}

/* ---- Yuga */
uint32_t func_0050E4E8(uint32_t p);
void func_0050ECC8(uint32_t p, uint32_t a, uint32_t b, uint32_t c);
uint32_t DAT_0050e58c, DAT_0050eeb8, DAT_0050eebc, DAT_0050eec0 = 0x3DBC0;
static uint32_t npc; static float frame; static int nframe, nboss;
int func_00639328(uint32_t p) { CHECK(p == npc); return 0; }
int func_00588BF0(uint32_t p, uint32_t i) { CHECK(p == npc && i == 0); return 0; }
float func_00583BC8(uint32_t p) { CHECK(p == npc); return 41.5f; }
int func_00160398(float f) { frame = f; nframe++; return 1; }
int func_004BC7BC(uint32_t p) { CHECK(p == npc); nboss++; return 0; }
#define NEVER(name) int name(void) { CHECK(0); return 0; }
NEVER(func_001212EC) NEVER(func_0015C580) NEVER(func_0015C274) NEVER(func_004BCAE0) NEVER(func_005841A8) NEVER(func_0050F444)
NEVER(func_0052FBA0) NEVER(func_00687E28) NEVER(func_002CF114)
static void yuga(void) {
    uint32_t to = mem(), scene = mem();
    npc = mem(); U(to, 0) = scene; DAT_0050e58c = to; DAT_0050eeb8 = DAT_0050eebc = to;
    for (int i = 0; i < 3; i++) {
        frame = -1; nframe = nboss = 0;
        U(npc, 0xA10) = 9;                                                    /* its state: 0050E4E8 sets it in the first case only */
        if (i < 2) { S(npc, 0x2E) = (int16_t)(i + 1); func_0050E4E8(npc); }
        else { U(npc, 0xA10) = 3; func_0050ECC8(npc, 0, 0, 0); }
        CHECK(nframe == 1 && nboss == 1 && frame == 41.5f);
        CHECK(U(npc, 0xA10) == (i == 1 ? 9 : 4));
    }
}

static void *all(void *arg) {
    int n = 0;
    angles(); printf("  acosf: %d failures\n", fails - n); n = fails;
    menu_sounds(); printf("  menu sounds: %d\n", fails - n); n = fails;
    wall_camera(); printf("  wall camera: %d\n", fails - n); n = fails;
    yuga(); printf("  Yuga: %d\n", fails - n);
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
    printf("lost_result_test: %s (%d failures)\n", fails ? "FAILED" : "ok", fails);
    return fails != 0;
}
