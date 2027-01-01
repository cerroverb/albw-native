/* Checks for corrections of BOOT_LOG 250 (converted texts beside the game's code), expected values from the EU disassembly:
 *   0032465C is a "YB" file whole? The length of the keys is not more than the place of the strings nor than that of the root, the
 *            length of the strings not more than the place of the root (EU 3246D8..3246F8); keys and root are compared also in a file
 *            that has no strings, which the text left out.
 *   004C5F84 a message for a full box: the oldest one there leaves. Its time (+0x60, three words) goes through a second local to
 *            003D3554 (EU 4C6130..4C6154); the text had lost the copy.
 * poison() (poison.h) makes a lost store a known wrong value. On -m64 the texts go through tools/ptr32.py --native, as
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
#define U(o, off) (*(uint32_t *)(uintptr_t)((o) + (off)))
#define H(o, off) (*(uint16_t *)(uintptr_t)((o) + (off)))

/* ---- a file of lists: each list is {kind | count << 8, count + 1 offsets}, the last offset is its end */
int func_0032465C(uint32_t file);
static uint32_t file; static int good;
int func_0032473C(uint32_t list) { CHECK(list == file + 0x20 || list == file + 0x40); poison(); return good; }
static void files(void) {
    /* keys end, strings end (0: the file has no such list), root, whole? */
    static const struct { uint32_t keys, strings, root; int whole; } T[] = {
        {0x40, 0x60, 0x60, 1}, {0x38, 0x5C, 0x80, 1}, {0x41, 0x60, 0x80, 0}, {0x40, 0x61, 0x60, 0}, {0x40, 0x60, 0x3C, 0},
        {0x40, 0, 0x40, 1}, {0x40, 0, 0x80, 1}, {0x44, 0, 0x40, 0}, {0xFFFFFFF0u, 0, 0x80, 0},
        {0, 0x60, 0x60, 1}, {0, 0x64, 0x60, 0}, {0, 0, 0x40, 1}, {0, 0, 0, 1}, {0x40, 0, 0, 0}, {0, 0x60, 0, 0},
    };
    for (unsigned i = 0; i < sizeof T / sizeof *T; i++) for (int k = 0; k < 4; k++) {
        file = w(lowalloc(0x100)); good = k != 3;
        H(file, 0) = k == 1 ? 0x4258 : 0x4259; H(file, 2) = k == 2 ? 2 : 1; U(file, 0xC) = T[i].root;
        if (T[i].keys) { U(file, 4) = 0x20; U(file, 0x20) = 0x2C2; U(file, 0x24 + 2 * 4) = T[i].keys; }
        if (T[i].strings) { U(file, 8) = 0x40; U(file, 0x40) = 0x3C2; U(file, 0x44 + 3 * 4) = T[i].strings; }
        int none = !T[i].keys && !T[i].strings;
        poison(); CASE(i * 10 + k, func_0032465C(file) == (k == 0 || (k == 3 && none) ? T[i].whole : 0));
    }
}

/* ---- a message for a box */
int func_004C5F84(uint32_t self, uint32_t what, uint32_t number, int box);
static uint32_t LATEST[2] = {0xFFFFFFFFu, 0x7FFFFFFFu};
uint32_t DAT_004c6278, DAT_004c627c = 0xE0A1086C, DAT_004c6280 = 0xE0A1086D, DAT_004c6284 = 0xC8810BEA, DAT_004c6288 = 0xC8E10865;
uint32_t DAT_004c628c = 0xC8A10BF0, DAT_004c6290 = 0xC8E10869, DAT_004c6294 = 0xC8810BEF, DAT_004c6298 = 0xE0E10BEE;
static uint32_t self_, fresh, answer; static int box_, gone, ngone; static int64_t when[8]; static uint16_t number_[8];
int func_003CEBD8(uint32_t a, uint32_t z) { CHECK(a == 0xABC && z == 0); poison(); return 0x5150; }
int func_003D1CE4(uint32_t m, int h, uint32_t a, uint32_t b, uint32_t c, uint32_t d, uint32_t e) {
    CHECK(h == 0x5150 && a == 1 && (b & 0xFF) == 3 && c == 3 && d == 0xFF && e == 1); fresh = m; poison(); return 0;
}
int func_003D1FB4(uint32_t m, int a, uint32_t n) { CHECK(m == fresh && a == 0x11 && n == 0x22); poison(); return 0; }
int func_003D1D58(uint32_t m, int kind, uint32_t a, int b) {
    CHECK(m == fresh && (kind == 2 ? a == 0x44 && b == 0x33 : kind == 4 && a == 0x66 && b == 0x55)); poison(); return 0;
}
uint32_t func_003D2210(uint32_t m) { memset((void *)(uintptr_t)m, 0, 0x168); poison(); return m; }
uint32_t func_003D231C(uint32_t id) { U(id, 0) = U(id, 4) = 0; poison(); return id; }
uint32_t func_003D2288(uint32_t out, uint32_t m, uint32_t id) { U(id, 0) = U(out, 0) = U(m, 0x20); poison(); return out; }
uint32_t func_004C5DA8(uint32_t s, int box, uint32_t i, uint32_t m) {
    CHECK(s == self_ && box == box_ && i < 8);
    if (when[i] < 0) { poison(); return 1; }                                   /* nothing there */
    U(m, 0x20) = 0x700 + i; U(m, 0x60) = (uint32_t)when[i]; U(m, 0x64) = (uint32_t)(when[i] >> 32);
    U(m, 0x68) = 0x77 ^ (uint32_t)when[i]; H(m, 0x6E) = number_[i]; poison(); return 0;
}
void func_003D3554(uint32_t to, uint32_t time) {
    CHECK((U(time, 0) ^ 0x77) == U(time, 8)); U(to, 0) = U(time, 0); U(to, 4) = U(time, 4); poison();
}
int func_003CF8C4(uint32_t s, int box, uint32_t id) {
    CHECK(s == self_ && box == box_); gone = (int)U(id, 0) - 0x700; ngone++; poison(); return 0;
}
uint32_t func_003CF2D4(uint32_t s, uint32_t m, int box, uint32_t id) {
    CHECK(s == self_ && m == fresh && H(m, 0x6E) == 0x4321 && box == box_ && U(id, 0) == 0 && U(id, 4) == 0);
    poison(); return answer;
}
static void messages(void) {
    /* times of the messages (-1: none), how many the box holds, the one of the same number or -1, the one that leaves or -1 */
    static const struct { int64_t t[4]; uint32_t n, room; int same, leaves; } T[] = {
        {{500, 300, 400, 600}, 4, 4, -1, 1}, {{100, 300, 400, 600}, 4, 4, -1, 0}, {{500, 300, 400, 200}, 4, 4, -1, 3},
        {{0x500000001LL, 0x2FFFFFFFFLL, 0x300000000LL, 0x700000000LL}, 4, 4, -1, 1}, {{500, 300, 400, 600}, 4, 4, 2, 2},
        {{500, 300, 400, 600}, 4, 5, -1, -1}, {{500, 300, 400, 600}, 4, 5, 3, 3}, {{500, -1, 400, 600}, 4, 4, -1, 2},
        {{-1, -1, 9, 9}, 4, 3, -1, 2}, {{0}, 0, 4, -1, -1},
    };
    static const struct { uint32_t from; int to; } R[] = {
        {0, 0}, {0xE0A1086C, 9}, {0xE0A1086D, 10}, {0xC8E10866, 11}, {0xC8A10BF0, 1}, {0xC8810BEA, 12}};
    DAT_004c6278 = w(LATEST);
    for (unsigned i = 0; i < 2 * sizeof T / sizeof *T; i++) {
        self_ = w(lowalloc(0x1000)); uint32_t what = w(lowalloc(0x20)); box_ = i & 1; gone = -1; ngone = 0;
        U(self_, box_ ? 0x3C0 : 0x210) = T[i / 2].n; U(self_, box_ ? 0x3BC : 0x20C) = T[i / 2].room; answer = R[i % 6].from;
        for (int k = 0; k < 4; k++) { when[k] = T[i / 2].t[k]; number_[k] = k == T[i / 2].same ? 0x4321 : 0x100 + k; }
        U(what, 0) = 0xABC; for (uint32_t k = 1; k < 7; k++) U(what, 4 * k) = 0x11 * k;
        poison(); int r = func_004C5F84(self_, what, 0x4321, box_);
        CASE(i, gone == T[i / 2].leaves && ngone == (T[i / 2].leaves >= 0)); CASE(i, r == R[i % 6].to && U(what, 8) == 0x24);
    }
}

static void *run_all(void *x) { files(); messages(); return x; }
int main(void) {
    setvbuf(stdout, NULL, _IONBF, 0);
#if defined(__x86_64__)
    pthread_attr_t a; pthread_t t; pthread_attr_init(&a); pthread_attr_setstack(&a, lowalloc(1 << 20), 1 << 20);
    if (pthread_create(&t, &a, run_all, NULL)) return 2;
    pthread_join(t, NULL);
#else
    run_all(NULL);
#endif
    if (!fails) printf("found_14: ok\n");
    return fails != 0;
}
