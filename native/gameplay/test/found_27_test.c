/* Checks for a correction of BOOT_LOG 250: an angle beyond half a turn.
 *   00394E74 (QuakeSlot_Calc): one step of the camera's quakes, a sine or cosine that dies down. The angle is a whole number of 2^32 for a turn,
 *            made from a float with a sign (EU 394EE8 vcvt.s32.f32): from half a turn on it stays 7FFFFFFF, to the other side 80000000. The
 *            sine is about 0 there and the picture keeps still, the cosine is at its far end. `(uint)x` went on to a whole turn, on every
 *            platform. (On ARM every angle below 0 became 0 as well.)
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
#define H(o, off) (*(uint16_t *)(uintptr_t)((o) + (off)))
#define B(o, off) (*(uint8_t *)(uintptr_t)((o) + (off)))

int func_00394E74(uint32_t slot);
float DAT_00394f68 = 0, DAT_00394f74 = 0x1p-24f, DAT_00394f78 = 1;       /* EU 394F68..394F78 */
int *DAT_00394f6c; uint32_t DAT_00394f70;

/* what step k of a quake of 200 steps has to give: 256 places of a turn, each with its step to the next one */
static float wants(int k, float speed, int cosine) {
    double x = (double)k * 0x10000 * speed;
    uint32_t angle = x >= 2147483647.0 ? 0x7FFFFFFFu : x <= -2147483648.0 ? 0x80000000u : (uint32_t)(int32_t)x;
    float *at = (float *)(uintptr_t)(DAT_00394f70 + (angle >> 24) * 16), rest = (float)(angle & 0xFFFFFF), share = (float)(200 - k) / 200;
    volatile float between = at[cosine ? 3 : 1] * rest; between = between * 0x1p-24f;
    volatile float v = at[cosine ? 2 : 0] + between; if (cosine) v = v - 1;
    v = v * share; v = v * 3;
    return speed < 0 ? -v : v;
}
static void *all(void *unused) {
    (void)unused;
    uint32_t slot = w(lowalloc(0x40)), table = w(lowalloc(256 * 16));
    for (int i = 0; i < 256; i++) { F(table, 16 * i) = i < 128 ? i + 1.0f : -(float)i; F(table, 16 * i + 4) = 0.25f; F(table, 16 * i + 8) = 1000.0f + i; F(table, 16 * i + 12) = 0.5f; }
    DAT_00394f70 = table; DAT_00394f6c = lowalloc(4); *DAT_00394f6c = 0x10000;
    static const float SPEED[] = {16, 512, 700.5f, -512, -700.5f};         /* (from step 64 on, 47 on: half a turn) */
    for (int s = 0; s < 5; s++) for (int cosine = 0; cosine < 2; cosine++) {
        memset((void *)(uintptr_t)slot, 0, 0x40);
        H(slot, 0) = H(slot, 0x10) = 200; F(slot, 4) = 3; F(slot, 8) = SPEED[s]; B(slot, 0xD) = (uint8_t)cosine; H(slot, 0x12) = 2; F(slot, 0x14) = 7;
        poison(); CHECK(func_00394E74(slot) == 1 && F(slot, 0x14) == 0 && H(slot, 0x12) == 1 && H(slot, 0x10) == 200);         /* it waits first */
        for (int k = 1; k <= 200; k++) {
            poison(); int going = func_00394E74(slot);
            CASE(1000 * s + 500 * cosine + k, going == 1 && H(slot, 0x10) == 200 - k && F(slot, 0x14) == wants(k, SPEED[s], cosine));
        }
        poison(); CHECK(func_00394E74(slot) == 0);
    }
    return NULL;
}
int main(void) {
    pthread_attr_t a; pthread_t t; void *stack = lowalloc(0x100000);                       /* (locals' addresses are words of the texts) */
    setvbuf(stdout, NULL, _IONBF, 0);
    pthread_attr_init(&a);
    if (pthread_attr_setstack(&a, stack, 0x100000) || pthread_create(&t, &a, all, NULL)) { perror("found_27"); return 1; }
    pthread_join(t, NULL);
    printf("found_27: %s\n", fails ? "FAILED" : "ok");
    return fails != 0;
}
