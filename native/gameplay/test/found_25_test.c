/* Checks for a correction of BOOT_LOG 250: a camera that is held in a region gives way only where Link would leave the picture.
 *   00558370: how far from the middle he may be: sideways 0.93 (its result), up and down 1.0, or 0.6 for the cameras of kind 4, 5, 6 and
 *            8 in scenes of kind 7 and 0x25 (the second number, s1: EU 558350, 5583A8), and what it stores through its second argument;
 *   002E12C0: hands both to 00588CFC (EU 2E12C0, 2E1310) and gives back how far the camera has to move, 0 when Link is inside.
 * Expected values from the EU disassembly. poison() (poison.h) makes a lost argument a known wrong value. On -m64 the texts go through
 * tools/ptr32.py --native, as tools/link64.sh does it, and run on a stack below 4 GiB. */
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
#define B(o, off) (*(uint8_t *)(uintptr_t)((o) + (off)))
static uint32_t mem(void) { return w(lowalloc(0x1000)); }

static float *s012;
float *albw_s012_get(void) { return s012; }

/* the constants at EU 5583B8..5583CC */
uint32_t DAT_005583b8, DAT_005583bc = 0x3F800000, DAT_005583c0 = 0, DAT_005583c4 = 0x3CA3D70A;
float DAT_005583c8 = 0.93f;
float func_00558370(uint32_t camera, uint32_t out);
static void limits(void) {
    static const int KIND[] = {0, 3, 4, 5, 6, 7, 8, 9}, SCENE[] = {7, 0x25, 3, 0};
    uint32_t scene = mem(), camera = mem(), out = mem(), at = mem();
    DAT_005583b8 = at; U(at, 0) = scene;
    for (int k = 0; k < 8; k++) for (int s = 0; s < 4; s++) for (int with = 0; with < 2; with++) {
        int n = 100 * k + 10 * s + with, one = KIND[k] == 4 || KIND[k] == 5 || KIND[k] == 6 || KIND[k] == 8, two = s < 2;
        B(camera, 0x10) = (uint8_t)KIND[k]; B(scene, 0x18) = (uint8_t)SCENE[s]; U(out, 0) = 0x12345678; s012[0] = s012[1] = -7;
        poison();
        CASE(n, func_00558370(camera, with ? out : 0) == 0.93f && s012[0] == 0.93f);
        CASE(n, s012[1] == (one && two ? 0.6f : 1.0f));
        CASE(n, U(out, 0) == (!with ? 0x12345678 : !one && two ? 0x3CA3D70A : 0));
    }
}

/* where Link is seen from the camera's place, and whether that is inside; 00588CFC gives what the way to him has to be multiplied by */
uint32_t DAT_002e13f0, DAT_002e13f4, DAT_002e13f8; float DAT_002e13fc = 0;
static float seen_y; static int asked;
int func_00588CFC(uint32_t view, uint32_t by, uint32_t from, uint32_t eye, uint32_t to, uint32_t scale, float wide, float high, float low) {
    CHECK(view == U(DAT_002e13f4, 0) && scale == 0x55 && eye == 0x66 && F(from, 0) == 5);
    CHECK(F(to, 0) == 1 && F(to, 4) == 2.5f && F(to, 8) == 3);
    CHECK(wide == 0.93f && low == F(w(&DAT_005583c0), 0));
    asked++;
    F(by, 0) = F(by, 4) = 1;
    int inside = -high <= seen_y && seen_y <= high;
    if (!inside) F(by, 4) = high / (seen_y < 0 ? -seen_y : seen_y);
    poison();
    return inside;
}
int func_00115C70(uint32_t to, uint32_t a, uint32_t b) {
    for (int i = 0; i < 12; i += 4) F(to, i) = F(a, i) - F(b, i);
    poison(); return 0;
}
int func_002E12C0(uint32_t region, uint32_t out, uint32_t from, uint32_t eye, uint32_t camera, float up);
static void held(void) {
    uint32_t link = mem(), at = mem(), game = mem(), view = mem(), one = mem(), camera = mem(), out = mem(), from = mem(), scene = mem();
    DAT_005583b8 = mem(); U(DAT_005583b8, 0) = scene;
    DAT_002e13f0 = at; U(at, 0) = game; U(game, 0x1C) = link; U(game, 0x20) = 0x55;
    DAT_002e13f4 = view; U(view, 0) = 0x77; DAT_002e13f8 = one; F(one, 0) = F(one, 4) = 1;
    F(link, 0) = 1; F(link, 4) = 2; F(link, 8) = 3; F(from, 0) = 5; F(from, 4) = 6; F(from, 8) = 11;
    for (int i = 0; i < 6; i++) {
        static const float Y[] = {0, 0.5f, -0.99f, 1.6f, -2, 0.8f};
        seen_y = Y[i]; B(camera, 0x10) = i == 5 ? 4 : 0; B(scene, 0x18) = i == 5 ? 7 : 3;            /* (the last one: a limit of 0.6) */
        F(out, 0) = F(out, 4) = F(out, 8) = 99; asked = 0; poison();
        int inside = func_002E12C0(0, out, from, 0x66, camera, 0.5f);
        float a = seen_y < 0 ? -seen_y : seen_y, limit = i == 5 ? 0.6f : 1.0f, z = 3 - 11;
        CASE(i, asked == 1 && inside == (a <= limit) && F(out, 0) == 0 && F(out, 4) == 0);
        CASE(i, F(out, 8) == (inside ? 0 : z - z * (limit / a)));
    }
}

static void *all(void *unused) { (void)unused; limits(); held(); return NULL; }
int main(void) {
    pthread_attr_t a; pthread_t t; void *stack = lowalloc(0x100000);                       /* (locals' addresses are words of the texts) */
    setvbuf(stdout, NULL, _IONBF, 0);
    s012 = lowalloc(12);
    pthread_attr_init(&a);
    if (pthread_attr_setstack(&a, stack, 0x100000) || pthread_create(&t, &a, all, NULL)) { perror("found_25"); return 1; }
    pthread_join(t, NULL);
    printf("found_25: %s\n", fails ? "FAILED" : "ok");
    return fails != 0;
}
