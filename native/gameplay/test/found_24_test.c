/* Checks for corrections of BOOT_LOG 250: whole numbers below 0 from floats, which `(uint)x` does not give on ARM
 * (tools/signed_cast_fix.py).
 *   00359794: Lynel looks at Link, his head by 0.7 and his chest by 0.3 of the angle, to both sides (EU 3597DC, 35981C vcvt.s32.f32);
 *   003A42E8: the same by a share that is his own (+0x40).
 * run_tests.sh builds this with -fsanitize=float-cast-overflow, which stops the program at a cast that C does not define: on i386 and
 * x86-64 the old texts give the right bits by chance. tools/tests/signed_cast_test.py looks for such casts in all texts.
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

static uint32_t joints; static int x, y, z, turned, copied;
int func_00491E80(uint32_t m, int a, int b, int c) { CHECK(m); x = a; y = b; z = c; turned++; poison(); return 0; }
int func_001151EC(uint32_t to, uint32_t from) { CHECK(to && from); copied += to >= joints && to < joints + 0x300; poison(); return 0; }
int func_001157FC(uint32_t to, uint32_t a, uint32_t b) { CHECK(to == a && b); poison(); return 0; }
int func_0011593C(uint32_t to) { CHECK(to); poison(); return 0; }

/* the joints 3, 4 and 5 of a model; turned by these parts of the angle */
float DAT_00359894 = 0.7f, DAT_00359898 = 0.3f, DAT_003a4434 = 1.0f;
int func_00359794(uint32_t look, uint32_t unused, int joint);
int func_003A42E8(uint32_t look, uint32_t unused, int joint);
static uint32_t model(void) { uint32_t m = mem(), s = mem(); joints = mem(); U(m, 0x24) = s; U(s, 0x14) = joints; return m; }
static void lynel(void) {
    static const int ANGLE[] = {0x20000000, -0x20000000, -0x7FFFFF80, -5};
    for (int i = 0; i < 4; i++) for (int j = 3; j < 6; j++) {
        uint32_t look = mem(), who = mem();
        U(look, 4) = who; U(who, 0x40C) = model(); U(look, 8) = 3; U(look, 0xC) = 4; U(look, 0x10) = 5;
        U(look, 0x14) = (uint32_t)ANGLE[i]; U(look, 0x18) = 77;
        int want = j == 5 ? ANGLE[i] : (int)((float)ANGLE[i] * (j == 3 ? 0.7f : 0.3f));
        turned = copied = 0; poison(); CASE(10 * i + j, func_00359794(look, 0, j) == 0 && turned == 1 && copied == 1);
        CASE(10 * i + j, x == 77 && y == want && z == 0);
    }
}
static void share(void) {
    for (int i = 0; i < 4; i++) {
        uint32_t look = mem(); int joint = 3 + (i & 1), angle = i & 2 ? -0x30000000 : 0x30000000;
        U(look, 8) = model(); U(look, 0xC) = 3; U(look, 0x10) = 4; U(look, 0x14) = 5; F(look, 0x40) = 0.25f;
        U(look, 0x18) = (uint32_t)angle;
        turned = copied = 0; poison(); CASE(i, func_003A42E8(look, 0, joint) == 1 && turned == 1 && copied == 1);
        CASE(i, x == 0 && y == (int)((float)angle * (joint == 3 ? 0.25f : 0.75f)) && z == 0);
    }
}

static void *all(void *unused) { (void)unused; lynel(); share(); return NULL; }
int main(void) {
    pthread_attr_t a; pthread_t t; void *stack = lowalloc(0x100000);                       /* (locals' addresses are words of the texts) */
    setvbuf(stdout, NULL, _IONBF, 0);
    pthread_attr_init(&a);
    if (pthread_attr_setstack(&a, stack, 0x100000) || pthread_create(&t, &a, all, NULL)) { perror("found_24"); return 1; }
    pthread_join(t, NULL);
    printf("found_24: %s\n", fails ? "FAILED" : "ok");
    return fails != 0;
}
