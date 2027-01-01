/* Checks for corrections of BOOT_LOG 250 (converted texts beside the game's code), expected values from the EU disassembly:
 *   0026D488: 0016898C, which starts the second animation of a Rupee Like, gets the frames to blend over, 10, at +0x54 and a byte 0 at
 *            +0x58 (EU 26D638 strb r7, [sp, #0x5c] ; 26D654 str ip, [sp, #0x58], the block being at sp+4);
 *   002F5304: Yuga turns from one angle to another. All three angles are taken from -180 to 180 degrees (EU 2F5474 cmp sl, #0 ;
 *            2F5480 vsublt.f32 s18, s2, s1); the text left the third one between 0 and 360.
 * poison() (poison.h) makes a lost result a known wrong value. On -m64 the texts go through tools/ptr32.py --native, as
 * tools/link64.sh does it, and run on a stack below 4 GiB. */
#include <math.h>
#include <pthread.h>
#include <setjmp.h>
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
#define ALL(a) uint32_t a
#define TEXT(s) char s[] = "";
static uint32_t w(const void *p) { return (uint32_t)(uintptr_t)p; }
#define F(o, off) (*(float *)(uintptr_t)((o) + (off)))
#define U(o, off) (*(uint32_t *)(uintptr_t)((o) + (off)))
#define B(o, off) (*(uint8_t *)(uintptr_t)((o) + (off)))
static uint32_t mem(void) { return w(lowalloc(0x4000)); }
static jmp_buf enough;                                                                     /* the rest of the function is not looked at */

/* ---- the second animation of a Rupee Like */
uint32_t func_0026D488(uint32_t self, uint32_t from);
ALL(DAT_0026d984); ALL(DAT_0026d988); ALL(DAT_0026d98c); ALL(DAT_0026d990); ALL(DAT_0026d994); ALL(DAT_0026d998); ALL(DAT_0026d9a4); ALL(DAT_0026d9a8) = 0x3F800000;
ALL(DAT_0026d9ac) = 0xBF800000; ALL(DAT_0026d9b0); ALL(DAT_0026d9b4); ALL(DAT_0026d9b8); ALL(DAT_0026d9bc); ALL(DAT_0026d9c0); ALL(DAT_0026de20); ALL(DAT_0026de30);
ALL(DAT_0026de50);
TEXT(s_cStateBase_AttackPlayer_0026da00) TEXT(s_cStateBase_ChasePlayer_0026d9e8) TEXT(s_cStateBase_Die_0026ddd8) TEXT(s_cStateBase_EatStart_0026da18)
TEXT(s_cStateBase_Eat_0026dd94) TEXT(s_cStateBase_GoHome_0026d9d4) TEXT(s_cStateBase_Reaction_0026ddc4) TEXT(s_cStateBase_Run_0026ddb4)
TEXT(s_cStateBase_Spit_0026dda4) TEXT(s_cStateBase_Walk_0026d9c4) TEXT(s_cState_ChangeLike_0026ddfc) TEXT(s_cState_Erase_0026de10) TEXT(s_cState_RupeeWait_0026dde8)
TEXT(s_color_0026d99c) TEXT(s_locator1_0026de24)
static uint32_t made, animation; static int started;
uint32_t func_00656370(uint32_t self, uint32_t from, int a, uint32_t b) { CHECK(self && from && a == 1 && !b); poison(); return made; }
uint32_t func_0010BAB4(uint32_t size) { CHECK(size == 0xA8); poison(); return animation; }
uint32_t func_0016A2FC(uint32_t p, int a, uint32_t b, int c) { CHECK(p == animation && a == 1 && !b && c == 1); poison(); return p; }
void func_0016898C(uint32_t p, uint32_t how) {
    CHECK(p == animation && U(how, 0) == 1 && U(how, 4) == 3 && U(how, 0x18) == 0xBF800000 && U(how, 0x1C) == 0x3F800000 && B(how, 0x20) == 0xFF);
    CHECK(U(how, 0x54) == 10 && !B(how, 0x58));
    started++; longjmp(enough, 1);
}
NOTHING(func_0021992C) NOTHING(func_004FB344) NOTHING(func_004FACA4) NOTHING(func_004FB468) NOTHING(func_004F5BD8) NOTHING(func_0014DF18) NOTHING(func_0026D050)
NOTHING(func_00169608) NOTHING(func_0016A02C)
NEVER(func_00100118) NEVER(func_0010BA78) NEVER(func_0010BEC4) NEVER(func_0010CEE0) NEVER(func_00168E9C) NEVER(func_004CEAF0) NEVER(func_004D8AEC) NEVER(func_004F88A0)
NEVER(func_0054DDF4) NEVER(func_00564A78) NEVER(func_006609A0)
static void blend(void) {
    made = mem(); animation = mem(); started = 0; DAT_0026d98c = mem();
    for (uint32_t o = 0x2C0; o < 0x400; o += 4) U(made, o) = mem();                        /* (the model, whose +0x1CC is asked for) */
    poison();
    if (!setjmp(enough)) func_0026D488(made, mem());
    CHECK(started == 1);
}

/* ---- from one angle to another */
void func_002F5304(uint32_t self, uint32_t joint, uint32_t place);
ALL(DAT_002f5674); ALL(DAT_002f5678) = 0x3F800000; ALL(DAT_002f567c) = 0x33B40000; ALL(DAT_002f5680) = 0x43B40000; ALL(DAT_002f5684); ALL(DAT_002f5688) = 0x4B360B61;
ALL(DAT_002f568c) = 0x41F00000; ALL(DAT_002f5690) = 0x3E19999A; ALL(DAT_002f5694) = 0x3E19999A; ALL(DAT_002f5698) = 0x3E199998; ALL(DAT_002f569c) = 0x3E199998;
ALL(DAT_002f56a0) = 0x3F59999A; ALL(DAT_002f56a4) = 0x40200000; ALL(DAT_002f56a8) = 0x41600000; ALL(DAT_002f56ac) = 0x02222222; ALL(DAT_002f56b0) = 0x3E800000;
ALL(DAT_002f56b4) = 0xC1100000; ALL(DAT_002f5834); ALL(DAT_002f5838);
static uint32_t link, angle[3]; static int asked; static float share;
#define DEGREES(x) ((uint32_t)(int64_t)((x) / 360.0 * 4294967296.0))
uint32_t func_0052FBA0(uint32_t list, uint32_t id) { CHECK(list && id == 5); poison(); return link; }
uint32_t func_00687EA0(uint32_t o) { CHECK(o == link); poison(); return o; }
float func_00552C88(uint32_t o) { CHECK(o == link); poison(); return -1; }
uint32_t func_0068C690(uint32_t v) { CHECK(v != 0); poison(); return angle[asked++ % 3]; }
float func_003E19E8(float a, float b, float c, float d, float e) { (void)a; (void)b; (void)c; (void)d; share = e; poison(); return 0; }
static uint32_t nowhere(void) { static uint32_t p; return p ? p : (p = mem()); }
uint32_t func_00520FC0(void) { poison(); return nowhere(); }
NOTHING(func_00114608) NOTHING(func_00115C54) NOTHING(func_00115C70) NOTHING(func_00115D70) NOTHING(func_004D8054) NOTHING(func_0051D2F4) NOTHING(func_0051D39C)
static void turn(void) {
    /* where he starts, where he is, where he ends, and how far that is; the second and the third come with 180 degrees more */
    static const struct { double from, now, to; float part; } T[] = {{-170, -160, -150, 0.5f}, {-170, -165, -150, 0.25f}, {10, 20, 50, 0.25f}, {-20, 0, 20, 0.5f}, {170, 175, -170, 0.25f}};
    for (unsigned i = 0; i < sizeof T / sizeof *T; i++) {
        uint32_t self = mem(), joint = mem(), place = mem();
        DAT_002f5674 = mem(); U(DAT_002f5674, 0) = mem(); link = mem(); U(self, 0xCA8) = 5; B(self, 0x8CC) = 0x1D; U(self, 0xC28) = 1;
        angle[0] = DEGREES(T[i].now); angle[1] = DEGREES(T[i].to + 180); angle[2] = DEGREES(T[i].from + 180); asked = 0; share = -99;
        poison(); func_002F5304(self, joint, place);
        CASE(i, asked == 3 && fabsf(share * 0.15f - T[i].part) < 1e-4f);
    }
}

static void *all(void *unused) { (void)unused; blend(); turn(); return NULL; }
int main(void) {
    pthread_attr_t a; pthread_t t; void *stack = lowalloc(0x100000);                       /* (locals' addresses are words of the texts) */
    setvbuf(stdout, NULL, _IONBF, 0);
    pthread_attr_init(&a);
    if (pthread_attr_setstack(&a, stack, 0x100000) || pthread_create(&t, &a, all, NULL)) { perror("found_20"); return 1; }
    pthread_join(t, NULL);
    printf("found_20: %s\n", fails ? "FAILED" : "ok");
    return fails != 0;
}
