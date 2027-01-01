/* Checks for five functions that the side-by-side run found (BOOT_LOG 250), expected values from the EU disassembly:
 *   004BB144 the "Move" effect of the raft: its matrix is y x direction, y, direction, place (EU 4BB288..4BB384). A
 *            comparison without sign (EU 4BB2C0 cmp, 4BB2C4 vstrgt has one) always turned it a quarter round the direction.
 *   004EA868 a step sound: the volume takes min(strength / 2, 1), the pitch strength / 2 as it is (EU 4EA938..4EA96C);
 *            the text had the two the wrong way round.
 *   0049BD40 a thread's number, +0x74, is what 0010EAE8 writes to the stack (EU 49BDEC ldr r0, [sp]), not what lay there
 *            before.
 *   0048A828 the text writer: the font gives the height of a line and the width of each character in s0 (EU 48A874,
 *            48A914).
 *   00494850 the list of a debug menu: width and height from the renderer (EU 4948E0, 4948F4), and the ends of its scroll
 *            bar in s0 and s1 (EU 494AB0..494B4C).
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
static uint32_t w(const void *p) { return (uint32_t)(uintptr_t)p; }
#define F(o, off) (*(float *)(uintptr_t)((o) + (off)))
#define U(o, off) (*(uint32_t *)(uintptr_t)((o) + (off)))
#define H(o, off) (*(uint16_t *)(uintptr_t)((o) + (off)))
#define B(o, off) (*(uint8_t *)(uintptr_t)((o) + (off)))
static uint32_t mem(void) { return w(lowalloc(0x2000)); }
static uint32_t word(uint32_t x) { uint32_t m = mem(); U(m, 0) = x; return m; }
#define FN(f) ((uint32_t)(uintptr_t)(void *)(f))
static int near_(float a, float b) { return fabsf(a - b) < 1e-4f; }

/* ---- the raft */
void func_004BB144(uint32_t raft);
unsigned char DAT_004bb4d8, DAT_004bb56c; float DAT_004bb4e0 = 0, DAT_004bb4e4 = 1;
    uint32_t _DAT_004bb4e8 = 0x3F7FBE77, DAT_004bb4fc = 0x55;
char s__SE_Raft_MOVE_004bb4eb[] = "?SE_Raft_MOVE";
static uint32_t effect; static float mtx[12]; static int nmtx, nstill, nse;
int func_005811E8(uint32_t handle) { (void)handle; poison(); return 0; }
int func_00110848(uint32_t e) { (void)e; CHECK(!"called"); return 0; }
int func_004A1B9C(uint32_t out, uint32_t a, uint32_t name) { (void)out; (void)a; (void)name; CHECK(!"called"); return 0; }
int func_00115E10(uint32_t out, uint32_t a, uint32_t b) {      /* the cross product */
    float x = F(a, 4) * F(b, 8) - F(a, 8) * F(b, 4), y = F(a, 8) * F(b, 0) - F(a, 0) * F(b, 8);
    float z = F(a, 0) * F(b, 4) - F(a, 4) * F(b, 0);
    F(out, 0) = x; F(out, 4) = y; F(out, 8) = z; poison(); return (int)out;
}
int func_004A2E80(uint32_t e, uint32_t m, float scale) {
    CHECK(e == effect && scale == 1); memcpy(mtx, (void *)(uintptr_t)m, sizeof mtx); nmtx++; poison(); return 0;
}
int func_004A2F38(uint32_t e, uint32_t at) { (void)at; CHECK(e == effect); nstill++; poison(); return 0; }
int func_001507D8(uint32_t raft, uint32_t name, int how) { (void)raft; (void)name; CHECK(how == 0); nse++; poison(); return 0; }
static void raft(void) {
    static const float D[][2] = {{0, 1}, {0, -1}, {1, 0}, {-1, 0}, {3, 4}, {-3, 4}, {3, -4}, {-3, -4}, {0, 0}};
    for (int i = 0; i < 9; i++) {
        uint32_t r = mem(); float x = D[i][0], z = D[i][1], l = sqrtf(x * x + z * z);
        effect = mem(); U(effect, 0x1C) = 0x77; U(r, 0x414) = effect; U(r, 0x418) = 0x77; B(r, 0x44C) = 1; B(r, 0x44E) = 1;
        F(r, 0x368) = 10; F(r, 0x36C) = 1; F(r, 0x370) = -20; F(r, 0x3D0) = 10 + x; F(r, 0x3D4) = 1.5f; F(r, 0x3D8) = -20 + z;
        nmtx = nstill = nse = 0; poison(); func_004BB144(r);
        if (l == 0) { CHECK(nstill == 1 && nmtx == 0 && nse == 0); continue; }                     /* EU 4BB3B4 */
        x /= l; z /= l; CHECK(nmtx == 1 && nstill == 0 && nse == 1);
        CHECK(near_(mtx[0], z) && near_(mtx[4], 0) && near_(mtx[8], -x));                          /* y x direction */
        CHECK(near_(mtx[1], 0) && near_(mtx[5], 1) && near_(mtx[9], 0));                           /* up stays up */
        CHECK(near_(mtx[2], x) && near_(mtx[6], 0) && near_(mtx[10], z));
        CHECK(mtx[3] == F(r, 0x3D0) && mtx[7] == 1.5f && mtx[11] == F(r, 0x3D8));
    }
}

/* ---- a step sound */
int func_004EA868(uint32_t self, uint32_t name, uint32_t sound, int second, float strength);
uint32_t DAT_004ea99c = 0x4000008, DAT_004ea9a0;
float DAT_004ea9a4 = 0.2f, DAT_004ea9a8 = 1 / 4294967296.f, DAT_004ea9ac = 0.5f;
float DAT_004ea9b0 = 1, DAT_004ea9b4 = 0.1f, DAT_004ea9b8 = 0.9f;
static uint32_t rnd, given; static float volume, pitch; static int nplay;
uint32_t func_00111A64(uint32_t gen) { CHECK(gen == U(DAT_004ea9a0, 0) + 0x660); poison(); return rnd; }
int func_0010A464(uint32_t s) { (void)s; poison(); return 0; }
int func_0025B874(uint32_t s) { (void)s; poison(); return 0; }
int func_0025B7D8(uint32_t s, uint32_t bits) { CHECK(s == given && bits == 0x4000008); poison(); return 0; }
int func_00150A84(uint32_t src, uint32_t name, uint32_t s) { CHECK(name == 0x44 && s == given); nplay++; poison();
    return (int)src; }
int func_0025B860(uint32_t s, int frames, float v, float most) { CHECK(s == given && frames == 0 && most == 1); volume = v;
    poison(); return 0; }
int func_0025B824(uint32_t s, float p) { CHECK(s == given); pitch = p; poison(); return 0; }
static void step(void) {
    static const float V[] = {0, 0.5f, 1, 2, 2.5f, 4, 10};
    for (int i = 0; i < 7 * 3 * 2; i++) {
        uint32_t self = mem(); float v = V[i % 7], s = v / 2, r = (i / 7 % 3) / 2.f;
        rnd = i / 7 % 3 == 0 ? 0 : i / 7 % 3 == 1 ? 0x80000000 : 0xFFFFFFFF; given = mem(); DAT_004ea9a0 = word(0x5000);
        U(self, 0x58) = 0x66; U(self, 0x5C) = 0x67; nplay = 0; volume = pitch = -1; poison();
        CHECK(func_004EA868(self, 0x44, given, i >= 21, v) == (i >= 21 ? 0x67 : 0x66) && nplay == 1);
        CHECK(near_(volume, (1 - 0.2f * r) * (s > 1 ? 1 : s)));                                    /* EU 4EA940 */
        CHECK(near_(pitch, 0.9f + 0.1f * r + 0.1f * s));                                           /* EU 4EA978 */
    }
}

/* ---- a thread's number */
int func_0049BD40(uint32_t thread);
uint32_t DAT_0049be18 = 0x49BBA4, DAT_0049be1c = 0x676254, DAT_0049be20 = 0x676270, DAT_0049be24 = 0x676264;
static uint32_t thread_; static int makes, early;
int func_00104248(uint32_t handle, uint32_t about, uint32_t entry, uint32_t arg, uint32_t top, uint32_t prio, uint32_t core,
    int z) {
    CHECK(U(about, 0) == 4 && entry == 0x49BBA4 && U(arg, 0) == thread_ && top == 0x20001000 && prio == 0x18 && core == 2
        && z == 0);
    if (makes >= 0) U(handle, 0) = 0x1234;
    /* the new one was quicker: EU 49BBE0 */
    if (early) { U(thread_, 0x74) = 0x99; U(thread_, 0x78) = 2; }
    poison(); return makes;
}
int func_0010EAE8(uint32_t out, uint32_t handle) { CHECK(handle == 0x1234); U(out, 0) = 0x99; poison(); return 0; }
int func_0010A98C(uint32_t error) { CHECK((int)error < 0); poison(); return 0; }
static void thread(void) {
    for (int i = 0; i < 4; i++) {
        thread_ = mem(); makes = i == 3 ? (int)0xD8E007F7 : 0; early = i == 1;
        U(thread_, 0x54) = 0x20000000; U(thread_, 0x80) = 0x1000; U(thread_, 0x84) = 0x18; U(thread_, 0x88) = 2;
            U(thread_, 0x7C) = mem();
        U(thread_, 0x78) = i == 2; poison();
        CHECK(func_0049BD40(thread_) == (i < 2)); CHECK(B(thread_, 0x8C) == 1);
        CHECK(U(thread_, 0x74) == (i < 2 ? 0x99u : 0)); CHECK(U(thread_, 0x78) == (i == 1 ? 2 : i < 3));
    }
}

/* ---- the text writer */
void func_0048A828(uint32_t writer, uint32_t text, int most, int draw, uint32_t box, uint32_t a, uint32_t b);
int func_001157FC(uint32_t out, uint32_t a, uint32_t b) { (void)out; (void)a; (void)b; CHECK(!"called"); return 0; }
float DAT_0048aaf8 = 1, DAT_0048aafc = 0; uint32_t DAT_0048ab00 = 0x7F800000;
static uint32_t font; static int nline, nbegin, nend; static struct { float x, y; uint32_t text; int n; } line[8];
static float font_height(uint32_t f) { CHECK(f == font); poison(); return 12; }
static float font_width(uint32_t f, uint32_t c) { CHECK(f == font); poison();
    return c == 'i' ? 3 : c == 'W' ? 11 : c == 0x3042 ? 14 : 1000; }
static int font_begin(uint32_t f) { CHECK(f == font); nbegin++; poison(); return 0; }
static int font_end(uint32_t f) { CHECK(f == font); nend++; poison(); return 0; }
static int font_draw(uint32_t f, uint32_t a, uint32_t b, uint32_t m, uint32_t color, uint32_t text, int n) {
    CHECK(f == font && a == 0x11 && b == 0x22 && color != 0 && nline < 8); CHECK(F(m, 0) == 2 && F(m, 0x14) == 0.5f
        && F(m, 0x28) == 1);
    if (nline < 8) { line[nline].x = F(m, 0xC); line[nline].y = F(m, 0x1C); line[nline].text = text; line[nline++].n = n; }
    poison(); return 0;
}
static uint32_t writer(float wrap) {
    uint32_t o = mem(), t = mem(); font = mem(); U(font, 0) = t;
    U(t, 8) = FN(font_height); U(t, 0x10) = FN(font_width); U(t, 0x18) = FN(font_begin); U(t, 0x1C) = FN(font_end);
        U(t, 0x20) = FN(font_draw);
    U(o, 0x10) = font; F(o, 0x14) = 100; F(o, 0x18) = 50; F(o, 0x1C) = 2; F(o, 0x20) = 0.5f; F(o, 0x38) = 1;
        F(o, 0x40) = wrap; B(o, 0x4C) = 1;
    nline = nbegin = nend = 0; return o;
}
static void text(void) {
    static const uint16_t S[] = {'W', 'i', '\n', 'i', 'i', 'W', 0x3042, 0};
    uint32_t s = mem(), box = mem(), o = writer(INFINITY); memcpy((void *)(uintptr_t)s, S, sizeof S);
    /* height 12 * 0.5, line space 1 */
    poison(); func_0048A828(o, s, -1, 1, box, 0x11, 0x22);
    CHECK(nline == 2 && nbegin == 1 && nend == 1);
    CHECK(line[0].text == s && line[0].n == 2 && line[0].x == 100 && line[0].y == 44);
    CHECK(line[1].text == s + 6 && line[1].n == 4 && line[1].x == 100 && line[1].y == 37);
    /* 100 + 2 * (3 + 3 + 11 + 14) */
    CHECK(F(o, 0x14) == 162 && F(o, 0x18) == 43);
    CHECK(F(box, 0) == 100 && F(box, 4) == 37 && F(box, 8) == 162 && F(box, 12) == 50);
    /* wraps before x gets above 135 */
    o = writer(35); poison(); func_0048A828(o, s, -1, 1, 0, 0x11, 0x22);
    CHECK(nline == 3 && line[1].n == 3 && line[2].text == s + 12 && line[2].n == 1 && line[2].y == 30);
    /* only measured, two characters */
    o = writer(INFINITY); poison(); func_0048A828(o, s, 2, 0, box, 0x11, 0x22);
    CHECK(nline == 0 && nbegin == 0 && F(o, 0x14) == 100 && F(box, 8) == 128 && F(box, 4) == 44);
}

/* ---- the list of a debug menu */
void func_00494850(uint32_t list);
float DAT_00494ca0 = 0.5f, DAT_00494ca8 = 2, DAT_00494cac = 4; uint32_t DAT_00494ca4 = 0, DAT_00494cb0 = 0x3F800000;
static uint32_t list, drawer, item[6]; static int lines, shown, ntitle, nback, nbar, nrow, nmark, ncursor;
#define AT(p, X, Y) (near_(F(p, 0), X) && near_(F(p, 4), Y))
static int l_lines(uint32_t l) { CHECK(l == list); poison(); return lines; }
static int l_shown(uint32_t l) { CHECK(l == list); poison(); return shown; }
static uint32_t l_first(uint32_t l, int i) { CHECK(l == list && i >= 0 && i < lines); poison();
    return i >= 0 && i < lines ? item[i] : item[0]; }
static uint32_t l_next(uint32_t l, uint32_t it) {
    int i = 0; CHECK(l == list); while (i < 5 && item[i] != it) i++;
    poison(); return i < 5 ? item[i + 1] : it;
}
static int d_none(uint32_t d) { CHECK(d == drawer); poison(); return 0; }
static float d_width(uint32_t d) { CHECK(d == drawer); poison(); return 5; }
static float d_height(uint32_t d) { CHECK(d == drawer); poison(); return 8; }
static int d_frame(uint32_t d, uint32_t at, uint32_t size) { CHECK(d == drawer && AT(at, -50, 40) && AT(size, 100, 80));
    poison(); return 0; }
static int d_head(uint32_t d, uint32_t at, uint32_t size) { CHECK(d == drawer && AT(at, -48, 38) && AT(size, 96, 8));
    ntitle++; poison(); return 0; }
static int d_bar(uint32_t d, uint32_t at, uint32_t size, float first, float last) {
    int n = U(list, 0x2C);
    CHECK(d == drawer && AT(at, 48, 30) && AT(size, 2, 8.f * shown)); CHECK(near_(first, (float)n / lines));
    CHECK(near_(last, n + shown > lines ? 1 : (float)(n + shown) / lines)); nbar++; poison(); return 0;
}
static int d_box(uint32_t d, uint32_t box) { CHECK(d == drawer && box == U(U(list, 0x20), 0x2C)); poison(); return 0; }
static int d_title(uint32_t d, uint32_t at, uint32_t name) { CHECK(d == drawer && AT(at, -46, 40) && name == list + 0x38);
    ntitle++; poison(); return 0; }
static int d_mark(uint32_t d, uint32_t at) {
    CHECK(d == drawer && (AT(at, -50, 30) || AT(at, -50, 30 - 8.f * (shown - 1)))); nmark++; poison(); return 0;
}
static int d_cursor(uint32_t d, uint32_t at) { CHECK(d == drawer
    && AT(at, -50, 30 - 8.f * ((int)U(list, 0x28) - (int)U(list, 0x2C)))); ncursor++; poison(); return 0; }
static int i_back(uint32_t it, uint32_t d, uint32_t at, uint32_t size) {
    float in = 5.f * (U(it, 0xC) + 1);
    CHECK(d == drawer && it == item[U(list, 0x2C) + nback]); CHECK(AT(at, -50 + in, 38 - 8.f * (nback + 1))
        && AT(size, 98 - in, 8)); nback++; poison(); return 0;
}
static int i_draw(uint32_t it, uint32_t d, uint32_t at) {
    CHECK(d == drawer && it == item[U(list, 0x2C) + nrow] && AT(at, -50 + 5.f * (U(it, 0xC) + 1), 30 - 8.f * nrow)); nrow++;
        poison(); return 0;
}
static void menu(void) {
    /* {lines, lines that fit, first line, cursor, marks for "more"} */
    static const int T[][5] = {{6, 4, 1, 2, 2}, {6, 4, 0, 0, 1}, {6, 4, 2, 5, 1}, {3, 4, 0, 1, 0}, {5, 5, 0, 4, 0},
        {6, 4, 3, 5, 1}};
    for (int i = 0; i < 6; i++) {
        const int *t = T[i]; uint32_t v = mem(), dv = mem(), iv = mem(), box = mem(), page = mem();
        list = mem(); drawer = mem(); lines = t[0]; shown = t[1];
        U(list, 0) = v; U(v, 0x1C) = FN(l_lines); U(v, 0x20) = FN(l_first); U(v, 0x24) = FN(l_next); U(v, 0x28) = FN(l_shown);
        U(iv, 0xC) = FN(i_draw); U(iv, 0x10) = FN(i_back); for (int k = 0; k < 6; k++) { item[k] = mem(); U(item[k], 0) = iv;
            U(item[k], 0xC) = k % 3; }
        U(drawer, 0) = dv; U(dv, 0x10) = U(dv, 0x14) = U(dv, 0x30) = FN(d_none); U(dv, 0x18) = FN(d_frame);
            U(dv, 0x1C) = FN(d_head);
        U(dv, 0x24) = FN(d_bar); U(dv, 0x2C) = FN(d_box); U(dv, 0x34) = FN(d_title); U(dv, 0x3C) = FN(d_cursor);
            U(dv, 0x40) = FN(d_mark);
        U(dv, 0x48) = FN(d_height); U(dv, 0x4C) = FN(d_width);
        U(list, 0x34) = drawer; U(list, 0x20) = page; U(page, 0x2C) = box; F(box, 4) = -50; F(box, 8) = -40; F(box, 12) = 50;
            F(box, 16) = 40;
        U(list, 0x2C) = t[2]; U(list, 0x28) = t[3]; ntitle = nback = nbar = nrow = nmark = ncursor = 0;
        poison(); func_00494850(list);
        int rows = shown < lines - t[2] ? shown : lines - t[2];
        CHECK(ntitle == 2 && nback == rows && nrow == rows && ncursor == 1 && nmark == t[4]
            && nbar == (t[2] > 0 || lines > shown));
    }
}

static void *run_all(void *x) { raft(); step(); thread(); text(); menu(); return x; }
int main(void) {
#if defined(__x86_64__)
    pthread_attr_t a; pthread_t t; pthread_attr_init(&a); pthread_attr_setstack(&a, lowalloc(1 << 20), 1 << 20);
    if (pthread_create(&t, &a, run_all, NULL)) return 2;
    pthread_join(t, NULL);
#else
    run_all(NULL);
#endif
    if (!fails) printf("found_5: ok\n");
    return fails != 0;
}
