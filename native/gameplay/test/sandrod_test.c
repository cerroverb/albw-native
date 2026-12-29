/* Checks for native/compilefix/func_001488B8.c (USA and EU 001488B8, GitHub #213): Link's Sand Rod makes a new
 * rod object and passes the last one's whole 32-bit handle on, so that 00148724 finds it and lets its pillars
 * collapse. The snapshot's matched source types the handle bool: the i386 builds (Linux, Windows) passed its low
 * byte only, no rod was found, and the old row stayed on screen; -m64 and ARM code happens to pass the register on
 * untouched, so only the -m32 run fails with it. Expected values from the EU disassembly (001488B8..001488D8). */
#include <stdint.h>
#include <stdio.h>
#include "lowmem.h"

int func_001488B8(uint32_t *pos, uint32_t angle, uint32_t last_rod, int nice);   /* as 00366158 declares it */

static int fails;
#define CHECK(c) do { if (!(c)) { printf("FAIL %s:%d %s\n", __FILE__, __LINE__, #c); fails++; } } while (0)

static int ncalls, a_nice;
static uint32_t a_parent, *a_pos, a_angle, a_last;
int func_00148724(uint32_t parent, uint32_t *pos, uint32_t angle, uint32_t last_rod, int nice) {
    ncalls++;
    a_parent = parent; a_pos = pos; a_angle = angle; a_last = last_rod; a_nice = nice;
    return 0x5A5B5C5D;
}

int main(void) {
    static const uint32_t handle[] = {
        0,            /* no rod yet */
        0x00000100,   /* low byte 0: the old code took it for "no rod" */
        0x01230456,   /* low byte not 0: the old code looked for handle 0x56 */
        0x80000001, 0xFFFFFFFF
    };
    uint32_t *pos = lowalloc(12);
    for (unsigned i = 0; i < sizeof handle / sizeof *handle; i++)
        for (int nice = 0; nice < 2; nice++) {
            ncalls = 0;
            CHECK(func_001488B8(pos, 0xC0000000u, handle[i], nice) == 0x5A5B5C5D);   /* the new rod's handle */
            CHECK(ncalls == 1 && a_parent == 0 && a_pos == pos && a_angle == 0xC0000000u);
            CHECK(a_last == handle[i]);                                              /* mov r3, r2: all of it */
            CHECK(a_nice == nice);
        }
    printf("sandrod_test: %s (%d failures)\n", fails ? "FAILED" : "ok", fails);
    return fails != 0;
}
