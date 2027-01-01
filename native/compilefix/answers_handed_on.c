/* compilefix: twenty small functions written from the EU ARM. Not compile failures: the matched sources call them `void`, but the game has an
 * answer in r0 and callers go by it (BOOT_LOG 253).
 *
 * Nineteen ask whether there is an object and hand on what it says (`ldr r0 ; cmp r0, #0 ; beq to the end ; b` the other function): without
 * one r0 is the 0 that was just tested. Ours were right by luck: clang tests the pointer in %eax and leaves there what the other function
 * gave back. Who goes by it:
 *   0053ADFC (EU 53ADD4), 0053AE18 (EU 53ADF0)     how much life Link can have, and how much he has: 00389F74, by the table 6D78CC +0x3C and
 *                                                  +0x38 (EU 38A110, 38A154)
 *   004EDEDC (EU 4EDEB4)   do two shapes touch?    004EDD4C, by the table 6ED898 +0x18 (EU 4EDE34)
 *   003D2330 (EU 3D230C)   memory of this size:    003CECD4, 003CF2E8, 003D0040, 00563F64 (EU 3CEDE0, 3CEEB8, 3CF600, 3D00D0, 563F78)
 *   0040D9A0 (EU 40D980)   0040A7EC
 *   0056C508 (EU 56C4E0)   00569D04, 0058E538      0056D488 (EU 56D460)   0041A2DC
 *   005391EC (EU 5391C4)   00257A68, 002999EC      005845D8 (EU 5845B0)   00328634, 00328738, 0032FE04, 004E0550
 *   0058A4A8 (EU 58A480)   002A4DF4, 002A6084      0058D8F0 (EU 58D8C8)   001C5664, 00244D64, 00281798, 005740D8
 * and of what stands at +0x80 or +0xDC of an object:
 *   0051B0B4 (EU 51B08C)   004458B4, 00446B60, 0044B758 and others
 *   0058D860 (EU 58D838)   00576874                0058D874 (EU 58D84C)   00313418
 *   0058DB74 (EU 58DB4C)   00441BA8, 00441E44, 00442DCC, 00446DEC         0058DC10 (EU 58DBE8)   0030FAA0
 *   0058DC40 (EU 58DC18) and 00578DAC (EU 578D84), which it calls: 00423958
 *   0058DE90 (EU 58DE68)   00423790, 004458B4, 00446304 and others
 * The twentieth, 00101F80, says whether the console may go to sleep: 1, or 0 when that is not asked for or 0010939C does not want it (EU 101F8C,
 * 101F98, 101FB0). 00100EC4 goes by it (EU 100EDC). Ours left anything in %eax; the port never gets there.
 * Confidence: high (instruction-level). */
#include "ghidra_types.h"
#include "gptr.h"

#define W(a) (*GPTR_TO(uint32_t, a))
#define B(a) (*GPTR_TO(uint8_t, a))
#define P(a) GPTR_TO(void, a)
/* its virtual function at +n */
#define VIRTUAL(type, o, n) GFN(type, W(W(o) + (n)))

extern uint32_t data_0070B850[], data_0070FB60[], data_00715894[];

/* is there one at +off? then what it says (a byte where the other function gives one: on i386 the rest of %eax is not its own) */
#define ASK(name, off, type, other) \
    extern type other(void *); \
    uint32_t name(uint32_t self) { uint32_t o = W(self + (off)); return o ? (uint32_t)other(P(o)) : 0; }
ASK(func_0051B0B4, 0x80, uint32_t, func_0043D660)
ASK(func_005391EC, 0x10, uint32_t, func_001E007C)
ASK(func_0056D488, 0, uint32_t, func_00564678)
ASK(func_005845D8, 0x5B0, uint32_t, func_005486C4)
ASK(func_0058A4A8, 0x41C, int8_t, func_00521380)
ASK(func_0058D860, 0x80, uint32_t, func_00573738)
ASK(func_0058D874, 0x80, uint32_t, func_005737B8)
ASK(func_0058DB74, 0x80, _Bool, func_005737F8)
ASK(func_0058DC10, 0x80, _Bool, func_005737A4)
ASK(func_0058DE90, 0x80, _Bool, func_00573A00)

extern uint32_t func_004077E4(void *self, void *bank);
uint32_t func_00578DAC(uint32_t self)
{
    uint32_t o = W(self + 0xD0);
    return o ? func_004077E4(P(o), P(data_0070B850[0] + 0x10)) : 0;
}
uint32_t func_0058DC40(uint32_t self)
{
    uint32_t o = W(self + 0xDC);
    return o ? func_00578DAC(o) : 0;
}

/* Link's life in quarters of a heart: how much he can have, how much he has (+0x599 and +0x598 of his object) */
extern uint8_t func_005568A4(void *), func_005568B0(void *);
uint32_t func_0053ADFC(void) { return data_0070FB60[0] ? func_005568A4(P(data_0070FB60[0])) : 0; }
uint32_t func_0053AE18(void) { return data_0070FB60[0] ? func_005568B0(P(data_0070FB60[0])) : 0; }

extern uint32_t func_0042DD38(void *self, uint32_t shape, uint32_t at);
uint32_t func_004EDEDC(uint32_t self, uint32_t at, uint32_t other)
{
    uint32_t o = W(self + 0x10);
    return o ? func_0042DD38(P(o), W(other + 0x1C), at) : 0;
}

uint32_t func_003D2330(uint32_t a, uint32_t b)
{
    uint32_t o = data_00715894[1];
    return o ? VIRTUAL(uint32_t (*)(void *, void *, uint32_t), o, 0)(P(o), P(a), b) : 0;
}

uint32_t func_0040D9A0(uint32_t self, uint32_t a)
{
    uint32_t o = W(self);
    return o ? VIRTUAL(uint32_t (*)(void *, uint32_t, uint32_t), o, 0xC)(P(o), W(self + 0xC), a) : 0;
}

uint32_t func_0056C508(uint32_t self, uint32_t a)
{
    uint32_t o = W(self + 4);
    return o ? VIRTUAL(uint32_t (*)(void *, uint32_t), o, 8)(P(o), a) : 0;
}

uint32_t func_0058D8F0(uint32_t self)
{
    uint32_t o = W(self + 0x20);
    return o ? VIRTUAL(uint32_t (*)(void *), o, 0x68)(P(o)) : 0;
}

extern int8_t func_0010939C(void);
extern void func_0010A8D4(void *event);
uint32_t func_00101F80(uint32_t self)
{
    if (B(self + 0x17) == 0 || func_0010939C() == 0)
        return 0;
    B(self + 0x15) = 0;
    func_0010A8D4(P(self + 0x38));
    W(self + 0x10) = 1;
    return 1;
}
