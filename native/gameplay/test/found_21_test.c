/* Checks for corrections of BOOT_LOG 250 (converted texts beside the game's code), expected values from the EU disassembly:
 *   001EA96C: moves a "wall walker" (Link as a painting in a wall). The text took old variables, two of them addresses, for the first
 *            word of the frame, which a call had just written:
 *            - +0x78 is how far the walker went along the wall: the step less what the search 0064CB28 (to the right) or 0064E9F4 (to the
 *              left) says is left of it (EU 1ED48C vldr s1, [sp] ; 1ED494 vsub.f32 s1, s16, s1, and the same to the left);
 *            - the x of the point that is held against the faces across from the wall (EU 1FC934 ldm sp, {r0, r2, r3} ; 1FC94C stm).
 *            The painting itself: +0x3DC0 = 0 looks for room to the left first, 1 to the right first. If the second side has not enough
 *            room, the walker is pushed back towards the first by what is left there, and the painting is made anew:
 *            - +0x3DC0 becomes 1 and 0063AEA8 is called (EU 1F61D0 mov r1, #1 ; 1F61D8 strb), or 0 and 0064268C (EU 1EEA30..1EEA64).
 *              The text had 0 for both;
 *            - both give back how much still does not fit; more than 0.001 and the walker is not in the wall (EU 1F6200 vmov r0, s0 ;
 *              1F6208 cmp r0, r1 ; ble). After 0064268C the text compared half the painting's width, so the walker was never in the wall.
 * poison() (poison.h) makes a lost result a known wrong value. On -m64 the text goes through tools/ptr32.py --native, as
 * tools/link64.sh does it, and runs on a stack below 4 GiB. */
#include <math.h>
#include <pthread.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include "lowmem.h"
#include "poison.h"

static int fails;
#define CASE(i, c) do { if (!(c)) { printf("FAIL %s:%d case %d: %s\n", __FILE__, __LINE__, (int)(i), #c); fails++; } } while (0)
#define CHECK(c) CASE(0, c)
#define NEVER(f) int f(void) { CHECK(!#f); return 0; }                                     /* belongs to other ways through */
#define NOTHING(f) int f(void) { poison(); return 0; }
static uint32_t w(const void *p) { return (uint32_t)(uintptr_t)p; }
#define F(o, off) (*(float *)(uintptr_t)((o) + (off)))
#define U(o, off) (*(uint32_t *)(uintptr_t)((o) + (off)))
#define B(o, off) (*(uint8_t *)(uintptr_t)((o) + (off)))
static uint32_t mem(void) { return w(lowalloc(0x4000)); }
static void v3(uint32_t o, float x, float y, float z) { F(o, 0) = x; F(o, 4) = y; F(o, 8) = z; }
static int near(float a, float b) { return fabsf(a - b) < 1e-3f; }

int func_001EA96C(uint32_t walker, uint32_t input);
#define ALL(a) uint32_t a
ALL(DAT_001eb3dc); ALL(DAT_001eb3e0); ALL(DAT_001eb3e4) = 0x7F7FFFFF; ALL(DAT_001eb3e8) = 0xFF7FFFFF; ALL(DAT_001eb3ec) = 0x3F8CCCCD;
ALL(DAT_001eb3f0) = 0x3BB4; ALL(DAT_001eb3f4) = 0x3F000000; ALL(DAT_001eb3f8) = 0x3F800000; ALL(DAT_001eb3fc); ALL(DAT_001eb400);
ALL(DAT_001eb404); ALL(DAT_001ebb24); ALL(DAT_001ebb28); ALL(DAT_001ebb2c) = 0x3C23D70A; ALL(DAT_001ebb30) = 0x3F800000;
ALL(DAT_001ebb34) = 0x3A83126F; ALL(DAT_001ebfa8) = 0xBC23D70A; ALL(DAT_001ebfac) = 0x34000000; ALL(DAT_001ebfb0) = 0xB4000000;
ALL(DAT_001ebfb4); ALL(DAT_001ebfb8) = 0xBA83126F; ALL(DAT_001ebfbc) = 0x3A83126F; ALL(DAT_001ebfc0) = 0xBF800000; ALL(DAT_001ebfc4);
ALL(DAT_001ec3b4) = 0x40000000; ALL(DAT_001ec3b8) = 0x3F800000; ALL(DAT_001ec718) = 0x3DCCCCCD; ALL(DAT_001ecc3c) = 0x34000000;
ALL(DAT_001ecc40) = 0xB4000000; ALL(DAT_001ecc44) = 0x3F800000; ALL(DAT_001ecc48) = 0x3B3C; ALL(DAT_001ed5b4) = 0x3DE147AE;
ALL(DAT_001ed5b8); ALL(DAT_001edb10) = 0xBF000000; ALL(DAT_001edb14) = 0x3BA3D70A; ALL(DAT_001edb18) = 0x3DF5C28F; ALL(DAT_001edb1c);
ALL(DAT_001eee2c) = 0x3B3C; ALL(DAT_001eee30) = 0x3A83126F; ALL(DAT_001eee34) = 0x3F800000; ALL(DAT_001ef398); ALL(DAT_001ef39c);
ALL(DAT_001ef3a0) = 0x3F000000; ALL(DAT_001ef3a4); ALL(DAT_001ef3a8); ALL(DAT_001ef3ac); ALL(DAT_001ef3b0); ALL(DAT_001ef3b4) = 0x3F7FF972;
ALL(DAT_001f0618) = 0xBA83126F; ALL(DAT_001f061c) = 0xBDCCCCCD; ALL(DAT_001f0620); ALL(DAT_001f0624); ALL(DAT_001f0628); ALL(DAT_001f062c);
ALL(DAT_001f0630) = 0x3A83126F; ALL(DAT_001f0634) = 0x3DCCCCCD; ALL(DAT_001f0638); ALL(DAT_001f063c); ALL(DAT_001f0640);
ALL(DAT_001f0644) = 0x3F7FF972; ALL(DAT_001f2904) = 0x3A83126F; ALL(DAT_001f2908) = 0xBDCCCCCD; ALL(DAT_001f290c) = 0x3C23D70A;
ALL(DAT_001f3a80) = 0x3DCCCCCD; ALL(DAT_001f3a84) = 0xBC23D70A; ALL(DAT_001f4bdc) = 0x3A83126F; ALL(DAT_001f4be0) = 0x3C23D70A;
ALL(DAT_001f5fdc); ALL(DAT_001f5fe0) = 0x3BA3D70A; ALL(DAT_001f5fe4) = 0x3DF5C28F; ALL(DAT_001f5fe8); ALL(DAT_001f5fec) = 0x3B3C;
ALL(DAT_001f6730) = 0x3A83126F; ALL(DAT_001f6734) = 0x3F800000; ALL(DAT_001f6c00); ALL(DAT_001f6c04); ALL(DAT_001f6c08) = 0x3F000000;
ALL(DAT_001f6c0c); ALL(DAT_001f6c10); ALL(DAT_001f6c14); ALL(DAT_001f6c18) = 0x3F7FF972; ALL(DAT_001f7eb4) = 0xBA83126F;
ALL(DAT_001f7eb8) = 0xBDCCCCCD; ALL(DAT_001f7ebc); ALL(DAT_001f7ec0); ALL(DAT_001f7ec4); ALL(DAT_001f7ec8); ALL(DAT_001f7ecc);
ALL(DAT_001f7ed0) = 0x3A83126F; ALL(DAT_001f7ed4) = 0x3DCCCCCD; ALL(DAT_001f7ed8); ALL(DAT_001f7edc); ALL(DAT_001f7ee0) = 0x3F7FF972;
ALL(DAT_001fa164) = 0x3A83126F; ALL(DAT_001fa168) = 0xBDCCCCCD; ALL(DAT_001fa16c) = 0x3C23D70A; ALL(DAT_001fb1f4) = 0x3DCCCCCD;
ALL(DAT_001fb1f8) = 0xBC23D70A; ALL(DAT_001fc480) = 0x3A83126F; ALL(DAT_001fc484) = 0x3C23D70A; ALL(DAT_001fc488) = 0xBC23D70A;
ALL(DAT_001fccac) = 0x3D4CCCCD; ALL(DAT_001fccb0) = 0x40000000; ALL(DAT_001fd184) = 0x3F800000; ALL(DAT_001fd188) = 0x40000000;
ALL(DAT_001fdb78) = 0xBC23D70A; ALL(DAT_001fdb7c); ALL(DAT_001fdb80); ALL(DAT_001fdb84); ALL(DAT_001fdb88); ALL(DAT_001fdb8c) = 0x3BA3D70A;
ALL(DAT_001fdb90); ALL(DAT_001fdb94) = 0x3D851EB8; ALL(DAT_001fdb98); ALL(DAT_001fdb9c); ALL(DAT_001fdba0); ALL(DAT_001fdba4) = 0x38D1B717;
ALL(DAT_001fe138) = 0x3DCCCCCD; ALL(DAT_001fe13c) = 0xB8D1B717; ALL(DAT_001fe140) = 0x3D851EB8; ALL(DAT_001fe144) = 0x3F000000;
ALL(DAT_001fe148) = 0x3F800000;
__asm__(".globl DAT_0000000f, DAT_00000030\n.set DAT_0000000f, 0xf\n.set DAT_00000030, 0x30");  /* (addresses that are numbers) */
long g_plat_frames;                                                                        /* (for a debug print) */

/* ---- a wall at z = 0 and two faces across from it at z = 0.8, one in each of the function's two lists of faces */
static uint32_t lists, walker, input, corner[2];                                           /* first corners of the two faces across */
static float left[8], still, point[2][3];                               /* what a search and a new painting leave; held against the faces */
static int searches, held[2];
static char calls[9], anew[9];                                                             /* where the searches went; new paintings */
static void face(uint32_t f, float z, float normal) {                                      /* corners (-20, -20), (60, -20), (-20, 40) */
    v3(f + 0x1C, -20, -20, z); v3(f + 0x28, 0, 0, normal);
    v3(f + 0x34, normal > 0 ? -1 : 0, normal > 0 ? 0 : -1, 0); v3(f + 0x40, normal > 0 ? 0 : -1, normal > 0 ? -1 : 0, 0);
    v3(f + 0x4C, 0.6f, 0.8f, 0); F(f, 0x58) = 1; F(f, 0x60) = 48; U(f, 0x64) = 0x1F;
}
static int search(uint32_t out, uint32_t in, int way) {                                    /* first the step, then the painting's ends */
    float rest = left[searches & 7], x = F(in, 4) + way * (F(in, 0x2C) - rest);
    calls[searches++ & 7] = way > 0 ? 'R' : 'L';
    CHECK(U(in, 0) == U(walker, 0x28) && F(in, 0x2C) > 0 && F(in, 0x10) == way);
    F(out, 0) = rest; v3(out + 4, x, F(in, 8), F(in, 12)); U(out, 0x20) = U(in, 0); poison(); return 1;
}
int func_0064CB28(uint32_t self, uint32_t out, uint32_t in) { CHECK(self == walker); return search(out, in, 1); }
int func_0064E9F4(uint32_t self, uint32_t out, uint32_t in) { CHECK(self == walker); return search(out, in, -1); }
static float paint(uint32_t self, int one, int flag, float first, float second, int side) {  /* makes the painting anew */
    CHECK(self == walker && one == 1 && flag == 0 && first == F(input, side ? 0x54 : 0x50) && second == F(input, side ? 0x50 : 0x54));
    CHECK(B(walker, 0x3DC0) == side && U(walker, 0xA4) == 0 && U(walker, 0x1DF0) == 0);
    strcat(anew, side ? "1" : "0"); poison(); return still;
}
float func_0063AEA8(uint32_t self, int one, int flag, float a, float b) { return paint(self, one, flag, a, b, 1); }
float func_0064268C(uint32_t self, int one, int flag, float a, float b) { return paint(self, one, flag, a, b, 0); }
int func_001FE680(uint32_t out) { memset((void *)(uintptr_t)out, 0, 0x30); poison(); return (int)out; }
int func_004AAF44(void) { U(lists, 0x14) = 1; poison(); return 0; }                        /* finds the face of the second list */
int func_00115C70(uint32_t d, uint32_t a, uint32_t b) {                                    /* a - b */
    for (int n = 0; n < 2 && B(walker, 0x3BAE) == 1; n++)                                  /* (the walker is in the wall) */
        if (b == corner[n] && !held[n]++) memcpy(point[n], (void *)(uintptr_t)a, 12);
    v3(d, F(a, 0) - F(b, 0), F(a, 4) - F(b, 4), F(a, 8) - F(b, 8)); poison(); return (int)d;
}
int func_00110490(uint32_t p, uint32_t n) { memset((void *)(uintptr_t)p, 0, n); poison(); return 0; }
int func_0068B200(uint32_t box, uint32_t p) {                                              /* the box grows to the point */
    for (int k = 0; k < 12; k += 4) { F(box, k) = fminf(F(box, k), F(p, k)); F(box, 12 + k) = fmaxf(F(box, 12 + k), F(p, k)); }
    poison(); return 0;
}
float func_0068906C(uint32_t d, uint32_t v) {
    float n = sqrtf(F(v, 0) * F(v, 0) + F(v, 4) * F(v, 4) + F(v, 8) * F(v, 8));
    v3(d, F(v, 0) / n, F(v, 4) / n, F(v, 8) / n); poison(); return n;
}
float func_0042D5B0(uint32_t p, uint32_t from, uint32_t dir, uint32_t along) {             /* square of the distance to a line */
    float x = F(p, 0) - F(from, 0), y = F(p, 4) - F(from, 4), z = F(p, 8) - F(from, 8);
    float t = x * F(dir, 0) + y * F(dir, 4) + z * F(dir, 8);
    F(along, 0) = t; x -= t * F(dir, 0); y -= t * F(dir, 4); z -= t * F(dir, 8); poison(); return x * x + y * y + z * z;
}
NOTHING(func_00650A24) NOTHING(func_00100118) NOTHING(func_00432F74) NOTHING(func_0049F5FC) NOTHING(func_0010F1DC) NOTHING(func_004A17A4)
NOTHING(func_004A17E4)
NEVER(func_00100174) NEVER(func_0010B3EC) NEVER(func_0010E3C4) NEVER(func_001FE514) NEVER(func_002C1658) NEVER(func_002C1720)
NEVER(func_004324A4) NEVER(func_0043285C) NEVER(func_00432DF0) NEVER(func_0048C258) NEVER(func_004AAD4C) NEVER(func_00570D00)
NEVER(func_00649E18) NEVER(func_0064B4A0)
int func_0048C320(uint32_t list, int n, int count) { CHECK(!"a face is outside the box"); U(list, 0) -= count; return n; }

static void room(float step) {                                                             /* everything new, Link at (1, 2) */
    uint32_t given = mem(), faces = given + 0x100, free = mem(), up = mem(), other = mem();
    input = mem(); lists = mem(); walker = mem(); searches = held[0] = held[1] = 0; still = 0;
    memset(left, 0, sizeof left); memset(point, 0, sizeof point); memset(calls, 0, sizeof calls); memset(anew, 0, sizeof anew);
    DAT_001eb3dc = mem(); U(DAT_001eb3dc, 0) = lists; DAT_001eb3fc = DAT_001ebb24 = DAT_001eb404 = mem();
    DAT_001ebfb4 = DAT_001ed5b8 = DAT_001f5fdc = up; F(up, 4) = 1;
    for (int k = 0; k < 16; k++) U(free, 0x80 * k) = free + 0x80 * (k + 1);                /* room for the function's copies of the faces */
    U(lists, 4) = U(lists, 0x18) = 16; U(lists, 8) = mem(); U(lists, 12) = free; U(lists, 0x1C) = mem(); U(U(lists, 0x1C), 0) = other;
    U(given, 0) = 2; U(given, 8) = faces; face(faces, 0, 1); face(faces + 0x70, 0.8f, -1); face(other + 8, 0.8f, -1);
    corner[0] = free + 0x80 + 0x24; corner[1] = other + 0x24;
    U(walker, 0xA8) = U(walker, 0x1DF4) = 0x30; U(walker, 0xAC) = mem(); U(walker, 0x1DF8) = mem();       /* the painting */
    v3(input, 1, 2, 0.1f); v3(input + 0x0C, 1, 0, 0); v3(input + 0x18, 0, 1, 0); v3(input + 0x24, 0, 0, 1); F(input, 0x30) = step;
    F(input, 0x44) = 0.3f; F(input, 0x4C) = 1; F(input, 0x50) = 0.5f; F(input, 0x54) = 0.45f;             /* its right and left half */
    F(input, 0x60) = 1; F(input, 0x6C) = 0.5f; U(input, 0x90) = given;
}
static void steps(void) {
    static const struct { float step, left; } T[] = {{0.25f, 0}, {0.25f, 0.1f}, {0.25f, 0.25f}, {-0.25f, 0}, {-0.25f, 0.1f},
                                                        {-0.25f, 0.25f}};
    for (unsigned i = 0; i < sizeof T / sizeof *T; i++) {
        float went = T[i].step > 0 ? T[i].step - T[i].left : T[i].step + T[i].left;
        room(T[i].step); left[0] = T[i].left;
        poison(); func_001EA96C(walker, input);
        CASE(i, B(walker, 0x3BAE) == 1 && near(F(walker, 0x30), 1 + went) && F(walker, 0x34) == 2 && near(F(walker, 0x38), 0));
        CASE(i, near(F(walker, 0x78), went) && !*anew);
        for (int n = 0; n < 2; n++) {                                                      /* the place, 0.05 into the wall */
            CASE(i, near(point[n][0], 1 + went));
            CASE(i, near(point[n][1], 2) && near(point[n][2], -0.05f));
        }
    }
}

/* No step: only the painting has to find its room */
static void painting(void) {
    static const struct { int from; float first, second, still; const char *calls, *anew; float went; int to; } T[] = {
        {0, 0, 0.2f, 0, "LRL", "1", -0.2f, 1}, {1, 0, 0.2f, 0, "RLR", "0", 0.2f, 0},       /* no room on the second side */
        {0, 0, 0.2f, 0.3f, "LRL", "1", -0.2f, 1}, {1, 0, 0.2f, 0.3f, "RLR", "0", 0.2f, 0}, /* and the new painting does not fit either */
        {0, 0.2f, 0, 0, "LRR", "", 0.2f, 0}, {1, 0.2f, 0, 0, "RLL", "", -0.2f, 1}};        /* no room on the first side: only pushed */
    for (unsigned i = 0; i < sizeof T / sizeof *T; i++) {
        room(0); B(walker, 0x3DC0) = T[i].from; F(walker, 0x3B40) = 7;                     /* +0x3B40: the last good place */
        left[0] = T[i].first; left[1] = T[i].second; still = T[i].still;
        poison(); func_001EA96C(walker, input);
        CASE(i, !strcmp(calls, T[i].calls) && !strcmp(anew, T[i].anew));
        CASE(i, near(F(walker, 0x30), 1 + T[i].went) && near(F(walker, 0x78), T[i].went));
        CASE(i, B(walker, 0x3DC0) == T[i].to);
        CASE(i, B(walker, 0x3BAE) == (T[i].still == 0));                                   /* in the wall or not */
        CASE(i, near(F(walker, 0x3B40), T[i].still == 0 ? 1 + T[i].went : 7));
    }
}

static void *all(void *unused) { (void)unused; steps(); painting(); return NULL; }
int main(void) {
    pthread_attr_t a; pthread_t t; void *stack = lowalloc(0x100000);                       /* (locals' addresses are words of the texts) */
    setvbuf(stdout, NULL, _IONBF, 0);
    pthread_attr_init(&a);
    if (pthread_attr_setstack(&a, stack, 0x100000) || pthread_create(&t, &a, all, NULL)) { perror("found_21"); return 1; }
    pthread_join(t, NULL);
    printf("found_21: %s\n", fails ? "FAILED" : "ok");
    return fails != 0;
}
