/* Checks for the last nine indirect calls that had lost an argument in the converted texts (BOOT_LOG 243, listed in 228):
 * the called function has to get what the ARM code passes it.
 *   004762C4 (EU 0047629C) the label of a floor's button on the dungeon map: (pane, text, 0), issue #75
 *   003B1740, 003B2718, 003B8C28, 003B99B8, states of Shadow Link that choose the next one: (this, state, 1)
 *   00490CD0, sead's print formatter: (stream, text, length)
 *   0055DA84, 0055DB00, queued starts of an animation: (object, animation, frames of the transition)
 *   0040A588, the sound editor's file hook: (hook, label, "wsd", type, 0)
 * Expected values from the EU disassembly. poison() (poison.h) makes a missing argument a known wrong value. On -m64 the texts
 * go through tools/ptr32.py --native, as tools/link64.sh does it, and run on a stack below 4 GiB. */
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
#define S(o, off) (*(int16_t *)(uintptr_t)((o) + (off)))
#define B(o, off) (*(uint8_t *)(uintptr_t)((o) + (off)))
static uint32_t mem(void) { return w(lowalloc(0x2000)); }

/* the called functions: what they got */
static uint32_t got[5], first[5]; static int n; static uint32_t answer;
static uint32_t three(uint32_t a, uint32_t b, uint32_t c) { got[0] = a; got[1] = b; got[2] = c; n++; return answer; }
static uint32_t five(uint32_t a, uint32_t b, uint32_t c, uint32_t d, uint32_t e) {
    got[0] = a; got[1] = b; got[2] = c; got[3] = d; got[4] = e;
    if (!n++) memcpy(first, got, sizeof got);
    poison();
    return answer;
}
#define GOT(a, b, c) (n == 1 && got[0] == (uint32_t)(a) && got[1] == (uint32_t)(b) && got[2] == (uint32_t)(c))
#define NEVER(name) int name(void) { CHECK(0); return 0; }

/* ---- the floors of the dungeon map */
void func_004762C4(uint32_t button, uint32_t b, uint32_t c, uint32_t d);
char s_FloorNum_B_d_00476424[] = "FloorNum_B%d", s_FloorNum__dF_00476414[] = "FloorNum_%dF", s_Gm_FloorNumberT_00476434[] = "Gm_FloorNumberT";
char s_cf_00476414[1], s_cf_00476424[1];
uint32_t DAT_0047640c = 0x006F5988, DAT_00476410 = 0x006F5B94, DAT_00476444, DAT_00476448, DAT_00476450 = 0x3FC00000;
float DAT_0047644c = 1, DAT_00476454 = 0.5f, fRam00476458 = 0.75f;
static uint32_t format, number, text, nothing; static int found; static float scale;
int func_004994B0(int s, uint32_t f, uint32_t v, uint32_t x, ...) { (void)s; (void)x; format = f; number = v; poison(); return 0; }
int func_005826A4(int manager, uint32_t *out, uint32_t *file, uint32_t *label) {
    CHECK(manager == 0x700 && file[1] == w(s_Gm_FloorNumberT_00476434) && label[0] == 0x006F5B94);
    out[0] = found ? text : 0; poison(); return found;
}
float func_00583678(uint32_t *t, uint32_t *font, void *x, float one) { (void)x; CHECK(t[0] == got[1] && w(font) == 0x900 && one == 1); return scale; }
static void floors(void) {
    uint32_t button = mem(), pane = mem(), vt = mem(), manager = mem(), none = mem();
    text = mem(); nothing = 0x4440;
    U(vt, 0x5C) = w(three); U(pane, 0) = vt; U(pane, 0xB4) = 0x900; F(pane, 0x10C) = 40; F(pane, 0x110) = 20;
    U(manager, 0) = 0x700; DAT_00476444 = manager; U(none, 0) = nothing; DAT_00476448 = none; U(button, 0xA4) = pane;
    static const struct { int floor, found; const char *format; uint32_t number; float scale, wide; } T[] = {
        {5, 1, s_FloorNum__dF_00476414, 5, 0.5f, 40}, {-1, 1, s_FloorNum_B_d_00476424, 1, 1, 40},
        {3, 0, s_FloorNum__dF_00476414, 3, 1.25f, 30}, {12, 1, s_FloorNum__dF_00476414, 12, 2, 20}};
    for (unsigned i = 0; i < sizeof T / sizeof *T; i++) {
        U(button, 0xB0) = (uint32_t)T[i].floor; found = T[i].found; scale = T[i].scale; n = 0;
        F(pane, 0xB8) = F(pane, 0xBC) = 0; B(pane, 0xF4) = 1;
        poison(); func_004762C4(button, 0, 0, 0);
        CHECK(format == w(T[i].format) && number == T[i].number);
        CHECK(GOT(pane, T[i].found ? text : nothing, 0));
        CHECK(F(pane, 0xB8) == T[i].wide && F(pane, 0xBC) == 20 && B(pane, 0xF4) == 5);
    }
    n = 0; U(button, 0xB0) = 0; func_004762C4(button, 0, 0, 0);          /* no floor, no pane: nothing to do */
    U(button, 0xB0) = 5; U(button, 0xA4) = 0; func_004762C4(button, 0, 0, 0); CHECK(n == 0);
}

/* ---- enemies */
uint32_t func_003B1740(uint32_t self); uint32_t func_003B2718(uint32_t self); uint32_t func_003B8C28(uint32_t self); uint32_t func_003B99B8(uint32_t self);
uint32_t DAT_003b17fc = 0x11, DAT_003b8de0 = 0x10, DAT_003b8de4 = 0; float DAT_003b1800 = 2, DAT_003b8de8 = 0, DAT_003b9a5c = 0;
static uint32_t rnd, limit; static int n130;
int func_0058A7D4(void) { return 0x5A7D4; }
uint32_t func_00111A64(uint32_t *random) { CHECK(w(random) == 0x5A7D4); poison(); return rnd; }
int func_00383E8C(int a) { (void)a; poison(); return 0; }
int func_0051D2CC(int *a, int b, float x) { (void)a; (void)b; CHECK(x == 2); return 0; }
int func_00543170(int a) { (void)a; return 0; }
static uint32_t vt_d4(uint32_t self) { (void)self; return limit; }
static uint32_t vt_130(uint32_t self) { (void)self; n130++; return 0; }
static void enemies(void) {
    uint32_t self = mem(), vt = mem(), owner = mem(), x = mem(), y = mem();
    limit = mem(); answer = 0x138138;
    U(self, 0) = vt; U(self, 0x48) = owner; U(vt, 0x138) = w(three); U(vt, 0xD4) = w(vt_d4); U(vt, 0x130) = w(vt_130);
    U(owner, 0x8DC) = x; U(x, 0x14) = y; F(y, 0x10) = -1; F(y, 8) = -1;
    static const struct { uint32_t (*f)(uint32_t); uint32_t rnd, state; } T[] = {
        {func_003B1740, 0xFFFFFFFF, 2}, {func_003B1740, 0, 1}, {func_003B8C28, 0, 2}, {func_003B8C28, 0xFFFFFFFF, 1},
        {func_003B99B8, 0, 2}, {func_003B99B8, 0xFFFFFFFF, 1}};
    for (unsigned i = 0; i < sizeof T / sizeof *T; i++) {
        rnd = T[i].rnd; n = 0; poison();
        CHECK(T[i].f(self) == answer); CHECK(GOT(self, T[i].state, 1));
    }
    for (int i = 0; i < 2; i++) {
        U(self, 0x90) = (uint32_t)i; rnd = 0; n = n130 = 0; poison();
        CHECK(func_003B2718(self) == answer); CHECK(GOT(self, i ? 12 : 10, 1)); CHECK(n130 == 1 && S(self, 0x60) == 30);
    }
}

/* ---- the print formatter */
uint32_t func_00490CD0(uint32_t *state, uint8_t *out);
static void print(void) {
    uint32_t st = mem(), stream = mem(), vt = mem(), t = mem(), out = mem();
    U(stream, 0) = vt; U(vt, 8) = w(three);
    strcpy((char *)(uintptr_t)t, "Link %d"); U(st, 0) = t; U(st, 4) = stream; U(st, 8) = 0; U(st, 12) = 7;
    n = 0; poison(); func_00490CD0((uint32_t *)(uintptr_t)st, (uint8_t *)(uintptr_t)out);
    CHECK(GOT(stream, t, 5)); CHECK(!strcmp((char *)(uintptr_t)out, "%d"));
    strcpy((char *)(uintptr_t)t, "9%%"); U(st, 8) = 0; U(st, 12) = 3; U(st, 16) = 0;
    n = 0; poison(); func_00490CD0((uint32_t *)(uintptr_t)st, (uint8_t *)(uintptr_t)out); CHECK(GOT(stream, t, 2));
}

/* ---- the queued starts of an animation */
void func_0055DA84(uint32_t command, uint32_t scene); uint32_t func_0055DB00(uint32_t command, uint32_t scene);
int func_001FE944(int a, uint32_t b, int c) { three((uint32_t)a, b, (uint32_t)c); return 0; }
int func_001FEA20(int a, uint32_t b) { three((uint32_t)a, b, 0); return 0x20; }
static void commands(void) {
    uint32_t c = mem(), scene = mem(), o[4], vt = mem();
    U(vt, 4) = w(three); F(c, 0x18) = 0.25f; F(c, 0x1C) = 3; U(c, 0x14) = 17;
    for (uint32_t i = 0; i < 4; i++) { o[i] = mem(); U(o[i], 0) = vt; U(scene, 0x18A4 + 4 * i) = o[i]; }
    for (uint32_t i = 0; i < 4; i++) {
        U(c, 0xC) = i; U(c, 0x10) = 0x20 + i; n = 0; poison(); func_0055DA84(c, scene);
        CHECK(GOT(o[i], 0x20 + i, 17)); CHECK(F(o[i], 0x18) == 0.25f && F(o[i], 0x1C) == 3);
    }
    U(c, 0x10) = 0x40009; n = 0; func_0055DA84(c, scene); CHECK(GOT(o[3], 9, 17) && F(o[3], 0x20) == 0.25f);
    for (uint32_t i = 0; i < 6; i++) {
        uint32_t p = scene + 0x1458 + i * 0x4C; U(p, 0) = vt;
        U(c, 0xC) = i; U(c, 0x10) = 0x100030 + i; n = 0; poison(); func_0055DB00(c, scene);
        CHECK(GOT(p, 0x30 + i, 17)); CHECK(F(p, 0x18) == 0.25f && F(p, 0x1C) == 3);
    }
}

/* ---- the sound editor's hook */
int func_0040A588(uint32_t player, uint32_t sound, uint32_t *a, uint32_t *b, int c, uint32_t d, uint32_t *e);
uint32_t DAT_0040a7c0 = 0xC0, DAT_0040a7c4 = 0xC4, DAT_0040a7c8 = 0xC8;
int func_0056CAD4(int archive, uint32_t id) { CHECK(archive == 0x44 && id == 0xAC); poison(); return 0x777; }
int func_00569D88(int *m, uint32_t id) { (void)m; CHECK(id == 0x33); return 0; }
NEVER(func_004134E4) NEVER(func_00413D54) NEVER(func_0041DD74) NEVER(func_0041DDF4) NEVER(func_0041DEEC) NEVER(func_0056C9A4)
static void hook(void) {
    uint32_t player = mem(), sound = mem(), h = mem(), vt = mem(), a = mem(), b = mem();
    U(player, 4) = 0x44; U(player, 0x114) = h; U(h, 0) = vt; B(h, 4) = 1; U(vt, 0x10) = w(five);
    U(sound, 0x10) = mem(); U(sound, 0xAC) = 0xAC; U(a, 0) = 0x33; answer = 0; n = 0; poison();
    CHECK(func_0040A588(player, sound, (uint32_t *)(uintptr_t)a, (uint32_t *)(uintptr_t)b, 0, 0, NULL) == 7);
    CHECK(n == 2);
    CHECK(first[0] == h && first[1] == 0x777 && first[2] == 0xC0 && first[3] == 0xC4 && first[4] == 0);
    CHECK(got[0] == h && got[1] == 0x777 && got[2] == 0xC0 && got[3] == 0xC8 && got[4] == 0);
}

static void *all(void *arg) {
    int k = 0;
    floors(); printf("  floors: %d failures\n", fails - k); k = fails;
    enemies(); printf("  enemies: %d\n", fails - k); k = fails;
    print(); printf("  print: %d\n", fails - k); k = fails;
    commands(); printf("  commands: %d\n", fails - k); k = fails;
    hook(); printf("  hook: %d\n", fails - k);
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
    printf("dropped_args_test: %s (%d failures)\n", fails ? "FAILED" : "ok", fails);
    return fails != 0;
}
