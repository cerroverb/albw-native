/* Checks for corrections of BOOT_LOG 250 (converted texts beside the game's code), expected values from the EU disassembly:
 *   0018E6CC the hookshot draws Link: the chain gets shorter on the ground, his height stays (EU 18E8C8 ldr r8 ; 18E8E0 str r8).
 *   002B6FCC Shadow Link carries something: its speed is multiplied by what the thing answers (EU 2B7344 blx r1 ; 2B7348 vmul.f32).
 *   0028D820 Link's next animation: the frame it begins with goes to 0010DBBC, too (EU 28DA50 vldr s17 ; 28DA74, 28DC74 vmov s0, s17).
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
#define FN(f) w((void *)(f))
#define F(o, off) (*(float *)(uintptr_t)((o) + (off)))
#define U(o, off) (*(uint32_t *)(uintptr_t)((o) + (off)))
#define H(o, off) (*(uint16_t *)(uintptr_t)((o) + (off)))
#define B(o, off) (*(uint8_t *)(uintptr_t)((o) + (off)))
static uint32_t mem(void) { return w(lowalloc(0x2000)); }
static uint32_t self, link_, other;
static void set(uint32_t p, float x, float y, float z) { F(p, 0) = x; F(p, 4) = y; F(p, 8) = z; }

/* ---- the hookshot draws Link */
int func_0018E6CC(uint32_t hook);
uint32_t DAT_0018e9c4 = 0x3F333333, DAT_0018e9c8 = 0x3ECCCCCD, DAT_0018e9d0, DAT_0018e9d4, DAT_0018e9e4 = 0x42800000;
float DAT_0018e9cc = 0, DAT_0018e9d8 = 10, DAT_0018e9dc = 1, DAT_0018e9e0 = 0.5f, DAT_0018e9e8 = 8, DAT_0018eaac = 0.8f;
static float move[3]; static int nmove, nshort;
int func_0052FE18(uint32_t thing, uint32_t out) { CHECK(thing == other); set(out, 0, 0, 0); poison(); return 0; }
int func_0018D524(uint32_t s) { CHECK(s == self); poison(); return 0; }
float func_00115154(float *sine, float *cosine, uint32_t angle) { CHECK(angle == 0); *sine = 0; *cosine = 1; poison(); return 0; }
int func_0068A3EC(float *v, float length) {
    CHECK(v[1] == 0 && length == 8);
    float k = length / sqrtf(v[0] * v[0] + v[2] * v[2]); v[0] *= k; v[2] *= k; nshort++; poison(); return 1;
}
int func_003413DC(uint32_t l, float *v, uint32_t zero) { CHECK(l == link_ && U(zero, 0) == 0); memcpy(move, v, 12); nmove++; poison(); return 0; }
int func_0053FA18(uint32_t l) { CHECK(l == link_); poison(); return 0; }
int func_00540198(uint32_t l) { CHECK(l == link_); poison(); return 0; }
int func_0053F930(uint32_t l) { CHECK(l == link_); poison(); return 1; }
int func_0018ECE8(uint32_t s, int a, int b) { (void)s; (void)a; (void)b; CHECK(!"another state"); return 0; }
int func_00659688(uint32_t p, int state) { (void)p; (void)state; CHECK(!"another state"); return 0; }
static void hookshot(void) {
    static const float FROM[][3] = {{0, 1, 20}, {0, 7, -16}, {12, -2, 16}, {0, 3, 5}, {4, 9, 0}};
    static const float TO[][3] = {{0, 1, 8}, {0, 7, -8}, {4.8f, -2, 6.4f}, {0, 3, 5}, {4, 9, 0}};
    DAT_0018e9d0 = mem(); DAT_0018e9d4 = mem(); link_ = mem(); U(DAT_0018e9d0, 0) = link_;
    for (int i = 0; i < 5; i++) {
        const float *a = FROM[i], *b = TO[i];
        self = mem(); other = mem(); U(self, 0x4FC) = other; F(self, 0x4F4) = 0.5f;
        set(self + 0x4C0, a[0], a[1], a[2]); set(self + 0x4CC, 0, 3, 0); nmove = nshort = 0; poison();
        CASE(i, func_0018E6CC(self) == 0 && nmove == 1 && nshort == (i < 3) && U(self, 0x518) == 1);
        CASE(i, fabsf(F(self, 0x4C0) - b[0]) < 1e-5f && F(self, 0x4C4) == a[1] && fabsf(F(self, 0x4C8) - b[2]) < 1e-5f);
        CASE(i, fabsf(move[0] - (b[0] - a[0])) < 1e-5f && move[1] == 0 && fabsf(move[2] - (b[2] - a[2])) < 1e-5f);
    }
}

/* ---- Shadow Link carries something */
int func_002B6FCC(uint32_t state);
float DAT_002b7454 = 0, DAT_002b7458 = 0.07f, DAT_002b745c = 1, DAT_002b7464 = 0.5f, DAT_002b7468 = 0.15f, DAT_002b746c = 0.113f, DAT_002b7470 = 20,
      DAT_002b7474 = 0.0452f, DAT_002b74dc = 0.015625f, DAT_002b74e0 = 0.05f;
uint32_t DAT_002b7460 = 0x1C71C71C, DAT_002b7478, DAT_002b747c, DAT_002b7480, DAT_002b7484, DAT_002b7488 = 0xBF800000;
static uint32_t shadow, thing; static int carries, right_kind, nspeed; static float speed;
int func_002B7AD0(uint32_t s) { CHECK(s == shadow); poison(); return 0; }
int func_002B66B0(uint32_t s) { CHECK(s == shadow); poison(); return 0; }
int func_004D80EC(uint32_t a, uint32_t b, int angle) { CHECK(a == shadow + 0x3D0 && b == shadow + 0xA08); poison(); return angle; }
int func_002B5638(uint32_t s, uint32_t angle) { CHECK(s == shadow && U(angle, 0) == 0x4000); poison(); return 0; }
int func_004D80A4(uint32_t out, uint32_t angle, float length) {
    CHECK(angle == 0x4000);
    if (out == shadow + 0x988) { speed = length; nspeed++; } else CHECK(length == DAT_002b7458);
    set(out, 0, 0, 0); poison(); return 0;
}
float func_00115DC8(float *v) { CHECK(!"no longer than 1"); return v[0]; }
float func_002B6294(uint32_t s) { CHECK(s == shadow); poison(); return 2; }
float func_002BA9A0(uint32_t s, float v) { CHECK(s == shadow); poison(); return v * 0.25f; }
int func_0051D2CC(uint32_t angle, int goal, float share) { (void)share; CHECK(goal == 0x4000 && angle >= shadow); poison(); return 0; }
int func_0051D2F4(uint32_t angle, int goal, int a, int b, float share) {
    (void)goal; CHECK(angle == shadow + 1000 && a == 0x71C71C7 && b == 0x1C71C71C && share == 0.5f); poison(); return 0;
}
int func_003840A0(uint32_t what, int which) {
    CHECK(what == shadow + 0x8C0 && (which == 0x59 || which == 0x58)); poison(); return which == 0x58 && carries;
}
int func_0052FBA0(uint32_t all, uint32_t id) { CHECK(all == 0x1003DBBC && id == 77); poison(); return (int)thing; }
static int is_a(uint32_t t, uint32_t kind) { CHECK(t == thing && kind == DAT_002b7480); poison(); return right_kind; }
static float slows(uint32_t t) { CHECK(t == thing); poison(); return 0.375f; }
int func_003838A8(uint32_t what, int which) { CHECK(what == shadow + 0x8C0 && which == 7); poison(); return 5; }
int func_00115DAC(uint32_t out, uint32_t a, uint32_t b, float share) {
    CHECK(out == shadow + 0x3DC && a == shadow + 0x988 && b == out && share == 0.984375f * F(shadow, 0xA58) + 0.015625f); poison(); return 0;
}
int func_0016898C(uint32_t a, uint32_t b) { (void)a; (void)b; CHECK(!"another animation"); return 0; }
uint32_t func_0058A7D4(void) { CHECK(!"another state"); return 0; }
int func_00111A64(uint32_t a) { (void)a; CHECK(!"another state"); return 0; }
int func_00100174(uint32_t a) { (void)a; CHECK(!"made already"); return 0; }
static void shadow_link(void) {
    DAT_002b7478 = mem(); U(DAT_002b7478, 0) = 0x10000000; DAT_002b747c = mem(); U(DAT_002b747c, 0) = 1; DAT_002b7480 = mem();
    thing = mem(); U(thing, 0) = mem(); U(U(thing, 0), 0) = FN(is_a); U(U(thing, 0), 0x60) = FN(slows);
    for (int i = 0; i < 12; i++) {
        int how = i % 3 + 1;                                                               /* how it goes: +0x936 */
        carries = i >= 3; right_kind = i < 9; self = mem(); shadow = mem(); U(self, 0x48) = shadow;
        H(shadow, 0xAFE) = 1; U(shadow, 1000) = U(shadow, 0xA1C) = 0x4000; F(shadow, 0xA34) = 0.5f; B(shadow, 0x936) = (uint8_t)how;
        U(shadow, 0x8DC) = mem(); U(shadow, 0x8E0) = mem(); U(U(shadow, 0x8DC), 0x14) = mem(); U(U(shadow, 0x8E0), 0x14) = mem();
        U(U(U(shadow, 0x8E0), 0x14), 0) = 5; U(shadow, 0x93C) = mem(); U(U(shadow, 0x93C), 0x5CC) = 77; B(shadow, 0xB34) = 1;
        nspeed = 0; speed = -1; poison(); func_002B6FCC(self);
        float own = how == 1 ? 0.5f * 0.113f : how == 2 ? 0.5f * 0.0452f : 0.125f;
        CASE(i, nspeed == 1 && speed == (carries && right_kind ? 0.375f * own : own));
    }
}

/* ---- Link's next animation */
void func_0028D820(uint32_t s, uint32_t info, int more, uint32_t junk);
float DAT_0028db70 = 0, DAT_0028db78 = -1, DAT_0028dd88 = 2; char DAT_0028dba0[] = "btm_";
uint32_t DAT_0028db74 = 0x3F800000, DAT_0028db7c, DAT_0028db80, DAT_0028db84, DAT_0028db88, DAT_0028db8c, DAT_0028db90, DAT_0028db94, DAT_0028db98,
         DAT_0028db9c;
static uint32_t name, text; static int nstart, ntold, lower; static float first;
static void no_change(uint32_t s) { (void)s; poison(); }
uint32_t func_0028E064(int which) { CHECK(which == 2); poison(); return name; }
uint64_t func_0010E3C4(char *to, const char *from, uint32_t n) { memcpy(to, from, n); poison(); return 0; }
int func_001692F8(uint32_t player, uint32_t s) {
    CHECK(player == other && U(s, 4) == 3 && U(U(s, 8), 0) == 2 && F(U(s, 8), 4) == first && F(U(s, 8), 8) == 1.5f); nstart++; poison(); return 0;
}
int func_0010DBBC(uint32_t all, uint32_t s, int which, float frame) {
    CHECK(all == link_ && U(s, 0) == DAT_0028db84 && !strcmp((char *)(uintptr_t)U(s, 4), lower ? "btm_run" : "run") && which == lower);
    CASE(lower, frame == first); ntold++; poison(); return 0;
}
int func_00169A80(uint32_t p, uint32_t a, uint32_t b, uint32_t c) { (void)p; (void)a; (void)b; (void)c; CHECK(!"not asked for"); return 0; }
int func_00352210(uint32_t all, uint32_t which, float frame) { CHECK(all == link_ && which == (uint32_t)lower && frame == 33); poison(); return 0; }
int func_00168E9C(uint32_t p, uint32_t a, uint32_t zero) { CHECK(p == other && a == 88 && zero == 0); poison(); return 0; }
static void animation(void) {
    static const float FIRST[] = {-1, 0, 5, 12.5f};
    DAT_0028db7c = mem(); DAT_0028db80 = mem(); U(DAT_0028db80, 0) = 1; DAT_0028db84 = mem(); U(DAT_0028db84, 8) = FN(no_change);
    DAT_0028db88 = mem(); U(DAT_0028db88, 0) = DAT_0028db84; U(DAT_0028db88, 4) = mem(); U(DAT_0028db88, 8) = 0x40;
    name = mem(); text = mem(); U(name, 0) = DAT_0028db84; U(name, 4) = text; memcpy((char *)(uintptr_t)text, "run", 4);
    for (int i = 0; i < 8; i++) {
        uint32_t entry = DAT_0028db7c + 2 * 0x18, info = mem();
        lower = i & 1; first = FIRST[i / 2] < 0 ? 0 : FIRST[i / 2]; self = mem(); other = mem(); link_ = mem();
        F(entry, 0xC) = 1.5f; F(entry, 0x10) = FIRST[i / 2]; F(entry, 0x14) = -1; F(info, 4) = 1;
        B(self, 4) = !lower; B(self, 5) = 1; U(self, 0xC) = 88; U(self, 0x10) = other; H(self, 0x14) = 2; U(self, 0x1C) = link_;
        U(other, 0x14) = mem(); F(U(other, 0x14), 8) = 33; nstart = ntold = 0; poison();
        func_0028D820(self, info, 1, 0);
        CASE(i, nstart == 1 && ntold == 1 && H(self, 0x14) == 0xFFFE && H(self, 0x16) == 2);
    }
}

static void *all(void *unused) { (void)unused; hookshot(); shadow_link(); animation(); return NULL; }
int main(void) {
    pthread_attr_t a; pthread_t t; void *stack = lowalloc(0x100000);                       /* (locals' addresses are words of the texts) */
    pthread_attr_init(&a);
    if (pthread_attr_setstack(&a, stack, 0x100000) || pthread_create(&t, &a, all, NULL)) { perror("found_15"); return 1; }
    pthread_join(t, NULL);
    printf("found_15: %s\n", fails ? "FAILED" : "ok");
    return fails != 0;
}
