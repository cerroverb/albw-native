/* Functions whose C or C++ source gives the game's machine code with the game's compiler and still does something else on the PC
 * (BOOT_LOG 250), expected values from the EU disassembly:
 *   0054CA3C and its five sisters: is the button of item 4..9 up again (a made-up body of 0054CE64 stood in the sources);
 *   00459ECC, 0045A89C: hand the screen to 0045A090 (EU 459ECC, 45A89C bleq with r0 untouched; the sources an unset variable);
 *   0058D794: an answer, 0 without a game (EU 58D77C mov r0, #0; the source is a void);
 *   0041C888: goes through the list that 0041C81C gives, telling each the range even if it leaves the list meanwhile (EU 41C908
 *            loads the next link before 41C91C blx); the converted text went through the game's address of that list.
 * poison() (poison.h) makes a missing argument a known wrong value. */
#include <pthread.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include "lowmem.h"
#include "poison.h"

static int fails;
#define CHECK(c) do { if (!(c)) { printf("FAIL %s:%d %s\n", __FILE__, __LINE__, #c); fails++; } } while (0)
static uint32_t w(const void *p) { return (uint32_t)(uintptr_t)p; }
#define U(o, off) (*(uint32_t *)(uintptr_t)((o) + (off)))
#define B(o, off) (*(uint8_t *)(uintptr_t)((o) + (off)))
static uint32_t mem(void) { return w(lowalloc(0x2000)); }

/* ---- the buttons of items */
uint32_t data_00712468;
int func_0054CA3C(uint32_t), func_0054CF24(uint32_t), func_0054CD88(uint32_t), func_0054CC2C(uint32_t), func_0054CAB4(uint32_t), func_0054CBB4(uint32_t);
/* EU 54CE3C..54CE68: 0x10 or 8, the slot that has the item (+0x10 -> +0x694 + 0x11, + 0x1D), 0 for none */
int func_0054CE64(uint32_t p, int item) {
    uint32_t slots = U(p, 0x10) + 0x694;
    int r = (int8_t)B(slots, 0x11) == item ? 0x10 : (int8_t)B(slots, 0x1D) == item ? 8 : 0;
    poison();
    return r;
}
static void buttons(void) {
    int (*const F[])(uint32_t) = {func_0054CA3C, func_0054CF24, func_0054CD88, func_0054CC2C, func_0054CAB4, func_0054CBB4};
    uint32_t p = mem(), link = mem(), pad = mem(), sys = mem();
    U(p, 0x10) = link; U(p, 0x14) = pad; data_00712468 = sys;
    for (int item = 4; item < 10; item++)
        for (int slot = 0; slot < 3; slot++) {
            uint32_t own = slot == 0 ? 0x10 : slot == 1 ? 8 : 0;
            B(link, 0x694 + 0x11) = slot == 0 ? item : 0xFF; B(link, 0x694 + 0x1D) = slot == 1 ? item : 3;
            for (uint32_t held = 0; held < 0x40; held++)                    /* every set of six buttons */
                for (int stop = 0; stop < 2; stop++) {
                    U(pad, 0x10C) = held; B(sys, 0x23) = stop; poison();
                    CHECK(F[item - 4](p) == (own && !(held & own) && !stop));
                }
        }
}

/* ---- the screen with the save files */
void func_00459ECC(uint32_t), func_0045A89C(uint32_t);
uint32_t data_007139B8[2], data_00713998[2], data_007142B0;
static uint32_t screen; static int again, started, text, nsound[2], shown, asked;
void func_0045A090(uint32_t s) { CHECK(s == screen); again++; poison(); }
void func_0066D544(uint32_t sm, int state) { CHECK(sm == screen + 0x1A0 && state == 1); started++; poison(); }
int func_0066E58C(uint32_t t, int n) { CHECK(t == 0x5000u + 0x100u * (uint32_t)text + 0xC8 && n == 0xE); shown++; poison(); return 0; }
void func_0012C790(uint32_t x) { CHECK(x == 0x61 || x == 0x62); nsound[x - 0x61]++; poison(); }
int func_00459280(uint32_t s) { CHECK(s == screen); asked++; poison(); return 0; }
void func_002DFB38(uint32_t x) { CHECK(x == 0x77); asked += 10; poison(); }
static void files(void) {
    data_007139B8[1] = 0x1111; data_00713998[1] = 0x2222; data_007142B0 = 0x77;
    for (int which = 0; which < 2; which++)
        for (int state = -1; state < 4; state++)
            for (int n = 0; n < 5; n++) {
                screen = mem(); B(screen, 0x1A4) = (uint8_t)state; U(screen, 0x230) = (uint32_t)n; text = n < 3 ? n : 0;
                for (int i = 0; i < 3; i++) U(screen, 0x1E4 + 4 * i) = 0x5000u + 0x100u * (uint32_t)i;
                U(screen, 0x1D0) = 0x61; U(screen, 0x1D4) = 0x62; U(screen, 0x210) = 5;
                again = started = shown = asked = nsound[0] = nsound[1] = 0; poison();
                (which ? func_0045A89C : func_00459ECC)(screen);
                CHECK(U(screen, 0x1FC) == (which ? 0x2222u : 0x1111u) && U(screen, 0x210) == 0xFFFFFFFFu && asked == 11);
                CHECK(again == (state == 2) && started == (state == 0));
                CHECK(shown == !which && nsound[0] == which && nsound[1] == which);
            }
}

/* ---- the three numbers of a game that is being played */
int func_0058D794(uint32_t, uint8_t *, uint8_t *, uint8_t *);
static int sum;
_Bool func_0057559C(uint32_t p, uint8_t *a, uint8_t *b, uint8_t *c) { CHECK(p == 0x5AFE); *a = 1; *b = 2; *c = 3; return sum; }
static void numbers(void) {
    uint32_t p = mem(); uint8_t *n = lowalloc(4);
    n[0] = n[1] = n[2] = 9; U(p, 0x124) = 0; poison();
    CHECK(func_0058D794(p, n, n + 1, n + 2) == 0 && !n[0] && !n[1] && !n[2]);
    U(p, 0x124) = 0x5AFE;
    for (sum = 0; sum < 2; sum++) { poison(); CHECK(func_0058D794(p, n, n + 1, n + 2) == sum && n[0] == 1 && n[1] == 2 && n[2] == 3); }
}

/* ---- "this memory is going away" */
void func_0041C888(uint32_t, uint32_t, uint32_t);
uint32_t DAT_0041c96c, DAT_0041c970, DAT_0041c974;                          /* the converted text's: the game's own place, never filled */
int func_00100174(uint32_t g) { uint32_t was = U(g, 0); U(g, 0) = 1; poison(); return !was; }
static uint32_t list, who[3]; static int told[3], leave;
uint32_t func_0041C81C(void) { poison(); return list; }
static void link_in(uint32_t node) { uint32_t end = list + 4; U(node, 0) = end; U(node, 4) = U(end, 4); U(U(end, 4), 0) = node; U(end, 4) = node; }
static void gone(uint32_t self, uint32_t from, uint32_t to) {
    int i = 0;
    while (i < 3 && who[i] != self) i++;
    CHECK(i < 3 && from == 0x4000 && to == 0x4800);
    told[i % 3]++;
    if (i == leave) { uint32_t a = U(self, 4), b = U(self, 8); U(b, 0) = a; U(a, 4) = b; U(self, 4) = U(self, 8) = 0xDEAD0000; }
    poison();
}
static void listeners(void) {
    uint32_t vt = mem(), game = mem(), guard = mem();
    U(vt, 8) = w((void *)gone); DAT_0041c96c = guard; DAT_0041c974 = game; DAT_0041c970 = game + 4;
    for (int n = 0; n < 4; n++)
        for (leave = -1; leave < n; leave++) {
            list = mem(); U(list, 4) = U(list, 8) = list + 4;
            memset(told, 0, sizeof told);
            for (int i = 0; i < n; i++) { who[i] = mem(); U(who[i], 0) = vt; link_in(who[i] + 4); }
            poison(); func_0041C888(list, 0x4000, 0x800);
            for (int i = 0; i < 3; i++) CHECK(told[i] == (i < n));
        }
}

static void *all(void *x) { buttons(); files(); numbers(); listeners(); return x; }
int main(void) {
    pthread_attr_t a; pthread_t t;
    pthread_attr_init(&a); pthread_attr_setstack(&a, lowalloc(1 << 20), 1 << 20);
    if (pthread_create(&t, &a, all, 0)) { printf("FAIL no thread\n"); return 1; }
    pthread_join(t, 0);
    printf("matched_sources test (%zu-bit): %s\n", 8 * sizeof(void *), fails ? "FAIL" : "PASS");
    return fails != 0;
}
