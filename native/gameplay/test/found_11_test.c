/* Checks for corrections of BOOT_LOG 250 (hand-made texts beside the game's code), expected values from the EU disassembly:
 *   004E19C8 an arrow is shot: volume and pitch of its sound are set while the handle still holds it (EU 4E1A34..4E1A64,
 *            4E1A7C..4E1AB0). The text let the handle go in place of setting the pitch: 25B84C is a European number, the
 *            function is USA 0025B824.
 *   0033EE60 a rolling rock touches something: the depth of the contact is compared with a sign (EU 33EF58, 33F014).
 *   0045B450 a list is drawn while the corner of its window is at x -160..0 and y up to 120 (EU 45B4E4..45B514). The text took
 *            the bits of 120 for a number.
 * poison() (poison.h) makes a lost result a known wrong value. On -m64 the texts go through tools/ptr32.py --native, as
 * tools/link64.sh does it, and run on a stack below 4 GiB. */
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
#define NAME(n, text) (U(n, 0) == 0x6F5988 && !strcmp((char *)(uintptr_t)U(n, 4), text))
static uint32_t mem(void) { return w(lowalloc(0x2000)); }
static float f_of(uint32_t u) { float f; memcpy(&f, &u, 4); return f; }

/* ---- a handle that holds a sound (+0x10), as the arrow and the rock use it */
static uint32_t self, handle, message;
static float volume, pitch; static int rock, npitch, nvolume, nopen, nown, nland, nwall, holds;
int func_0010A464(uint32_t h) { memset((void *)(uintptr_t)h, 0, 0x60); handle = h; nopen++; volume = pitch = 1;
    poison(); return (int)h;
}
int func_00539200(uint32_t h) { CHECK(h == handle); poison(); return U(h, 0x10) != 0; }
int func_0025B860(uint32_t h, int frames, float v, float unused) {
    (void)unused; CHECK(h == handle && frames == 0 && U(h, 0x10) != 0); volume = v; nvolume++; poison(); return 0;
}
int func_0025B824(uint32_t h, float p) { CHECK(h == handle && U(h, 0x10) != 0); pitch = p; npitch++; poison(); return 0; }
static int let_go(uint32_t h) { CHECK(h == handle); U(h, 0x10) = 0; nopen--; poison(); return (int)h; }
int func_0025B874(uint32_t h) { return let_go(h); }
int func_0025B84C(uint32_t h) { return let_go(h); }

/* ---- an arrow is shot */
void func_004E19C8(uint32_t arrow);
float DAT_004e1ab4 = 0.03f, DAT_004e1ad0 = 1.1f; uint32_t DAT_004e1ab8 = 0, DAT_004e1acc = 0x6F5988, _DAT_004e1ad4 = 0x3E19999A;
char s_SE_Arrow_FLY_004e1abc[] = "SE_Arrow_FLY", s_cf_004e1ad8[] = "SE_OBJ_AW_SHOT";
_Alignas(4) char s_333_SE_EN_AW_SHOT_004e1ae8[] = "333?SE_EN_AW_SHOT";             /* 0.7, then the name */
static int kind, nspeed;
int func_004D80A4(uint32_t at, uint32_t angle, float speed) {
    CHECK(at == self + 0x3DC && angle == 0x4000 && speed == DAT_004e1ab4); nspeed++; poison(); return 0;
}
int func_00150A84(uint32_t s, uint32_t name, uint32_t h) {
    CHECK(s == self);
    if (rock) {
        CHECK(NAME(name, "SE_GoroIwa_LAND") && h == handle); nland++; U(h, 0x10) = holds ? 0x77 : 0;
    } else if (h != 0) {
        CHECK(NAME(name, "SE_Arrow_FLY") && h == handle); U(h, 0x10) = holds ? 0x77 : 0;
    } else {
        CHECK(kind == 1 ? NAME(name, "SE_EN_AW_SHOT") : NAME(name, "SE_OBJ_AW_SHOT"));
        CASE(kind, U(handle, 0x10) == 0x77 && volume == (kind == 1 ? 0.7f : 0.15f) && pitch == 1.1f); nown++;
    }
    poison(); return 0;
}
static void arrow(void) {
    for (int i = 0; i < 12; i++) {
        self = mem(); kind = i / 2; holds = i & 1; H(self, 0x2C) = (uint16_t)kind; U(self, 0x3E8) = 0x4000; F(self, 0x3E0) = 5;
        rock = nspeed = npitch = nvolume = nopen = nown = 0; poison(); func_004E19C8(self);
        int links = kind == 0 || kind == 4, set = holds && !links;
        CASE(i, nspeed == links && F(self, 0x3E0) == (links ? 0 : 5));
        CASE(i, nopen == 0 && npitch == set && nvolume == set && nown == set);
    }
}

/* ---- a rock touches something */
int func_0033EE60(uint32_t rock_, uint32_t message_);
static uint32_t actors = 0x100, type_ = 0xD9, guard = 1, tag;
uint32_t DAT_0033f098, DAT_0033f09c, DAT_0033f0a0, DAT_0033f0a4, DAT_0033f0a8 = 0x6F5D5C, DAT_0033f0b0 = 0x6F5988;
uint32_t DAT_0033f0b4 = 0x3F34FDF4, DAT_0033f0b8 = 0, _DAT_0033f0bc = 0x3E428F5C, DAT_0033f0d4 = 0x3DCCCCCD,
    _DAT_0033f0d8 = 0x3D75C28F;
float DAT_0033f0ac = 1, DAT_0033f0d0 = 5, DAT_0033f0f0 = 10;
char s_cf_0033f0c0[] = "SE_GoroIwa_LAND", s_u_SE_GoroIwa_HIT_WALL_0033f0da[] = "u=SE_GoroIwa_HIT_WALL";
static int answer; static float loud[2];
int func_00100174(uint32_t g) { (void)g; CHECK(!"called"); return 0; }
int func_00588BE4(uint32_t a) { (void)a; CHECK(!"called"); return 0; }
int func_001BF70C(uint32_t a) { (void)a; CHECK(!"called"); return 0; }
uint32_t func_0052FBA0(uint32_t m, uint32_t h) { CHECK(m == 0x100 + 0x3DBBC && h == 0x2828); poison(); return 0; }
int func_001507A8(uint32_t s, uint32_t m) { CHECK(s == self && m == message); poison(); return answer; }
int func_0052108C(uint32_t s) { CHECK(s == self); loud[0] = volume; poison(); return answer; }
int func_0014DBF4(uint32_t s, uint32_t name, uint32_t at, uint32_t h) {
    CHECK(s == self && at == message + 0x10 && h == handle && NAME(name, "SE_GoroIwa_HIT_WALL"));
    U(h, 0x10) = holds ? 0x77 : 0; nwall++; poison(); return 0;
}
static void rolls(void) {
    static const float DEPTH[] = {3, 0.2f, 0.19f, 0.15f, 0.07f, 0.06f, 0.05f, 0, -0.0f, -0.01f, -0.3f, -4.84f},
        UP[] = {1, 0.708f, 0.7f, 0.1f, 0.09f, 0, -1};
    DAT_0033f098 = w(&actors); DAT_0033f09c = w(&type_); DAT_0033f0a0 = w(&guard); DAT_0033f0a4 = w(&tag); rock = 1;
    for (int i = 0; i < 12 * 7 * 4 * 2; i++) {
        float depth = DEPTH[i % 12], up = UP[i / 12 % 7]; int k = i / 84 % 4; holds = i / 336 == 0; answer = i & 1;
        self = mem(); message = mem(); F(message, 4) = 0.25f; F(message, 8) = up; F(message, 0xC) = 0.5f;
        U(message, 0x14) = 0x1414;
        F(message, 0x1C) = depth; H(message, 0x20) = (uint16_t)(0x20 + k); U(message, 0x28) = 0x2828; F(self, 0x3E0) = 9;
        nopen = nland = nwall = nvolume = 0; volume = 1; poison(); int r = func_0033EE60(self, message);
        int ground = k < 3 || up > 0.707f, wall = up < 0.1f, land = ground && depth > 0.19f, hit = wall && depth > 0.06f;
        CASE(i, r == answer && nopen == 0 && nland == land && nwall == hit && nvolume == (holds ? land + hit : 0));
        CASE(i, loud[0] == (land && holds && depth * 5 < 1 ? depth * 5 : 1));
        if (hit) CASE(i, volume == (holds && depth * 10 < 1 ? depth * 10 : 1));
        CASE(i, F(self, 0x3E0) == (ground ? 0 : 9) && F(self, 0x490) == (ground ? up : 0) && F(self, 0x49C) == (wall ? up : 0));
        CASE(i, U(self, 0x4C8) == (answer ? 0x1414u : 0u));
    }
}

/* ---- a list on the lower screen */
void func_0045B450(uint32_t list, uint32_t drawer, uint32_t how);
uint32_t DAT_0045b5ec = 0x714C88, DAT_0045b600 = 0x6F5988, DAT_0045b604 = 0x714CA0, DAT_0045b610 = 0x42F00000,
    DAT_0045b614 = 0x714C8C;
float DAT_0045b608 = -160, DAT_0045b60c = 0; char s_W_HeadLine_00_0045b5f0[] = "W_HeadLine_00";
static uint32_t list, layout, window, pane, inside, child, drawer, how;
static float x, y; static int nback, nchild;
static uint32_t t_window(uint32_t p) { CHECK(p == window); poison(); return DAT_0045b5ec; }
static uint32_t t_pane(uint32_t p) { CHECK(p == pane); poison(); return DAT_0045b604; }
static uint32_t t_inside(uint32_t p) { CHECK(p == inside); poison(); return DAT_0045b614; }
static int c_draw(uint32_t c, uint32_t d, uint32_t h) {
    CHECK(c == child && d == drawer && h == how); nchild++; poison(); return 0;
}
uint32_t func_005229AC(uint32_t l, uint32_t name) { CHECK(l == layout && NAME(name, "W_HeadLine_00")); poison(); return pane; }
float func_00568B68(uint32_t p) { CHECK(p == pane); poison(); return x; }
float albw_lyt_vtx_pos_y(const unsigned char *p) { CHECK(w(p) == pane); poison(); return y; }
int func_0023248C(uint32_t l, uint32_t d, uint32_t h) {
    CHECK(l == list && d == drawer && h == how); nback++; poison(); return 0;
}
static void draws(void) {
    static const float X[] = {-160, -160.5f, -80, -0.5f, 0, 10, -400},
        Y[] = {120, 120.5f, 121, 200, 119, 0, -0.0f, -50, -500};
    uint32_t vt = mem();
    window = mem(); pane = mem(); inside = mem(); child = mem(); layout = mem(); list = mem(); drawer = mem(); how = mem();
    U(window, 0) = vt; U(vt, 0) = FN(t_window); U(pane, 0) = vt + 0x20; U(vt, 0x28) = FN(t_pane); U(inside, 0) = vt + 0x40;
    U(vt, 0x48) = FN(t_inside); U(child, 0) = vt + 0x60; U(vt, 0x70) = FN(c_draw); U(layout, 0) = window;
    U(window, 0x10) = inside; U(list, 0x1C) = layout; U(list, 0x54) = 8; U(list, 0x4C) = child + 8;
    U(child, 0xC) = list + 0x48; U(how, 0xC0) = drawer;
    for (int i = 0; i < 7 * 9 * 4; i++) {
        x = X[i % 7]; y = Y[i / 7 % 9]; B(pane, 0x46) = (uint8_t)(i / 63 & 1); U(child, 0x18) = i / 126 ? 2 : 5;
        nback = nchild = 0; poison(); func_0045B450(list, drawer, how);
        int in = !B(pane, 0x46) || (x >= -160 && x < 0 && y <= 120);
        CASE(i, nback == in && nchild == (in && i / 126));
    }
}

static void *run_all(void *z) { arrow(); rolls(); draws(); return z; }
int main(void) {
    setvbuf(stdout, NULL, _IONBF, 0); CHECK(f_of(0x3E19999A) == 0.15f);
#if defined(__x86_64__)
    pthread_attr_t a; pthread_t t; pthread_attr_init(&a); pthread_attr_setstack(&a, lowalloc(1 << 20), 1 << 20);
    if (pthread_create(&t, &a, run_all, NULL)) return 2;
    pthread_join(t, NULL);
#else
    run_all(NULL);
#endif
    if (!fails) printf("found_11: ok\n");
    return fails != 0;
}
