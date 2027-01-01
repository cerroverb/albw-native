/* Checks for corrections of BOOT_LOG 250 (converted and matched texts beside the game's code), expected values from the EU
 * disassembly:
 *   0014B00C, 00518B3C, 0049F8F0 a change of place is asked for; the answer (0: it cannot be done now) comes back through all of
 *            them (EU 49F8EC..49F8F4, 14B074..14B07C, 518B7C..518B84). The matched sources were `void`: with the compiler's
 *            stack check behind them the answer was never 0. The request holds the fade, the asker and his task.
 *   002903E0, 00291948, 00291C28 Link leaves through a way out; is there a place to come out at? 1, or 0 for a number below 0 (EU
 *            29047C, 2919E0, 291CC8 add .., asr #31). The texts shifted by 7: from 128 on 2, 3, ...
 *   001A4354 the sound of a sliding funguin from frame 21 on, compared with a sign (EU 1A438C cmp ; 1A4390 blt).
 * poison() (poison.h) makes a lost result a known wrong value. On -m64 the texts go through tools/ptr32.py --native, as
 * tools/link64.sh does it, and run on a stack below 4 GiB. Built with -fstack-protector-strong, as the game is: only then does a
 * `void` in place of the first three lose the answer (the check of the stack is what comes into eax). */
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
#define H(o, off) (*(uint16_t *)(uintptr_t)((o) + (off)))
#define B(o, off) (*(uint8_t *)(uintptr_t)((o) + (off)))
static uint32_t mem(void) { return w(lowalloc(0x2000)); }

/* ---- a change of place */
int func_0014B00C(uint32_t self, uint32_t place, int fade, uint32_t unused);
int func_00518B3C(uint32_t self, uint32_t place, int fade);
uint32_t data_00712450; uint8_t ro_00694802[8] = {3, 1, 4, 1, 5, 9, 2, 6};
static uint32_t asker, task, root, wanted_task; static int answer, nask, fade_;
void func_006881E4(void) { CHECK(!"called"); }
uint32_t func_00688770(int *a) { (void)a; CHECK(!"called"); return 0; }
int func_0014A354(uint32_t m, uint32_t kind) { CHECK(m == 0x4321 && kind == ro_00694802[fade_]); poison(); return 0x7000 + (int)kind; }
int func_0049F7B8(void *request, void *cls, uint32_t param) {
    CHECK(*(uint8_t *)cls == 2 && ((uint32_t *)cls)[1] == wanted_task && param == 0);
    memset(request, 0, 0x80); *(uint32_t *)request = 0x11; poison(); return (int)w(request);
}
uint64_t func_00110D44(void *to, const void *from, uint32_t n) { CHECK(n == 0x80); memcpy(to, from, n); poison(); return 0; }
uint32_t func_0049D884(uint32_t manager, uint32_t request) {
    CHECK(manager == 0x99 && U(request, 0) == 0x11 && U(request, 0x64) == 0x7000u + ro_00694802[fade_] && U(request, 0x68) == asker);
    CHECK(U(request, 0x5C) == root && U(request, 0x6C) == 0x1234); nask++; poison(); return (uint32_t)answer;
}
static void places(void) {
    data_00712450 = 0x4321;
    for (int i = 0; i < 2 * 2 * 8 * 2; i++) {
        asker = mem(); task = mem(); answer = i & 1; fade_ = i / 4 % 8; U(asker, 0x5C) = 0x99; nask = 0;
        if (i < 32) { U(asker, 0x10) = task; U(task, 0x10) = root = 0x5678; } else root = 0;
        wanted_task = i & 2 ? w((void *)func_00688770) : w((void *)func_006881E4); poison();
        int r = i & 2 ? func_00518B3C(asker, 0x1234, fade_) : func_0014B00C(asker, 0x1234, fade_, 0x77);
        CASE(i, r == answer && nask == 1);
    }
}

/* ---- Link leaves */
uint32_t func_002903E0(uint32_t self, uint32_t out), func_00291948(uint32_t self, uint32_t out, uint32_t a), func_00291C28(uint32_t self, uint32_t out, uint32_t a);
static uint32_t link_, state; static int busy, may, nstate, want;
int func_0052E8A0(uint32_t s) { CHECK(s == 0x44); poison(); return busy; }
int func_0053FD30(uint32_t l, int z) { CHECK(l == link_ && z == 0); poison(); return may; }
uint32_t func_002D55D0(uint32_t sm, int next) { CHECK(sm == 0x55 && next == want); nstate++; poison(); return state; }
static void leaves(void) {
    static const int PLACE[] = {0, 1, 5, 127, 128, 200, 255, 256, 300, 32767, -1, -5, -128, -129, -32768};
    for (int k = 0; k < 3; k++) for (unsigned i = 0; i < sizeof PLACE / sizeof *PLACE; i++) for (int m = 0; m < 4; m++) {
        uint32_t self = mem(), out = mem(); link_ = mem(); state = mem(); busy = m == 1; may = m != 2; if (m == 3) state = 0; nstate = 0;
        want = k == 0 ? 0x87 : k == 1 ? 0x83 : 0x85;
        U(self, 0x14) = link_; U(link_, 0x10) = 0x44; U(link_, 0x48) = 0x55; B(link_, 0x15E) = 0x77;
        B(out, 0) = 7; U(out, 4) = 0x12345; H(out, 8) = (uint16_t)PLACE[i]; poison();
        uint32_t r = k == 0 ? func_002903E0(self, out) : k == 1 ? func_00291948(self, out, 3) : func_00291C28(self, out, 3);
        CASE(k * 100 + i, r == (m == 0) && nstate == (m == 0 || m == 3) && B(link_, 0x15E) == (m ? 0x77 : PLACE[i] >= 0));
        if (!m) CASE(k * 100 + i, B(link_, 0x154) == 7 && U(link_, 0x158) == 0x12345 && H(link_, 0x15C) == (uint16_t)PLACE[i]);
    }
}

/* ---- a funguin slides */
void func_001A4354(uint32_t self);
uint32_t _DAT_001a43bc = 0x41A80000, DAT_001a43d4 = 0x6F5988; char DAT_001a43bc, s_ASE_Funguin_SLIDE_001a43bf[] = "@ASE_Funguin_SLIDE";
static uint32_t funguin; static float frame; static int nsound, nreact;
int func_0058A8F0(uint32_t s) { CHECK(s == funguin); poison(); return nreact; }
int func_0065A5B8(uint32_t sm, int to) { CHECK(sm == funguin + 0x8BC && to == 6 && nreact); poison(); return 0; }
float func_0058AA40(uint32_t s) { CHECK(s == funguin); poison(); return frame; }
int func_001507D8(uint32_t s, uint32_t name, int z) {
    CHECK(s == funguin && z == 0 && U(name, 0) == 0x6F5988 && !strcmp((char *)(uintptr_t)U(name, 4), "ASE_Funguin_SLIDE")); nsound++; poison(); return 0;
}
static void slide(void) {
    static const float T[] = {0, 20.75f, 21, 30, -0.0f, -1, -21, -100};
    funguin = mem();
    for (unsigned i = 0; i < 2 * sizeof T / sizeof *T; i++) {
        frame = T[i / 2]; nreact = i & 1; nsound = 0; poison(); func_001A4354(funguin); CASE(i, nsound == (frame >= 21));
    }
}

static void *run_all(void *x) { places(); leaves(); slide(); return x; }
int main(void) {
    setvbuf(stdout, NULL, _IONBF, 0);
#if defined(__x86_64__)
    pthread_attr_t a; pthread_t t; pthread_attr_init(&a); pthread_attr_setstack(&a, lowalloc(1 << 20), 1 << 20);
    if (pthread_create(&t, &a, run_all, NULL)) return 2;
    pthread_join(t, NULL);
#else
    run_all(NULL);
#endif
    if (!fails) printf("found_7: ok\n");
    return fails != 0;
}
