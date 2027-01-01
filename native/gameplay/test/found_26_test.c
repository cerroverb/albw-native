/* Checks for a correction of BOOT_LOG 250: a comparison with the game's sign.
 *   0023A9A8: every third call one more thing while fewer than 30 pitches have been counted (EU 23B25C rsb r1, r1, #0x1e ;
 *            23B260 cmp r1, #0 ; 23B264 ble); the text had "not 30".
 * poison() (poison.h) makes a lost argument a known wrong value. On -m64 the texts go through tools/ptr32.py --native, as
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
#define F(o, off) (*(float *)(uintptr_t)((o) + (off)))
#define U(o, off) (*(uint32_t *)(uintptr_t)((o) + (off)))
static uint32_t mem(void) { return w(lowalloc(0x4000)); }

int func_0023A9A8(void);
uint32_t *piRam0023aa3c, *puRam0023aa40, *puRam0023aa48, *puRam0023aa4c, *DAT_0023b2e4, *DAT_0023b2ec, iRam0023aa44 = 8, uRam0023aa50 = 77;
float *DAT_0023b2e8;
static uint32_t list, slot, thing; static int made;
int func_005841A8(uint32_t of, uint32_t type, uint32_t key) { CHECK(of == list && type == 5 && key == 6); poison(); return (int)slot; }
int func_00100174(uint32_t *guard) { CHECK(guard == puRam0023aa48); poison(); return 1; }
int func_002DFF7C(uint32_t to) { CHECK(to); poison(); return 0; }
int func_0019B04C(uint32_t pool) { CHECK(pool == 55); poison(); return 1234; }
int func_00115C54(uint32_t to, uint32_t a, uint32_t b) {
    for (int i = 0; i < 3; i++) F(to, 4 * i) = F(a, 4 * i) + F(b, 4 * i);
    poison(); return 0;
}
int func_004C43E0(uint32_t all, uint32_t what) {
    CHECK(all == 66 && U(what, 0) == 1234 && F(what, 4) == 11 && F(what, 8) == 22 && F(what, 12) == 33);
    made++; poison(); return 9;
}
static int is(uint32_t self, uint32_t type) {
    CHECK(self == thing && type == w(puRam0023aa4c) && puRam0023aa4c[0] == 77); poison(); return 1;
}

static uint32_t *word(uint32_t v) { uint32_t *p = lowalloc(4); *p = v; return p; }
static void *all(void *unused) {
    (void)unused;
    uint32_t table = mem();
    float *at = lowalloc(12); at[0] = 10; at[1] = 20; at[2] = 30; DAT_0023b2e8 = at;
    list = mem(); U(list, 8) = 6; piRam0023aa3c = word(list); puRam0023aa40 = word(5); puRam0023aa48 = word(0); puRam0023aa4c = word(0);
    DAT_0023b2e4 = word(55); DAT_0023b2ec = word(66);
    slot = mem(); thing = mem(); U(slot, 0) = thing; U(thing, 0) = table; U(table, 0) = w((const void *)is);
    F(thing, 0x3D0) = 1; F(thing, 0x3D4) = 2; F(thing, 0x3D8) = 3;
    static const int N[] = {0, 29, 30, 31, 100};
    for (int i = 0; i < 5; i++) for (int tick = 0; tick < 3; tick++) {
        U(thing, 0x474) = (uint32_t)N[i]; U(thing, 0x478) = (uint32_t)tick; made = 0;
        poison(); func_0023A9A8();
        CASE(10 * i + tick, made == (tick == 2 && N[i] < 30));
        CASE(10 * i + tick, U(thing, 0x478) == (tick == 2 ? 0u : (uint32_t)tick + 1));
    }
    return NULL;
}
int main(void) {
    pthread_attr_t a; pthread_t t; void *stack = lowalloc(0x100000);                       /* (locals' addresses are words of the texts) */
    setvbuf(stdout, NULL, _IONBF, 0);
    pthread_attr_init(&a);
    if (pthread_attr_setstack(&a, stack, 0x100000) || pthread_create(&t, &a, all, NULL)) { perror("found_26"); return 1; }
    pthread_join(t, NULL);
    printf("found_26: %s\n", fails ? "FAILED" : "ok");
    return fails != 0;
}
