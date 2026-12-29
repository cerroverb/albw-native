/* Test helper: an argument that a call forgets must not be right by chance. poison() leaves a known wrong value where the
 * called function would look for it: in the stack below the caller (i386) and in the argument registers (x86-64). Call it
 * right before the function under test, and at the end of every stand-in that runs before the call in question.
 * The registers are set by hand in the last statement: a value that poison() returned would be dropped as unused. */
#ifndef ALBW_TEST_POISON_H
#define ALBW_TEST_POISON_H
#include <stdint.h>
#define POISON 0x5EEDF00Du
static __attribute__((noinline)) void poison(void) {
    volatile uint32_t pad[1024];
    for (int i = 0; i < 1024; i++) pad[i] = POISON;
#if defined(__x86_64__)
    __asm__ volatile("movl %0, %%edi\n\tmovl %0, %%esi\n\tmovl %0, %%edx\n\tmovl %0, %%ecx\n\tmovl %0, %%r8d\n\tmovl %0, %%r9d"
                     : : "i"(POISON) : "rdi", "rsi", "rdx", "rcx", "r8", "r9");
#endif
}
#endif
