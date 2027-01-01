/* Checks for corrections of BOOT_LOG 250 (converted texts beside the game's code), expected values from the EU disassembly:
 * calls through a pointer that lost what the called function works on.
 *   00139CF0 LiftIce, one step: its state's function gets the object at +0x424 plus half of the second word (EU 139D28 add ;
 *            139D3C blx r1). Bit 0 of that word: the first word is a place in the object's table of functions (EU 139D30, 139D34).
 *   0067F858 a sequence: a function of each track whose bit is set gets the number (EU 67F844 keeps s0, 67F884 gives it to each).
 * poison() (poison.h) makes a lost argument a known wrong value. On -m64 the texts go through tools/ptr32.py --native, as
 * tools/link64.sh does it, and run on a stack below 4 GiB. */
#include <pthread.h>
#include <stdint.h>
#include <stdio.h>
#include "lowmem.h"
#include "poison.h"

static int fails;
#define CASE(i, c) do { if (!(c)) { printf("FAIL %s:%d case %d: %s\n", __FILE__, __LINE__, (int)(i), #c); fails++; } } while (0)
#define CHECK(c) CASE(0, c)
static uint32_t w(const void *p) { return (uint32_t)(uintptr_t)p; }
#define F(o, off) (*(float *)(uintptr_t)((o) + (off)))
#define U(o, off) (*(uint32_t *)(uintptr_t)((o) + (off)))
#define B(o, off) (*(uint8_t *)(uintptr_t)((o) + (off)))
static uint32_t mem(void) { return w(lowalloc(0x2000)); }

/* ---- LiftIce */
void func_00139CF0(uint32_t self);
float DAT_0013a13c = 3, DAT_0013a150 = 1, DAT_0013a174 = 1, DAT_0013a18c = 0.05f;
float DAT_0013a198 = 2, DAT_0013a19c = 1, DAT_0013a31c = 1, DAT_0013a324 = 1;
uint32_t DAT_0013a140 = 0x6F5988, DAT_0013a14c, DAT_0013a320, _DAT_0013a154, _DAT_0013a178;
char DAT_0013a144, DAT_0013a154, DAT_0013a178, DAT_0013a190;
char s_SE_LiftIce_MELT_0013a32c[1], s_SE_LiftIce_REVIVAL_0013a160[1], s__SE_LiftIce_GROW_0013a17b[2];
char s_cf_0013a156[1], s_cf_0013a158[1], s_cf_0013a17b[1];
uint32_t DAT_0013a328; static uint32_t scene;
#define NOT_CALLED(f) int f(void) { CHECK(!#f); return 0; }
NOT_CALLED(func_00110848) NOT_CALLED(func_00115C54) NOT_CALLED(func_001507D8) NOT_CALLED(func_00150A84) NOT_CALLED(func_00275438)
NOT_CALLED(func_003413DC) NOT_CALLED(func_00352210) NOT_CALLED(func_004356B4) NOT_CALLED(func_00491938) NOT_CALLED(func_004A1B9C)
NOT_CALLED(func_004A3138) NOT_CALLED(func_004CEAF0) NOT_CALLED(func_00520F54) NOT_CALLED(func_00520FA8) NOT_CALLED(func_0053B348)
int func_005811E8(uint32_t handle) { (void)handle; poison(); return 1; }                       /* its effects are there */
static uint32_t shown, with; int func_0034CA20(uint32_t a) { shown = a; poison(); return 0; }
static int ran; static void state(uint32_t self) { with = self; ran++; poison(); }
static void ice(void) {
    for (int i = 0; i < 8; i++) {
        uint32_t ice = mem(), owner = mem(), table = mem(), functions = mem(), parts = mem();
        int at = i / 2 % 2 * 2, off = i / 4 * 0x20;
        U(ice, 0x424) = owner; U(ice, 0x42C) = table; B(ice, 0x414) = (uint8_t)at; U(ice, 0x444) = parts;
        U(ice, 0x46C) = U(ice, 0x478) = 100; F(ice, 0x480) = F(ice, 0x484) = 1; U(ice, 0x410) = 41;
        DAT_0013a328 = w(&scene);
        if (i & 1) { U(owner, off) = functions; U(functions, 0x18) = w((void *)state); U(table, at * 8) = 0x18; }
        else U(table, at * 8) = w((void *)state);
        U(table, at * 8 + 4) = (uint32_t)(off << 1 | (i & 1));
        ran = 0; with = shown = 0; poison(); func_00139CF0(ice);
        CASE(i, ran == 1 && with == owner + (uint32_t)off);
        CASE(i, U(ice, 0x410) == 42 && U(ice, 0x468) == 1 && F(ice, 0x480) == 1 && shown == parts);
    }
}

/* ---- the tracks of a sequence */
void func_0067F858(uint32_t player, uint32_t which, uint32_t fn, uint32_t adj, float value);
static int given; static volatile float other = 77;                /* (sum: another number in the register of the first float) */
static float sum(float x) { other = other + x; return other; }
static void set_pan(uint32_t track, float x) { F(track, 0x10) = x; given++; sum(1); poison(); }
static void tracks(void) {
    static const uint32_t WHICH[] = {0, 1, 3, 0x8001, 0xFFFF, 0x10002, 0x00F0};
    static const float V[] = {0.25f, -1, 0, 2.5f};
    for (unsigned i = 0; i < 2 * 4 * sizeof WHICH / sizeof *WHICH; i++) {
        uint32_t player = mem(), track[16], functions = mem(), which = WHICH[i / 8], off = i / 2 % 2 * 0x40; float v = V[i / 2 % 4]; int n = 0;
        U(functions, 0x24) = w((void *)set_pan);
        for (int k = 0; k < 16; k++) {                                     /* (off: half the second word, EU 67F878 add r0, r0, r7, asr #1) */
            uint32_t whole = mem(); track[k] = whole + off; F(track[k], 0x10) = 9; U(track[k], 0) = functions;
            if (k != 5) U(player, 0x90 + 4 * k) = whole;                                      /* (there is no track 5) */
        }
        given = 0; poison();
        if (i & 1) func_0067F858(player, which, 0x24, off << 1 | 1, v); else func_0067F858(player, which, w((void *)set_pan), off << 1, v);
        for (int k = 0; k < 16; k++) {
            int on = which >> k & 1 && k != 5; n += on;
            CASE(i * 100 + k, F(track[k], 0x10) == (on ? v : 9));
        }
        CASE(i, given == n);
    }
}

static void *run_all(void *x) { ice(); tracks(); return x; }
int main(void) {
    setvbuf(stdout, NULL, _IONBF, 0);
#if defined(__x86_64__)
    pthread_attr_t a; pthread_t t; pthread_attr_init(&a); pthread_attr_setstack(&a, lowalloc(1 << 20), 1 << 20);
    if (pthread_create(&t, &a, run_all, NULL)) return 2;
    pthread_join(t, NULL);
#else
    run_all(NULL);
#endif
    if (!fails) printf("found_9: ok\n");
    return fails != 0;
}
