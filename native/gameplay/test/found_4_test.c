/* Checks for corrections of BOOT_LOG 250 (converted texts beside the game's code), expected values from the EU disassembly:
 *   003E728C a new particle with several pictures in one texture: picture n is row n / columns, column n % columns
 *            (EU 3E8180..3E81A8, 3E81F0..3E8218); the text had no remainder, column 0 every time.
 *   003F77B4 one frame of an emitter that fades: taken away when its alpha is used up, or when it does not fade and never ends
 *            by itself (EU 3F77F4..3F7810); the text took it away for every fade below 0.
 *   00423520 the item short cut: which side is chosen; 12 to the right: 1, 12 to the left: 2, between: 0 (EU 423560 bgt, 423598
 *            blo); the text compared without a sign, everything left of the middle was 1.
 *   0040F54C a sound file that fails: the function at +0x48 gets the error and the word at +0x4C (EU 40F598); the text passed one.
 *            0056BBE4 gives it the file's priority, -16, -8 or 8 (EU 56BC48, 56BC60, 56BC78); both texts had lost that.
 *   003D6E80, 003D7634 (word filter) the functions of the second table have four arguments (EU 3D6F0C, 3D77D4); the text passed three.
 *   003D64D0 (word filter) "{n}", "{n,}", "{n,m}": a count starts with a digit (EU 3D6518..3D6524), "{,5}" is an error.
 *   003DAB28 (word filter) asks for the memory of one file and one directory (EU 3DAB1C..3DAB38); the text without arguments.
 *   00416F08 milliseconds to frames of 5 ms by umull (EU 416F0C); the text widened a negative time with its sign.
 *   006769A8 gives back what 00676878 answers (EU 676994, 676998).
 * poison() (poison.h) makes a missing argument a known wrong value. On -m64 the texts go through tools/ptr32.py --native, as
 * tools/link64.sh does it, and run on a stack below 4 GiB. */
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
#define COUNT(a) ((int)(sizeof(a) / sizeof *(a)))
static uint32_t w(const void *p) { return (uint32_t)(uintptr_t)p; }
#define F(o, off) (*(float *)(uintptr_t)((o) + (off)))
#define U(o, off) (*(uint32_t *)(uintptr_t)((o) + (off)))
#define H(o, off) (*(uint16_t *)(uintptr_t)((o) + (off)))
#define B(o, off) (*(uint8_t *)(uintptr_t)((o) + (off)))
static uint32_t mem(void) { return w(lowalloc(0x2000)); }
static uint32_t word(uint32_t x) { uint32_t m = mem(); U(m, 0) = x; return m; }

/* ---- a new particle: which picture of its texture */
void func_003E728C(uint32_t emitter, uint32_t particle);
uint32_t DAT_003e7670 = 0x41C64E6D, DAT_003e7674 = 0x2F800000, DAT_003e7678 = 0x3F800000, DAT_003e767c, DAT_003e7680,
    DAT_003e7684 = 0x40000000, DAT_003e7688 = 0x3C360B61, DAT_003e768c = 0x40490FDB, DAT_003e7690 = 0x4E22F983, DAT_003e7694 = 0x33800000,
    DAT_003e7698, DAT_003e769c = 0x3F000000, DAT_003e76a0, DAT_003e825c = 0x51EB851F, DAT_003e8260, DAT_003e8264, DAT_003e8268 = 0xAAAAAAAB,
    DAT_003e826c = 0x30000000, DAT_003e8384, DAT_003e8388 = 0x49742400;
int func_00100174(uint32_t *p) { (void)p; CHECK(0); return 0; }
int func_001119F4(uint32_t *a, uint32_t *b) { (void)a; (void)b; CHECK(0); return 0; }
uint64_t func_00114608(uint32_t a, uint32_t b) { (void)a; (void)b; CHECK(0); return 0; }
int func_00114F58(float *a, float *b) { (void)a; (void)b; CHECK(0); return 0; }
int func_00115074(float *a, float *b, float *c) { (void)a; (void)b; (void)c; CHECK(0); return 0; }
int func_003F80EC(int a, int b, uint32_t c) { (void)a; (void)b; (void)c; CHECK(0); return 0; }
uint64_t func_001104E4(uint32_t n, uint32_t d) {                              /* native/core/crt_aeabi.c: r0 quotient, r1 remainder */
    int32_t q = (int32_t)n / (int32_t)d, r = (int32_t)n % (int32_t)d;
    return (uint32_t)q | (uint64_t)(uint32_t)r << 32;
}
#define LCG(x) ((x) * 0x41C64E6Du + 0x3039u)
static uint32_t before(uint32_t x) {                                          /* the number of the sequence before this one */
    uint32_t inv = 1; for (int i = 0; i < 5; i++) inv *= 2 - 0x41C64E6Du * inv;
    return (x - 0x3039u) * inv;
}
static void pictures(void) {
    static const struct { int n1, c1, n2, c2; } T[] = {{8, 4, 6, 3}, {4, 2, 1, 1}, {1, 4, 16, 4}, {4, 4, 4, 1}};
    CHECK(before(LCG(0x12345678u)) == 0x12345678u);
    uint32_t noise = word(mem()); DAT_003e7680 = noise; DAT_003e76a0 = noise; DAT_003e7698 = mem(); DAT_003e8260 = word(1); DAT_003e8264 = mem();
    DAT_003e8384 = word(0);
    for (int t = 0; t < COUNT(T); t++) {
        uint32_t e = mem(), set = mem(), res = mem(), seen1 = 0, seen2 = 0;
        U(e, 0xD8) = set; U(e, 0x18) = res; U(e, 0x1C) = mem(); U(e, 0x88) = 0x1234 + (uint32_t)t; U(set, 0x31C) = 0x7FFFFFFF;
        B(set, 0x33D) = (uint8_t)T[t].n1; B(set, 0x33B) = (uint8_t)T[t].c1; F(set, 0x368) = 0.25f; F(set, 0x36C) = 0.5f;
        B(set, 0x3B5) = (uint8_t)T[t].n2; B(set, 0x3B3) = (uint8_t)T[t].c2; F(set, 0x3E0) = 0.125f; F(set, 0x3E4) = 2;
        for (int i = 0; i < 200; i++) {
            uint32_t p = mem(), last;
            U(p, 0x60) = mem(); U(p, 0x6C) = mem(); U(set, 4) = i & 1 ? 0x400 : 0;
            func_003E728C(e, p);
            int n1 = 0, n2 = 0; last = U(e, 0x88);                            /* the last two numbers were for the pictures */
            if (T[t].n2 >= 2) { last = before(last); n2 = (int)((uint64_t)last * (uint32_t)T[t].n2 >> 32); }
            if (T[t].n1 >= 2) { last = before(last); n1 = (int)((uint64_t)last * (uint32_t)T[t].n1 >> 32); }
            seen1 |= 1u << n1; seen2 |= 1u << n2;
            CASE(t, F(p, 0x74) == 0.25f * (float)(n1 % T[t].c1) && F(p, 0x78) == 0.5f * (float)(n1 / T[t].c1));
            CASE(t, F(p, 0x90) == 0.125f * (float)(n2 % T[t].c2) && F(p, 0x94) == 2 * (float)(n2 / T[t].c2));
        }
        CASE(t, seen1 == (1u << T[t].n1) - 1 && seen2 == (1u << T[t].n2) - 1); /* every picture came up */
        CASE(t, U(e, 0xC) == 200);
    }
}

/* ---- an emitter that is told to end */
uint32_t func_003F77B4(uint32_t a, uint32_t emitter, uint32_t c);
uint32_t DAT_003f7ac8, DAT_003f7acc, DAT_003f7ad0 = 0x3F800000, DAT_003f7ad4, DAT_003f7ad8 = 0x41C64E6D;
static uint32_t emitter_, system_; static int ngone, nmoved;
int func_003F7B0C(int sys, int e) { CHECK(w((void *)(uintptr_t)(uint32_t)sys) == system_ && (uint32_t)e == emitter_); ngone++; return 0; }
int func_00114E74(float *a, float *b, float *c) { (void)a; (void)b; (void)c; nmoved++; return 0; }
int func_003F4750(uint32_t a, uint32_t *b, uint32_t c) { (void)a; (void)b; (void)c; CHECK(0); return 0; }
int func_003F44EC(uint32_t a, int b, int c) { (void)a; (void)b; (void)c; CHECK(0); return 0; }
int func_0011410C(int a, uint32_t b) { (void)a; (void)b; CHECK(0); return 0; }
int func_003EA524(int p) { (void)p; CHECK(0); return 0; }                     /* these two for the old text */
int func_003F3544(int p) { (void)p; return 0; }
static void emitters(void) {
    /* {alpha, what it loses a frame, does it never end by itself?, is it taken away?} */
    static const struct { float alpha, fade; int forever, gone; } T[] = {
        {1, 0.25f, 0, 0}, {0.25f, 0.25f, 0, 1}, {0.125f, 0.25f, 1, 1}, {1, 0.25f, 1, 0}, {1, 0, 0, 0}, {1, 0, 1, 1},
        {1, -0.25f, 0, 0}, {1, -0.25f, 1, 1}, {1, NAN, 1, 0}};
    system_ = mem(); DAT_003f7ac8 = word(system_); DAT_003f7ad4 = mem();
    for (int i = 0; i < COUNT(T); i++) for (int stop = 0; stop < 2; stop++) for (int full = 0; full < 2; full++) {
        uint32_t e = emitter_ = mem(), set = mem(), res = mem(); ngone = nmoved = 0;
        U(e, 0x18) = res; U(e, 0xD8) = set; F(e, 0x90) = T[i].alpha; F(set, 0x53C) = T[i].fade; B(res, 0x280) = 1;
        U(set, 0x31C) = T[i].forever ? 0x7FFFFFFF : 60; U(set, 0x2C8) = 5; U(set, 0x2CC) = 9; B(set, 0x17D) = (uint8_t)stop;
        if (full) U(e, 0xE0) = mem();                                         /* it still has particles */
        F(e, 0x30) = 3; U(res, 4) = 7; U(e, 0xCC) = mem();
        func_003F77B4(0x99, e, 0);
        int gone = T[i].gone || (stop && !full);                              /* EU 3F78B4..3F7A94: told to stop, nothing left */
        CASE(i * 4 + stop * 2 + full, ngone == gone && nmoved == (T[i].gone ? 0 : 2));
        CASE(i, isnan(T[i].fade) ? isnan(F(e, 0x90)) : F(e, 0x90) == T[i].alpha - T[i].fade);
        CASE(i, U(e, 0) == !gone && U(e, 8) == (gone ? 0 : 0x10u) && F(e, 0x94) == (T[i].gone ? 0 : 3));
    }
    for (int i = 0; i < 3; i++) {                                             /* not told to end: up to 1, EU 3F7834 */
        uint32_t e = emitter_ = mem(), set = mem(), res = mem(); ngone = 0;
        U(e, 0x18) = res; U(e, 0xD8) = set; F(e, 0x90) = 0.5f + (float)i * 0.25f; F(set, 0x53C) = 0.25f; U(set, 0x2C8) = 5; U(set, 0x2CC) = 9;
        func_003F77B4(0x99, e, 0);
        CASE(i, F(e, 0x90) == (i ? 1 : 0.75f) && ngone == 0 && U(e, 0) == 1);
    }
}

/* ---- the item short cut */
uint32_t func_00423520(uint32_t self);
uint32_t DAT_0042363c, DAT_00423640, DAT_00423644 = 0x41400000, _DAT_00423644 = 0x41400000, DAT_00423660 = 0x6F5988;
char s__ASE_S_ITEM_SHORT_CUT_OFF_00423646[] = "@ASE_S_ITEM_SHORT_CUT_OFF", s_cf_00423646[] = "cf";
static uint32_t self_, panel, open_; static int side, nside, on1, on2, state;
int func_00522958(int p) { CHECK((uint32_t)p == U(DAT_0042363c, 0)); return (int)open_; }
int func_002313DC(int p) { if ((uint32_t)p == self_ + 0xC8) on1 = 0; else { CHECK((uint32_t)p == self_ + 0xD4); on2 = 0; } return 0; }
int func_00231524(int p) { if ((uint32_t)p == self_ + 0xC8) on1 = 1; else { CHECK((uint32_t)p == self_ + 0xD4); on2 = 1; } return 0; }
int func_0045F6B0(int p, int s, uint8_t z) { CHECK((uint32_t)p == panel && z == 0); side = s; nside++; return 0; }
int func_0066BFFC(uint32_t *p, char s) { CHECK(w(p) == self_ + 0x38); state = s; return 0; }
int func_00533078(uint32_t p, uint32_t *name, uint32_t z) {
    CHECK(p == self_ && z == 0 && name[0] == 0x6F5988 && !strcmp((char *)(uintptr_t)name[1], "SE_S_ITEM_SHORT_CUT_OFF")); return 0;
}
static void short_cut(void) {
    static const struct { float d; int side; } T[] = {{0, 0}, {5, 0}, {11.75f, 0}, {12, 1}, {40, 1},
        {-0.25f, 0}, {-5, 0}, {-11.75f, 0}, {-12, 2}, {-14.5f, 2}, {-40, 2}, {-0.0f, 0}};
    self_ = mem(); panel = mem(); uint32_t m = mem(), g = mem();
    DAT_0042363c = word(m); DAT_00423640 = word(g); U(g, 0xE8) = panel; open_ = 1;
    for (int i = 0; i < COUNT(T); i++) for (int at = -100; at <= 100; at += 100) {
        F(self_, 0xF0) = (float)at; F(m, 0x14) = (float)at + T[i].d; H(self_, 0xF4) = 30; side = -1; nside = 0; on1 = on2 = 7;
        func_00423520(self_);
        CASE(i, nside == 1 && side == T[i].side && on1 == (T[i].side == 1) && on2 == (T[i].side == 2));
    }
    H(self_, 0xF4) = 29; nside = 0; func_00423520(self_); CHECK(nside == 0 && H(self_, 0xF4) == 30);
    open_ = 0; on1 = on2 = 7; func_00423520(self_); CHECK(nside == 0 && state == 3 && on1 == 0 && on2 == 0);
}

/* ---- a sound file that fails */
int func_0040F54C(uint32_t self, int priority);
static int answer, ncalled, wanted; static uint32_t err, owner;
int func_003C8B84(uint32_t file, int priority) { CHECK(file == 0x12344 && priority == wanted); poison(); return answer; }
int func_0010AC24(uint32_t e, uint32_t at) { (void)at; err = e; return 0; }
static int failed(uint32_t e, uint32_t o) { err = e; owner = o; ncalled++; return 0; }
static void sound_file(void) {
    for (int i = 0; i < 6; i++) {
        uint32_t f = mem(), h = mem(); int ours = i & 1, none = i >= 4;
        U(f, 0x34) = h; U(h, 4) = 0x12344 + (uint32_t)ours; B(h, 0x1C) = 1;
        U(f, 0x48) = none ? 0 : w((void *)failed); U(f, 0x4C) = 0xABC0 + (uint32_t)i;
        answer = i & 2 ? 8 : (int)0xE0E046BCu; if (none) answer = -1;
        err = owner = 0; ncalled = 0; wanted = i % 3 * 8 - 16; poison();
        int r = func_0040F54C(f, wanted);
        CASE(i, r == (answer >= 0) && U(h, 0x18) == (uint32_t)answer && ncalled == (answer < 0 && !none));
        if (ncalled) CASE(i, err == (uint32_t)answer && owner == 0xABC0 + (uint32_t)i);
    }
}

uint32_t func_0056BBE4(uint32_t self, uint32_t place, uint32_t size, uint32_t name, uint32_t a, uint32_t b, int kind);
uint32_t DAT_0056bcd4 = 0x410C9C;
static uint32_t sound, opened; static int nset;
uint32_t func_0040F74C(uint32_t at, uint32_t name, uint32_t a, int b, int c, uint32_t done, uint32_t who) {
    CHECK(at == opened && name == 0x99 && a == 0 && b == 0 && c == -3 && done == 0x410C9C && who == sound); poison(); return at;
}
uint32_t func_00410AB8(uint32_t at, uint32_t file) { CHECK(at == opened + 0x54 && file == opened); poison(); return at; }
int func_004108D0(uint32_t s, uint32_t a, uint32_t b) { CHECK(s == opened + 0x54 && a == 0x11 && b == 0x22); nset++; poison(); return 0; }
static void played_file(void) {
    static const int PRIORITY[] = {-16, -8, 8, 0};
    for (int kind = 0; kind < 4; kind++) for (int ok = 0; ok < 2; ok++) {
        uint32_t h = mem(); sound = mem(); opened = mem(); B(sound, 0x190) = 1; B(sound, 0x191) = (uint8_t)-3;
        U(opened, 0x34) = h; U(h, 4) = 0x12345; B(h, 0x1C) = 1; B(opened, 0x50) = 1; answer = ok ? 0 : -1; wanted = PRIORITY[kind]; nset = 0; poison();
        CASE(kind, func_0056BBE4(sound, opened, 0x7C, 0x99, 0x11, 0x22, kind) == (ok && kind < 3 ? opened + 0x54 : 0));
        CASE(kind, nset == (ok && kind < 3));
    }
}

/* ---- the word filter: pieces of a pattern. A token is {.., +4 the next one, +8 its kind}; the state is a node */
uint32_t func_003D6E80(uint32_t self, uint32_t *out, uint32_t *piece);
uint32_t func_003D7634(uint32_t self, uint32_t *out, uint32_t *piece);
uint32_t DAT_003d6f54, DAT_003d7878;
static uint32_t node[8], nodes, pool_[16]; static int npool, nlink; static uint32_t linked[8], linkto[8];
/* kind 2: a part, gives the next state; everything else ends the piece */
static uint32_t part(uint32_t self, uint32_t *now, uint32_t *piece) {
    (void)piece; if (B(U(self, 0), 8) != 2) { poison(); return 1; }
    *now = node[nodes++]; U(self, 0) = U(U(self, 0), 4); poison(); return 0;
}
static uint32_t copy4(uint32_t self, uint32_t *out, uint32_t *piece, uint32_t *in) {                    /* 003D7C5C */
    (void)self; (void)piece; CHECK(in != out && *in == node[nodes - 1]);
    if (*in == node[nodes - 1]) *out = *in; else *out = 0xBAD;
    *in = 0xBAD;                                                              /* it is a copy of its own (EU 3D6F14, 3D77DC) */
    poison(); return 1;
}
int func_003DA498(uint32_t *pool, int n) { CHECK(n == 2); pool_[npool++] = w(pool); poison(); return (int)mem(); }
int func_00676A20(uint32_t *p) { (void)p; poison(); return 0; }
int func_006769C4(uint32_t *p, uint32_t *v) { linked[nlink] = w(p); linkto[nlink++] = *v; poison(); return 0; }
static uint32_t token(int kind, uint32_t next) { uint32_t t = mem(); B(t, 8) = (uint8_t)kind; U(t, 4) = next; return t; }
static void pattern(void) {
    uint32_t tab = mem(); DAT_003d6f54 = DAT_003d7878 = tab;
    for (int k = 0; k < 4; k++) { U(tab, k * 8) = w((void *)part); U(tab, 0x98 + k * 8) = w((void *)copy4); }
    for (int n = 0; n <= 3; n++) {
        uint32_t t = token(0, 0), self = mem(), out[1] = {0}, piece[1]; for (int i = 0; i < n; i++) t = token(2, t);
        for (int i = 0; i < 8; i++) node[i] = mem();
        nodes = 0; U(self, 0) = t; piece[0] = 0x77; poison();
        CASE(n, func_003D6E80(self, out, piece) == 0 && out[0] == (n ? node[n - 1] : 0x77) && nodes == (uint32_t)n);
    }
    for (int alt = 0; alt < 3; alt++) {                                       /* ab, ab|ab, ab|ab|ab */
        uint32_t t = token(0, 0), self = mem(), out[1] = {0}, piece[1], root = mem(), list = self + 4;
        for (int a = 0; a <= alt; a++) { t = token(2, token(2, t)); if (a < alt) t = token(1, t); }
        for (int i = 0; i < 8; i++) { node[i] = mem(); U(node[i], 0x10) = 0x1000 + (uint32_t)i; U(node[i], 8) = mem(); }
        nodes = 0; npool = nlink = 0; U(self, 0) = t; piece[0] = root; U(self, 0xC) = 0x5555; U(list, 0) = mem(); poison();
        CASE(alt, func_003D7634(self, out, piece) == 0 && nodes == 2u + 2u * (uint32_t)alt && nlink == (alt ? alt + 1 : 0));
        if (!alt) CHECK(out[0] == node[1]);                                   /* one way: its last state */
        else for (int a = 0; a <= alt; a++) {                                 /* the last state of every way leads to one end */
            CASE(alt * 10 + a, pool_[0] == 0x5555 && pool_[a + 1] == 0x1001 + 2 * (uint32_t)a && linkto[a] == out[0]);
            CASE(alt * 10 + a, U(node[2 * a + 1], 8) == linked[a] - 8 && U(linked[a] - 8, 4) == node[2 * a + 1] + 8);
        }
    }
}

/* ---- "{n}", "{n,}", "{n,m}" */
uint32_t func_003D64D0(uint32_t self, uint32_t *tok);
static void counts(void) {
    static const struct { const char *s; int kind, n, m; } T[] = {
        {"{3}", 14, 3, 0}, {"{12,}", 15, 12, 0}, {"{3,5}", 16, 3, 5}, {"{4,4}", 14, 4, 0}, {"{5,3}", 0, 0, 0}, {"{}", 0, 0, 0},
        {"{,5}", 0, 0, 0}, {"{,}", 0, 0, 0}, {"{-1}", 0, 0, 0}, {"{ 2}", 0, 0, 0}, {"{+,3}", 0, 0, 0}, {"{3,,}", 0, 0, 0}, {"{3,-1}", 0, 0, 0},
        {"{a}", 0, 0, 0}, {"{65535}", 14, 65535, 0}, {"{65536}", 0, 0, 0}, {"{3", 0, 0, 0}, {"{", 0, 0, 0}, {"{0,65535}", 16, 0, 65535}};
    for (int i = 0; i < COUNT(T); i++) {
        uint32_t self = mem(), str = mem(), t = mem(), tok[1] = {t}; int l = (int)strlen(T[i].s);
        for (int k = 0; k < l; k++) H(str, k * 2) = (uint8_t)T[i].s[k];
        U(self, 0xC) = str; U(self, 0x14) = (uint32_t)l; B(t, 8) = 99;
        uint32_t r = func_003D64D0(self, tok);
        if (!T[i].kind) { CASE(i, r == 3 && B(t, 8) == 99); continue; }
        CASE(i, r == 0 && B(t, 8) == T[i].kind && H(t, 10) == T[i].n && H(t, 12) == T[i].m && U(self, 0x10) == (uint32_t)l);
    }
}

/* ---- the lists of bad words */
uint32_t func_003DAB28(uint32_t self);
uint32_t DAT_003dab94 = 0x10302, DAT_003dab98 = 0x400DB, DAT_003dab9c = 0xD820EBEC, DAT_003daba0 = 0x6A7D64;
static uint32_t mounted; static int nmount;
uint32_t func_003C7EC0(uint32_t a, uint32_t b, uint32_t lo, uint32_t hi, uint32_t e, uint32_t files, uint32_t dirs) {
    (void)b; CHECK(a == 0 && lo == 0x10302 && hi == 0x400DB && e == 0 && files == 1 && dirs == 1); poison(); return files * 32 + dirs * 24;
}
uint32_t func_003C7AEC(int name, uint32_t a, uint32_t lo, uint32_t hi, uint32_t b, int files, int dirs, int buf, uint32_t size, int z) {
    CHECK(name == 0x6A7D64 && a == 0 && lo == 0x10302 && hi == 0x400DB && b == 0 && files == 1 && dirs == 1 && size == 0x800 && z == 0);
    CHECK(buf == 0x4321); nmount++; poison(); return mounted;
}
static void bad_words(void) {
    for (int i = 0; i < 2; i++) {
        uint32_t s = mem(); U(s, 0x28) = 0x4321; mounted = i ? 0xC8804464 : 5; nmount = 0; poison();
        CASE(i, func_003DAB28(s) == (i ? mounted : 0) && nmount == 1 && B(s, 0x19) == !i);
    }
}

/* ---- voices of a track become silent within so many milliseconds */
void func_00416F08(uint32_t track, int silent, int ms);
uint32_t DAT_00416f78 = 0xCCCCCCCD;
static void silence(void) {
    static const int MS[] = {0, 1, 5, 6, 250, 1000, -4, -5, -100};
    for (int i = 0; i < COUNT(MS); i++) for (int silent = 0; silent < 2; silent++) {
        uint32_t t = mem(), a = mem(), b = mem(); U(t, 0x130) = a; U(a, 0x1A4) = b;
        B(a, 0x17C) = 200; B(a, 0x17D) = 100; H(a, 0x17E) = 10; H(a, 0x180) = 3; B(b, 0x17C) = 9; B(b, 0x17D) = 77; H(b, 0x17E) = H(b, 0x180) = 4;
        func_00416F08(t, silent, MS[i]);
        uint32_t frames = ((uint32_t)MS[i] + 4u) / 5u & 0xFFFF;
        CASE(i, B(t, 0x7B) == silent && B(a, 0x17C) == 170 && B(b, 0x17C) == 77);                      /* from where they are now */
        CASE(i, B(a, 0x17D) == (silent ? 0 : 255) && B(b, 0x17D) == (silent ? 0 : 255));
        CASE(i, H(a, 0x17E) == frames && H(b, 0x17E) == frames && H(a, 0x180) == 0 && H(b, 0x180) == 0);
    }
}

/* ---- a value into a list of states */
int func_006769A8(uint32_t *p, uint32_t *value, int kind);
static uint32_t said;
uint32_t func_00676878(uint32_t *p, int a, uint32_t *copy, int kind) {
    CHECK(p[0] == 1 && U((uint32_t)a, 0) == 0x4711 && copy[0] == 0x4711 && w(copy) != (uint32_t)a && kind == 3); return said;
}
static void value(void) {
    uint32_t p[1] = {1}, v[1] = {0x4711};
    said = 0; CHECK(func_006769A8(p, v, 3) == 0);
    said = 1; CHECK(func_006769A8(p, v, 3) == 1);
}

static void *run_all(void *x) {
    pictures(); emitters(); short_cut(); sound_file(); played_file(); pattern(); counts(); bad_words(); silence(); value(); return x;
}
int main(void) {
    setvbuf(stdout, NULL, _IONBF, 0);
#if defined(__x86_64__)
    pthread_attr_t a; pthread_t t; pthread_attr_init(&a); pthread_attr_setstack(&a, lowalloc(1 << 20), 1 << 20);
    if (pthread_create(&t, &a, run_all, NULL)) return 2;
    pthread_join(t, NULL);
#else
    run_all(NULL);
#endif
    if (!fails) printf("found_4: ok\n");
    return fails != 0;
}
