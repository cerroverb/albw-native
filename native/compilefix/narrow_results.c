/* compilefix: four functions written from the EU ARM. Not compile failures: the snapshot's matched sources declare a
 * callee's 32-bit result `bool`. The ARM compares the whole of r0 with 0; clang on i386 takes %al for 0 or 1. (By the
 * ARM ABI the callee has extended a bool result, so armcc needs no instruction for it and the sources match.)
 * CLASS narrow type, the result side of GitHub #213 (BOOT_LOG 239, 240).
 *
 * 00392E48 says what the ground under a point is, 0..5 (EU 00392E84 mov r4, #5: none; 00392F64..00392F90: 0, 1, 2 or,
 * for ordinary ground, 4). On i386 `bool ? a : b` became arithmetic on %al:
 *   004E85A0 (EU 004E8578) ObjHeart, vtable + 0x58, called by the item update 0037CDA8 once the tool that carries the
 *     heart is gone: `cmp r0, #0 ; moveq r1, #4 ; movne r1, #1`. i386: 3 * (4 ^ 1) + 1 = state 16 of 6; the item's next
 *     state call (0037D474) then takes its handler from past the table: a crash on that frame
 *   00287F44 (EU 00287F6C) ObjMagicBottle, the same slot: 6 or 2. i386: 4 * (4 ^ 1) + 2 = state 22 of 8, the same crash
 *   004E00AC (EU 004E0084) 7 or 0. Same wrong type; clang's code for it (testb %al, %al) happened to be right
 * 004C9B74 returns the actor handle of the nearest enemy, 0 for none:
 *   004C92BC (EU 004C9294) the bee following Link: `cmp r0, #0 ; beq`, else state 7 (attack). i386 tested %al and
 *     overlooked an enemy whose handle ends in 00
 * Confidence: high (instruction-level). */
#include "ghidra_types.h"
#include "gptr.h"

extern int func_00392E48(undefined4 *param_1, int param_2, undefined4 *param_3, undefined1 param_4);
extern undefined4 func_004C9B74(int param_1);
extern undefined4 func_004CABC0(int param_1);
/* native/robust: state machine changeState(sm, new state) */
extern void func_0066AB60(char *sm, uint32_t newState);
extern void func_00661480(char *sm, uint32_t newState);
extern void func_0066A650(char *sm, uint32_t newState);
extern void func_0066A284(char *sm, uint32_t newState);

static int ground_under(uint self)
{
    return func_00392E48(GPTR_TO(undefined4, self + 0x3D0), 1, 0, 0);   /* the actor's position */
}

void func_004E85A0(uint self)
{
    func_0066AB60(GPTR_TO(char, self + 0x4DC), ground_under(self) == 0 ? 4 : 1);
}

void func_00287F44(uint self)
{
    func_00661480(GPTR_TO(char, self + 0x4DC), ground_under(self) == 0 ? 6 : 2);
}

void func_004E00AC(uint self)
{
    func_0066A650(GPTR_TO(char, self + 0x4D4), ground_under(self) == 0 ? 7 : 0);
}

void func_004C92BC(uint self)
{
    func_004CABC0((int)self);
    if (func_004C9B74((int)self) != 0)
        func_0066A284(GPTR_TO(char, self + 0x8BC), 7);
}
