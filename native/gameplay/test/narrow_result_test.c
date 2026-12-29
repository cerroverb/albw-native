/* Checks for native/compilefix/narrow_results.c: four matched sources read a 32-bit result as a bool (the class of
 * GitHub #213, BOOT_LOG 240). The ARM compares the whole register with 0; the i386 builds took %al for 0 or 1.
 *   00392E48 answers 0..5 (4: ordinary ground): a heart (004E85A0) and a magic bottle (00287F44) that lost their tool
 *   made a state number out of it, past the end of their state tables; 004E00AC has the same type and came out right.
 *   004C9B74 answers an actor handle: the bee (004C92BC) overlooked an enemy whose handle ends in 00.
 * Expected values from the EU disassembly (004E8578, 00287F6C, 004E0084, 004C9294). */
#include <stdint.h>
#include <stdio.h>
#include "lowmem.h"

/* called through vtable slots / state tables, with the object alone */
void func_004E85A0(uint32_t self);
void func_00287F44(uint32_t self);
void func_004E00AC(uint32_t self);
void func_004C92BC(uint32_t self);

static int fails;
#define CHECK(c) do { if (!(c)) { printf("FAIL %s:%d %s (result %#x)\n", __FILE__, __LINE__, #c, result); fails++; } } while (0)
static uint32_t w(const void *p) { return (uint32_t)(uintptr_t)p; }

static uint32_t result, self, sm, state;   /* what the callee answers; the state change that follows */
static int nground, nsearch, nstep, nchange, which;
int func_00392E48(uint32_t *pos, int a1, uint32_t *a2, uint8_t a3) {
    nground++;
    CHECK(w(pos) == self + 0x3D0 && a1 == 1 && a2 == 0 && a3 == 0);
    return (int)result;
}
uint32_t func_004CABC0(int p) { CHECK((uint32_t)p == self && nsearch == 0); nstep++; return 0; }
uint32_t func_004C9B74(int p) { CHECK((uint32_t)p == self && nstep == 1); nsearch++; return result; }
static void change(int n, char *p, uint32_t s) { nchange++; which = n; sm = w(p); state = s; }
void func_0066AB60(char *p, uint32_t s) { change(0, p, s); }
void func_00661480(char *p, uint32_t s) { change(1, p, s); }
void func_0066A650(char *p, uint32_t s) { change(2, p, s); }
void func_0066A284(char *p, uint32_t s) { change(3, p, s); }

int main(void) {
    static const struct { void (*f)(uint32_t); uint32_t sm, zero, other; } item[] = {
        {func_004E85A0, 0x4DC, 4, 1}, {func_00287F44, 0x4DC, 6, 2}, {func_004E00AC, 0x4D4, 7, 0}};
    /* the game answers 0..5; the last two check that all 32 bits count (004E00AC is right for 0..5 with a bool too) */
    static const uint32_t ground[] = {0, 1, 2, 3, 4, 5, 0x100, 0x80000000};
    static const uint32_t handle[] = {0, 1, 0x05000070, 0x01400100, 0x80000000, 0xFFFFFF00};
    self = w(lowalloc(0x1000));
    for (int i = 0; i < 3; i++)
        for (unsigned g = 0; g < sizeof ground / sizeof *ground; g++) {
            result = ground[g];
            nground = nchange = 0;
            item[i].f(self);
            CHECK(nground == 1 && nchange == 1 && which == i && sm == self + item[i].sm);
            CHECK(state == (result == 0 ? item[i].zero : item[i].other));   /* cmp r0, #0 ; moveq ; movne */
        }
    for (unsigned i = 0; i < sizeof handle / sizeof *handle; i++) {
        result = handle[i];
        nstep = nsearch = nchange = 0;
        func_004C92BC(self);
        CHECK(nstep == 1 && nsearch == 1 && nchange == (result != 0));      /* cmp r0, #0 ; beq */
        CHECK(result == 0 || (which == 3 && sm == self + 0x8BC && state == 7));
    }
    printf("narrow_result_test: %s (%d failures)\n", fails ? "FAILED" : "ok", fails);
    return fails != 0;
}
