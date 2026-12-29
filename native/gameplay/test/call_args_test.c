/* Checks for calls that had lost an argument, found by comparing every call of the linked sources with what the ARM code passes
 * and the called function reads (BOOT_LOG 245). A stand-in for the called function records what it is given.
 *   002760A4, 003425C4 the layers asked for the ground;  004F8774 the flags of an enemy's model;  003F9538, 003F6F80 the blocks
 *   given back when effects are unloaded;  002FD2CC the followed position for a camera rail;  004A6568 the name of a bone;
 *   00412404 the number of a sound file;  00414730 the strength of a filter;  0030F86C the bit of the race's state;
 *   00183AE8 the frames of a guard's transition;  00391CEC the mode of a switch's sounds;  003AEEB4, 003C1FC4 the buffers of a
 *   captured picture;  003C1C74 the depth to clear with;  0031D4FC, 0031D578 the alpha of a picture in the staff roll;
 *   003D029C where to write a size;  001E5884 the actor to compare with;  00138FE8, 001C09D0 the last two words of a request;
 *   005291BC, 00548B78, 004C9684 two floats that went as doubles;  004B7460 a fifth word read as the fourth;  00555CF8 the object
 * Not here: constructors and long updates with the same corrections (0021E578, 001B3C90, 00603A70, 002F9858, 00205310, 002F6A38,
 * 002D1418, 00248E68, 002FD784, 0034F96C, 004647C8, 0047DA54, 00481858, 004C9B74, 00211328).
 * And for integers that Ghidra took for floats and compared with a decimal no float equals (BOOT_LOG 246): 002035C8 the kinds 3
 * and 4 of EnemyBombZako, 0037A9E8 the kind 2 of the closing circle, 003425C4 "no ground".
 * Expected values from the EU disassembly. poison() (poison.h) makes a missing argument a known wrong value. Some old texts pass
 * all the same: 00138FE8 and 001C09D0 in the i386 program (by the place of a local), 00412404, 00414730, 0031D4FC, 0031D578 and
 * 00555CF8 on x86-64 (the values are in their registers). On -m64 the texts go through tools/ptr32.py --native, as
 * tools/link64.sh does it, and run on a stack below 4 GiB. */
#include <float.h>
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
#define NEVER(name) int name(void) { CHECK(0); return 0; }
#define QUIET(name) int name(void) { poison(); return 0; }
/* a pointer the function under test made on its own stack, a little above this frame */
#define ON_STACK(p) ((uintptr_t)(p) - (uintptr_t)__builtin_frame_address(0) < 0x800)

/* ---- the ground under a point */
float func_002760A4(uint32_t col, uint32_t *at, uint32_t mask);
uint32_t func_003425C4(uint32_t self);
float DAT_002761b0 = 1, DAT_002761b4 = 10, DAT_002761c0 = -FLT_MAX;
uint32_t DAT_002761b8, DAT_002761bc, DAT_002761c4, DAT_003426bc, DAT_003426b8;
float DAT_003426b4 = 0.25f;
static uint32_t world, layers; static int hit, nray, nblocked;
int func_004A8030(uint32_t mgr, uint32_t *ray, uint32_t mask) {
    CHECK(mgr == 0x1234 && ON_STACK(ray)); layers = mask; nray++; if (hit) F(world, 0x15B6C) = 2.5f;
    poison(); return hit;
}
int func_003418E0(uint32_t self, uint32_t *at, int x) { (void)self; (void)at; (void)x; nblocked++; poison(); return 1; }
static void ground(void) {
    uint32_t col = mem(), at = mem(), self = mem(); world = w(lowalloc(0x16000)); U(col, 0x38) = world; DAT_002761c4 = word(0x1234); DAT_003426bc = word(col);
    static const uint32_t M[] = {0xFFFFFFFF, 1, 0x20};
    for (int i = 0; i < 6; i++) {
        hit = i & 1; nray = 0; poison();
        float y = func_002760A4(col, (uint32_t *)(uintptr_t)at, M[i / 2]);
        CHECK(nray == 1 && layers == M[i / 2] && y == (hit ? 2.5f : -FLT_MAX));
    }
    for (hit = 0; hit < 2; hit++) {
        F(self, 0x6C) = 7; nray = nblocked = 0; poison();
        CHECK(func_003425C4(self) == self + 0x130 && nblocked == 5 && nray == 1 && layers == 0xFFFFFFFF && F(self, 0x134) == (hit ? 2.5f : 7));
    }
}

/* ---- the flags of an enemy's model */
void func_004F8774(uint32_t enemy, uint32_t a, int b, uint32_t c, uint32_t flags);
float DAT_004f87cc = -1;
static uint32_t entry[3], model_; static int nentry;
uint32_t func_0014E428(uint32_t e, uint32_t a, int b, uint32_t c, int d, int f, int g) { CHECK(e && a == 0x41 && b == 1 && c == 0x77 && d == 1 && f == 0 && g == 0); poison(); return model_; }
int func_004FC798(uint32_t list, uint32_t model, uint8_t *flags, float f) { entry[0] = list; entry[1] = model; entry[2] = *flags; CHECK(f == -1); nentry++; poison(); return 1; }
static void flags(void) {
    static const uint32_t T[][2] = {{11, 0xF}, {3, 7}, {0x108, 0xC}};
    for (int i = 0; i < 3; i++) {
        uint32_t e = mem(), prof = mem(); U(e, 0x2D0) = prof; U(prof, 0x1C8 + 4) = 0xABCD; model_ = mem(); nentry = 0; poison();
        func_004F8774(e, 0x40, 1, 0x77, T[i][0]);
        CHECK(nentry == 1 && entry[0] == e + 0x5A8 && entry[1] == model_ && entry[2] == T[i][1] && U(e, 0x40C) == model_ && U(e, 0x4E0) == 0xABCD);
    }
}

/* ---- effects are unloaded: each block goes back once, in the order of the ARM code */
void func_003F9538(uint32_t res, uint32_t heap, uint32_t a, int b);
uint32_t DAT_003f9990, DAT_003f9994;
static uint32_t heap_, given[40]; static int ngiven;
static uint32_t give(uint32_t heap, uint32_t block) { CHECK(heap == heap_); if (ngiven < 40) given[ngiven] = block; ngiven++; poison(); return 0; }
NEVER(func_0010BB14) NEVER(func_003F9A00) NEVER(func_00600660)
static void unload(void) {
    uint32_t want[40], res = mem(), head = mem(), sets = mem(), def = mem(), list = mem(), prims = mem(), shaders = mem(), vt = mem(); int n = 0;
    heap_ = mem(); U(heap_, 0) = vt; U(vt, 0xC) = w(give);
    U(res, 0xC) = head; U(head, 8) = 1; U(res, 0x18) = sets; U(sets, 0) = def; U(sets, 4) = list; U(def, 0x10) = 2;
    for (int i = 0; i < 2; i++) {
        uint32_t e = mem(); U(list, i * 8 + 4) = e;
        U(e, 0xB8) = want[n++] = 0x1000 + i; U(e, 0x134) = want[n++] = 0x2000 + i;
        if (i) { U(e, 0) = 1; U(e, 0x152 * 4) = 1; U(e, 0x18A * 4) = want[n++] = 0x3000; }
    }
    U(res, 0x20) = prims; U(res, 0x24) = 2;
    for (int i = 0; i < 2; i++) { uint32_t p = mem(); U(prims, i * 4) = p; U(p, 4) = want[n++] = 0x4000 + i; U(p, 8) = 1; want[n++] = p; }
    want[n++] = prims; want[n++] = sets;
    U(res, 0x28) = shaders; U(res, 0x2C) = 2;
    for (int i = 0; i < 2; i++) {
        uint32_t s = mem(); U(shaders, i * 4) = s;
        U(s, 0x14) = want[n++] = 0x5000 + i; U(s, 0x28) = want[n++] = 0x6000 + i; U(s, 0x3C) = want[n++] = 0x7000 + i; U(s, 0x50) = want[n++] = 0x8000 + i; want[n++] = s;
    }
    want[n++] = shaders; ngiven = 0; poison();
    func_003F9538(res, heap_, 0, 0);
    CHECK(ngiven == n); for (int i = 0; i < n; i++) CHECK(given[i] == want[i]);
}

/* ---- the camera: its rail reads the followed position */
void func_002FD2CC(uint32_t cam);
uint32_t DAT_002fd560, DAT_002fd564, DAT_002fd568 = 4, DAT_002fd56c, DAT_002fd570; float DAT_002fd574 = 0;
static float eye[3] = {1, 2, 3}, *eye_low; static uint32_t child_; static int nrail;
int func_0052E94C(uint32_t mgr, uint32_t *out) { (void)mgr; out[1] = w(eye_low); poison(); return 0; }
float func_004D7FBC(float *out, float *from, uint32_t a, uint32_t b, float f) { (void)a; (void)b; (void)f; out[0] = from[0] + 10; out[1] = from[1] + 20; out[2] = from[2] + 30; poison(); return 0; }
int func_005230BC(uint32_t child, float *move, float *look, float *follow) {
    CHECK(child == child_ && ON_STACK(move) && ON_STACK(look)); nrail++;
    if (!ON_STACK(follow)) CHECK(!"the followed position is missing"); else CHECK(follow[0] == 11 && follow[1] == 22 && follow[2] == 33);
    poison(); return 0;
}
int func_004905E0(float x) { (void)x; return 0; }
NEVER(func_005568B0)
static void camera(void) {
    uint32_t cam = mem(), a = mem(), b = mem(), scene = mem(); eye_low = lowalloc(16); memcpy(eye_low, eye, sizeof eye);
    U(a, 0x10) = mem(); DAT_002fd560 = word(a); U(b, 0x38) = scene; DAT_002fd564 = word(b); DAT_002fd56c = word(0); DAT_002fd570 = word(mem());
    U(cam, 0x70) = 3; child_ = scene + 0x183C + 3 * 4 * 4; nrail = 0; poison(); func_002FD2CC(cam);
    CHECK(nrail == 1 && F(cam, 0x38) == 1 && F(cam, 0x3C) == 2 && F(cam, 0x40) == 3);
}

/* ---- the bones that carry an actor's sounds and effects */
void func_004A6568(uint32_t link, uint32_t heap);
static uint32_t names[4], asked[4], bank; static int nasked;
int func_004A6B8C(uint32_t b) { CHECK(b == bank); poison(); return 2; }
uint32_t func_004A6B60(uint32_t b, int i) { CHECK(b == bank && i < 4); poison(); return names[i]; }
uint32_t func_0010CEE0(uint32_t n, uint32_t heap, uint32_t align) { (void)heap; (void)align; CHECK(n <= 0x40); poison(); return mem(); }
static uint32_t bone(uint32_t actor, uint32_t name) { (void)actor; if (nasked < 4) asked[nasked] = name; poison(); return 0x900 + (uint32_t)nasked++; }
static void bones(void) {
    uint32_t link = mem(), c = mem(), info = mem(), actor = mem(), vt = mem(); bank = word(info); U(link, 0xC) = c; U(c, 0xC) = bank; U(info, 0x14) = 4; U(info, 0x18) = 1;
    U(link, 0x10) = actor; U(actor, 0) = vt; U(vt, 8) = w(bone); names[1] = w("head"); names[3] = w("hand"); nasked = 0; poison();
    func_004A6568(link, 0x55);
    CHECK(nasked == 2 && asked[0] == names[1] && asked[1] == names[3]);
    uint32_t t = U(link, 0x2C); CHECK(U(t, 0) == 1 && U(t, 4) == 0x900 && U(t, 8) == 3 && U(t, 12) == 0x901);
}

/* ---- sound: is the file there already; the strength of a filter; a switch's sounds in a pause */
uint32_t func_00412404(uint32_t loader, uint32_t file, uint32_t stream, int a, int b);
void func_00414730(uint32_t sound, float f);
uint32_t func_00391CEC(uint32_t self, uint32_t mode);
uint32_t DAT_0041494c, DAT_00414950, DAT_00414954, DAT_00414958, DAT_00391f58, DAT_00391f5c, DAT_00391f60, DAT_00391f64, DAT_00391f68;
static uint32_t file_, mode_, self_; static float strength; static int nfile, nfilter, nmode, ncoeff;
static uint32_t there(uint32_t l, uint32_t file) { (void)l; file_ = file; nfile++; poison(); return file == 0x21 ? 0xF00D : 0; }
static void filter(uint32_t f, int type, uint32_t *out, float s) { CHECK(f && type == 2 && ON_STACK(out)); strength = s; nfilter++; out[0] = 0x11; poison(); }
int func_00569B0C(uint32_t a, uint32_t file, uint32_t *out) { (void)a; (void)out; CHECK(file == 0x22); poison(); return 0; }
int func_003DE438(uint32_t v, int on) { CHECK(v == 0x99 && on == 1); poison(); return 0; }
void func_003E1634(uint32_t v, uint32_t *c, float f) { (void)f; CHECK(v == 0x99 && c[0] == 0x11); ncoeff++; poison(); }
uint32_t func_0014E138(uint32_t self, uint32_t mode) { CHECK(self == self_); mode_ = mode; nmode++; poison(); return 0x66; }
NEVER(func_001022F4) NEVER(func_0010EE40) NEVER(func_003D2908) NEVER(func_0041252C) NEVER(func_003DE458) NEVER(func_003DE4E4) NEVER(func_003E11F0)
NEVER(func_003E176C) NEVER(func_00413810) NEVER(func_00414E2C) NEVER(func_001508C0) NEVER(func_00150A20) NEVER(func_0025B824) NEVER(func_0025B860)
NEVER(func_0039222C) NEVER(func_00539200) NEVER(func_00588BF0) QUIET(func_00581C5C) QUIET(func_0052FBA0) QUIET(func_00100174)
float func_0056D4D0(int a) { (void)a; CHECK(0); return 0; }
float func_00111610(int a, uint32_t *b) { (void)a; (void)b; CHECK(0); return 0; }
float func_00111764(int a, uint32_t *b) { (void)a; (void)b; CHECK(0); return 0; }
static void sounds(void) {
    uint32_t l = mem(), vt = mem(), s = mem(), f = mem(), base = mem(); U(l, 0) = vt; U(vt, 0x10) = w(there); nfile = 0;
    poison(); CHECK(func_00412404(l, 0x21, 0, 0, 0) == 0xF00D && nfile == 1 && file_ == 0x21);
    poison(); CHECK(func_00412404(l, 0x22, 0, 0, 0) == 0 && nfile == 2 && file_ == 0x22);
    B(s, 0x15) = 1; H(s, 0x20) = 0x20; U(s, 8) = 1; U(s, 0) = 0x99; B(s, 0x22) = 2; F(s, 0x3C) = 0.375f; DAT_00414954 = base; U(base, 0x74 + 2 * 4) = f;
    vt = mem(); U(f, 0) = vt; U(vt, 8) = w(filter); poison(); func_00414730(s, 0);
    CHECK(nfilter == 1 && strength == 0.375f && ncoeff == 1 && H(s, 0x20) == 0);
    DAT_00391f58 = word(0); DAT_00391f5c = word(0); DAT_00391f60 = word(1); DAT_00391f64 = mem();
    for (uint32_t m = 0; m < 3; m++) {
        self_ = mem(); B(self_, 0x530) = 1; B(self_, 0x531) = 1; U(self_, 0x119 * 4) = 0xFFFFFFFF; nmode = 0; poison();
        CHECK(func_00391CEC(self_, m) == 0x66 && nmode == 1 && mode_ == m);
    }
}

/* ---- the race; a guard */
uint32_t func_0030F86C(uint32_t self, uint32_t a, uint32_t b, int what);
uint32_t func_00183AE8(uint32_t self);
uint32_t DAT_0030f96c, DAT_0030f970; float DAT_0030f974 = 60;
uint32_t DAT_00183cb8, DAT_00183cbc, DAT_00183cc4; float DAT_00183cc0, DAT_00183cc8;
static uint32_t bits, change_[3], went; static int nchange, nturn;
int func_00523ABC(uint32_t state, uint32_t bit) { CHECK(state == 0x7777 && bit < 2); poison(); return bit < 2 && (bits >> bit & 1); }
int func_00523774(uint32_t state, uint32_t x) { (void)state; (void)x; poison(); return 0; }
float func_005237CC(uint32_t state) { (void)state; CHECK(0); return 0; }
static void change(uint32_t self, uint32_t anim, uint32_t frames) { change_[0] = self; change_[1] = anim; change_[2] = frames; nchange++; poison(); }
uint32_t func_00611198(uint32_t self, uint32_t next, int x) { (void)self; (void)x; went = next; return 0x44; }
int func_0051D2F4(uint32_t *angle, uint32_t to, uint32_t a, uint32_t b, float f) { (void)angle; (void)to; (void)a; (void)b; (void)f; nturn++; poison(); return 0; }
NEVER(func_00184440) QUIET(func_00184538) NEVER(func_001846B0) NEVER(func_00184B1C) NEVER(func_004BFE7C) NEVER(func_004C0350) NEVER(func_00520FC0)
static void people(void) {
    static const uint32_t T[][3] = {{0, 0, 0}, {1, 1, 1}, {2, 0, 0}, {3, 2, 2}};   /* bits of the state, answer, kind at +0x998 */
    DAT_0030f96c = word(0x7777);
    for (int i = 0; i < 4; i++) { uint32_t s = mem(); bits = T[i][0]; B(s, 0x998) = 9; poison(); CHECK(func_0030F86C(s, 0, 0, 0) == T[i][1] && B(s, 0x998) == T[i][2]); }
    DAT_00183cc4 = word(0);
    for (int i = 0; i < 2; i++) {
        uint32_t s = mem(), vt = mem(); U(s, 0) = vt; U(vt, 0xAC) = w(change); U(s, 0xFA * 4) = 5; U(s, 9 * 4) = i ? 6 : 5; nchange = nturn = 0; went = 0; poison();
        uint32_t r = func_00183AE8(s);
        CHECK(nchange == 1 && change_[0] == s && change_[1] == (i ? 2u : 0u) && change_[2] == 0xFFFFFFFF && nturn == i);
        CHECK(i ? r == 0 : r == 0x44 && went == 7);
    }
}

/* ---- pictures: a captured one, the depth of a buffer, the staff roll */
uint32_t func_003AEEB4(uint32_t self, uint32_t *what); uint32_t func_003C1FC4(uint32_t self, uint32_t *what, float f); uint32_t func_003C1C74(uint32_t self);
uint32_t func_0031D4FC(uint32_t self); uint32_t func_0031D578(uint32_t self, uint32_t a, uint32_t b, uint32_t c);
uint32_t DAT_003c2074, DAT_003c1cec, DAT_003c1cf0 = 0x3F800000, DAT_003c1cf4 = 0x80402010;
uint32_t DAT_0031d710, DAT_0031d718, DAT_0031d71c, DAT_0031d720, DAT_0031d724, DAT_0031d728, DAT_0031d72c, DAT_0031d730, DAT_0031d734; float DAT_0031d714 = 1;
static uint32_t cap, cap_[3], view, buf, clear_[3], pic; static float depth, alpha; static int ncap, nclear, nalpha;
static uint32_t capture(uint32_t self, uint32_t a, uint32_t b, uint32_t c) { CHECK(self == cap); cap_[0] = a; cap_[1] = b; cap_[2] = c; ncap++; poison(); return view; }
static uint32_t nothing(uint32_t self) { (void)self; poison(); return 0; }
static void clear(uint32_t self, uint32_t what, uint32_t colour, int stencil, float d) { CHECK(self == buf); clear_[0] = what; clear_[1] = colour; clear_[2] = (uint32_t)stencil; depth = d; nclear++; poison(); }
static void fade(uint32_t self, uint32_t x, float a) { CHECK(self == pic && x == 0); alpha = a; nalpha++; poison(); }
static uint32_t yes(uint32_t self, uint32_t x) { (void)self; (void)x; poison(); return 1; }
QUIET(func_00231ED0) QUIET(func_0048E128) QUIET(func_00549C10) NEVER(func_00231CE4) QUIET(func_003E35DC) QUIET(func_005FF064) QUIET(func_005FF314)
QUIET(func_00168E9C) QUIET(func_00169A80) QUIET(func_004CEAF0) QUIET(func_001157FC) QUIET(func_004CE804) NEVER(func_00352210)
static void pictures(void) {
    uint32_t vt = mem(), vt2 = mem(), a = mem(), b = mem(), self = mem(); cap = mem(); view = mem(); U(cap, 0) = vt; U(vt, 0) = w(capture); U(view, 0) = vt2; U(vt2, 0x14) = U(vt2, 0x28) = w(nothing);
    U(self, 0x1EC) = cap; U(a, 0x74) = view; DAT_003c2074 = word(a);
    for (uint32_t what = 0; what < 3; what += 2) { ncap = 0; poison(); func_003AEEB4(self, (uint32_t *)(uintptr_t)word(what)); CHECK(ncap == 1 && cap_[0] == 1 && cap_[1] == 1 && cap_[2] == 1); }
    ncap = 0; poison(); func_003C1FC4(self, (uint32_t *)(uintptr_t)word(2), 0); CHECK(ncap == 1 && cap_[0] == 1 && cap_[1] == 1 && cap_[2] == 1);
    buf = mem(); vt = mem(); U(buf, 0) = vt; U(vt, 0x14) = w(clear); a = mem(); U(a, 0x1C) = b; U(b, 0x11C) = buf; DAT_003c1cec = word(a);
    for (int i = 0; i < 2; i++) {
        self = mem(); B(self, 0x18D) = 1; U(self, 0x188) = i ? 0x10000000 : 0; nclear = 0; poison(); func_003C1C74(self);
        CHECK(nclear == 1 && clear_[0] == 2 && clear_[1] == 0x80402010 && clear_[2] == 0 && depth == 1);
    }
    a = mem(); vt = mem(); U(a, 0) = vt; U(vt, 8) = w(yes); b = w(lowalloc(0x3000)); U(b, 0x28D4) = a; DAT_0031d71c = word(b); DAT_0031d718 = word(mem()); DAT_0031d720 = word(1);
    DAT_0031d710 = mem(); DAT_0031d724 = mem(); DAT_0031d734 = mem();
    for (int i = 0; i < 2; i++) {
        self = mem(); pic = mem(); vt = mem(); U(pic, 0) = vt; U(vt, 0x18) = w(fade); U(self, 0x34) = pic; U(self, 0x38) = mem(); F(self, 0x44) = 0.625f; nalpha = 0;
        U(self, 0x2C) = word(w(nothing));                                       /* 0031D4FC: the step of its state first */
        poison(); if (i) func_0031D4FC(self); else func_0031D578(self, 0, 0, 0);
        CHECK(nalpha == 1 && alpha == 0.625f);
    }
}

/* ---- a StreetPass box, the number of a new actor, ice */
uint32_t func_003D029C(uint32_t *self, uint32_t prog, int a, uint32_t *id, uint8_t *b, uint32_t c, uint8_t *d, uint32_t e, int f, int g, uint32_t h, uint32_t i, uint32_t j);
void func_001E5884(uint32_t *list, uint32_t actor); void func_00138FE8(uint32_t self); uint32_t func_001C09D0(uint32_t self);
uint32_t DAT_003d06d0, DAT_003d06d4, DAT_003d06d8, DAT_003d06dc, DAT_003d06e0, DAT_003d06e4, DAT_003d06e8, DAT_001e5a48 = 0x3FFFFF, DAT_001e5a4c;
char ro_006F5988[4];
static uint32_t files_[4], req[6]; static int nfiles, nset, ndel, nreq, ncmp;
static uint32_t openfile(uint32_t *self, uint32_t prog, uint32_t file, uint32_t option, uint32_t *size) {
    CHECK(self[1] == 0x500 && prog == 0x500 && option == 8); if (nfiles < 4) files_[nfiles] = file; nfiles++;
    if (!ON_STACK(size)) CHECK(!"the pointer to the size is missing"); else *size = 0;
    poison(); return 0;
}
static uint32_t setdata(uint32_t *self, uint32_t prog, uint32_t a, uint32_t b, uint32_t c) { CHECK(self[1] == 0x500 && prog == 0x500 && a == 0 && b == 0 && c == 0); nset++; poison(); return 0x80000000; }
static uint32_t removebox(uint32_t *self, uint32_t prog, uint32_t file, uint32_t a, uint32_t b, uint32_t c) { CHECK(self[1] == 0x500 && prog == 0x500 && file == 11 && a == 0 && b == 0 && c == 0); ndel++; poison(); return 0; }
int func_003D0ACC(uint32_t self) { (void)self; poison(); return -1; }
QUIET(func_00110490) QUIET(func_001163A0) QUIET(func_003CEAF8) QUIET(func_003CEBE4) QUIET(func_003CF1FC) QUIET(func_003CFDB4) NEVER(func_003D0040) QUIET(func_003D077C)
NEVER(func_003D0874) QUIET(func_003D0B10) NEVER(func_003D1048) QUIET(func_003D35F8) QUIET(func_00564398)
static uint32_t same(uint32_t *test, uint32_t actor) { ncmp++; uint32_t n = 0; if (actor == POISON) CHECK(!"the actor is missing"); else n = U(actor, 0x2CC) == test[1]; poison(); return n; }
QUIET(func_0034CA20) NEVER(func_00150A84) NEVER(func_006571B4) NEVER(func_0065B7AC)
uint32_t func_0014E2A0(uint32_t a, uint32_t b, uint32_t c, uint32_t d, uint32_t e, uint32_t f) { req[0] = a; req[1] = b; req[2] = c; req[3] = d; req[4] = e; req[5] = f; nreq++; poison(); return 0; }
static void others(void) {
    uint32_t *box = lowalloc(0x1000), vt = mem(); box[0] = vt; U(vt, 8) = w(openfile); U(vt, 0x28) = w(setdata); U(vt, 0x24) = w(removebox); DAT_003d06d0 = mem(); poison();
    func_003D029C(box, 0x500, 1, lowalloc(16), 0, 0, 0, 0, 1, 1, 1, 1, 1);
    CHECK(nfiles == 3 && files_[0] == 11 && files_[1] == 12 && files_[2] == 13 && nset == 1 && ndel == 1);
    uint32_t *list = lowalloc(64), slots = mem(), a = mem(), b = mem(), c = mem(); DAT_001e5a4c = word(w(same)); U(a, 0x2CC) = 1; U(b, 0x2CC) = 2;
    list[0] = 8; list[1] = slots; list[2] = 2; U(slots, 0) = a; U(slots, 4) = b; list[3] = slots + 8; list[4] = 0x3FFFFF; poison(); func_001E5884(list, c);
    CHECK(U(slots, 8) == c && list[4] == 3 && ncmp >= 5);                       /* 1 and 2 are taken */
    for (int i = 0; i < 2; i++) {
        uint32_t s = mem(); U(s, 0x40C) = 7; U(s, 0x43C) = mem(); U(s, i ? 0x434 : 0x438) = 0xB0D1; nreq = 0; poison(); if (i) func_001C09D0(s); else func_00138FE8(s);
        CHECK(nreq == 1 && req[0] == s && req[1] == 0xB0D1 && req[2] == s + (i ? 0x47C : 0x440) && req[3] == (i ? 0x1200u : 0x1000u) && req[4] == 0 && req[5] == 0);
    }
}

/* ---- at the same height; the lights of a scene; a statue in the water */
uint32_t func_005291BC(uint32_t self, float *at, float reach); uint32_t func_00548B78(uint32_t self, float *at, float reach); void func_004C9684(uint32_t self, uint32_t kind);
void func_004B7460(uint32_t scene, uint32_t a, uint32_t b, uint32_t c, uint32_t which); int func_00555CF8(uint32_t self, float ground, float height, float tolerance);
float DAT_005292c0, DAT_005292c8 = 0.25f, DAT_005292cc, DAT_00548c7c, DAT_00548c84 = 0.25f, DAT_004c9768 = 0.25f;
uint32_t DAT_005292c4, DAT_005292d0, DAT_00548c80, DAT_00548c88, DAT_004c9754, DAT_004c9758 = 0x40, DAT_004c975c, DAT_004c9760, DAT_004c9764;
uint32_t DAT_004b7564, DAT_004b7568, DAT_004b756c, DAT_004b7570;
static float level[2]; static uint32_t looker, block_, lights; static int nlevel, nlight;
int func_0052114C(uint32_t self, float y, float offset) { CHECK(self == looker); level[0] = y; level[1] = offset; nlevel++; poison(); return 0; }
int func_00588BE4(uint32_t a) { (void)a; poison(); return 0x55; }
uint32_t func_0010983C(uint32_t a, uint32_t heap) { (void)a; (void)heap; poison(); return 1; }
uint32_t func_0010BAB4(uint32_t n) { CHECK(n == 0x1C); block_ = mem(); poison(); return block_; }
int func_0048C378(uint32_t list, int x, uint32_t cmd) { (void)list; (void)x; CHECK(cmd == block_); lights = U(cmd, 0x18); nlight++; poison(); return 0; }
int func_00687AF0(float *out, uint32_t *s) { (void)s; *out = 1; poison(); return 0; }
uint32_t *func_00689A2C(uint32_t *s, uint8_t *b, int n) { (void)n; s[0] = 0; s[1] = w(b); poison(); return s; }
QUIET(func_00688CA0)
_Bool func_0054EA70(float a, float b, float c) { CHECK(a == 3 && b == 1 && c == 0.5f); return b + c < a; }
static void heights(void) {
    uint32_t tab = w(lowalloc(0x1000)), at = mem(); DAT_005292c4 = DAT_00548c80 = tab; DAT_005292d0 = DAT_00548c88 = word(0); F(at, 4) = 2.5f;
    for (int i = 0; i < 2; i++) {
        looker = mem(); nlevel = 0; poison();
        uint32_t r = i ? func_00548B78(looker, (float *)(uintptr_t)at, 9) : func_005291BC(looker, (float *)(uintptr_t)at, 9);
        CHECK(r == 0 && nlevel == 1 && level[0] == 2.5f && level[1] == 0.25f);
    }
    uint32_t mgr = w(lowalloc(0x40000)), list = mem(), prey = mem(), vt = mem(); U(list, 0) = prey; U(prey, 0) = vt; U(vt, 0) = w(yes); F(prey, 0x3D4) = 1.75f; U(prey, 0x2CC) = 0x77;
    U(mgr, 0x3DBC0) = list; U(mgr, 0x40) = list + 4; DAT_004c9754 = word(mgr); DAT_004c975c = word(1); DAT_004c9764 = mem(); looker = mem(); nlevel = 0; poison();
    func_004C9684(looker, 0x55);
    CHECK(nlevel == 1 && level[0] == 1.75f && level[1] == 0.25f && B(looker, 0x990) == 0 && U(looker, 0x930) == 0x77);
    DAT_004b756c = word(0);
    for (uint32_t m = 0; m < 3; m++) { nlight = 0; poison(); func_004B7460(w(lowalloc(0x2000)), w(lowalloc(0x1A000)), 0x99, 0xBAD, m); CHECK(nlight == 1 && lights == m); }
    CHECK(func_00555CF8(mem(), 3, 1, 0.5f) == 1);
}

/* ---- an integer compared as one */
uint32_t func_002035C8(uint32_t self, uint32_t hit); uint32_t func_0037A9E8(uint32_t self, uint8_t *what);
float DAT_00203720 = 0, DAT_00203724 = 0.4f, DAT_0037acd0 = 0, DAT_0037acd4 = 1, DAT_0037acd8 = 1, DAT_0037ace8 = 1;
uint32_t DAT_00203728 = 0x15555555, DAT_0037acdc, DAT_0037ace0, DAT_0037ace4, DAT_0037acec, DAT_0037acf0, DAT_0037acf4, DAT_0037acf8;
static int nangle, nbase_, nplain; static uint32_t front;
int func_0068C690(float *v) { (void)v; nangle++; poison(); return 0; }
int func_0058E2B8(int *a) { (void)a; poison(); return 0x100; }
uint32_t func_004F4A68(uint32_t self, uint32_t hit) { CHECK(self && hit); nbase_++; return 0x4A; }
uint32_t func_00539418(uint32_t self, uint32_t m, float *v) { CHECK(self && m == 0x3344 && ON_STACK(v) && v[0] == 0 && v[1] == 0 && v[2] == 0); nplain++; return 0x94; }
static uint32_t draw(uint32_t self) { (void)self; front++; poison(); return 0; }
QUIET(func_0011593C) QUIET(func_0048B2A8) QUIET(func_00491AFC) QUIET(func_004928E8) QUIET(func_00494F50) QUIET(func_00494FFC) QUIET(func_00495028)
QUIET(func_00495080) QUIET(func_00495090) QUIET(func_004950C4) QUIET(func_00495130) QUIET(func_004952C0)
static void integers(void) {
    for (int kind = 0; kind < 6; kind++) {                                     /* 3 and 4 do not look where the hit came from */
        uint32_t self = mem(), h = mem(); B(self, 0x8C0) = (uint8_t)kind; U(self, 0x908) = 0x80000000; F(h, 8) = kind & 1 ? 0.1f : -0.1f; nangle = nbase_ = 0; poison();
        CHECK(func_002035C8(self, h) == 0x4A && nbase_ == 1);
        CHECK(kind == 3 || kind == 4 ? nangle == 0 && B(self, 0x924) == 0 : nangle == 2 && B(self, 0x924) == 1);
    }
    uint32_t g = mem(), vt = mem(); U(g, 0) = vt; for (uint32_t o = 0; o < 0x80; o += 4) U(vt, o) = w(draw);
    DAT_0037acdc = word(g); DAT_0037ace0 = word(mem()); DAT_0037acf0 = mem(); DAT_0037acf8 = mem();
    DAT_0037ace4 = mem(); U(DAT_0037ace4, 0) = mem(); U(U(DAT_0037ace4, 0), 0x1C) = mem(); DAT_0037acec = word(w(lowalloc(0x3000)));
    for (int kind = 1; kind < 4; kind++) {                                     /* 2 is the plain one */
        uint32_t self = mem(); uint8_t *what = lowalloc(16); what[0] = (uint8_t)kind; *(uint32_t *)(what + 4) = 0x3344; F(self, 0x1E4) = 0.5f; front = 0; nplain = 0; poison();
        uint32_t r = func_0037A9E8(self, what);
        CHECK(kind == 2 ? r == 0x94 && nplain == 1 && front == 0 : nplain == 0 && front > 0);
    }
}

static void *all(void *arg) {
    static const struct { const char *name; void (*run)(void); } T[] = {{"ground", ground}, {"flags", flags}, {"unload", unload}, {"camera", camera}, {"bones", bones},
        {"sounds", sounds}, {"people", people}, {"pictures", pictures}, {"others", others}, {"heights", heights}, {"integers", integers}};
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
    printf("call_args_test: %s (%d failures)\n", fails ? "FAILED" : "ok", fails);
    return fails != 0;
}
