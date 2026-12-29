/* compilefix: USA 001488B8 (EU 001488B8), written from the EU ARM. Not a compile failure: the snapshot's matched
 * source (decomp/src/src/work7/gpt15/variants/001488B8/v0.cpp) types the third argument bool, but it is the actor
 * handle of the last Sand Rod object. The ARM passes the whole register on:
 *   001488C0 str r3, [sp] ; 001488C4 mov r3, r2 ; 001488C8 mov r2, r1 ; 001488CC mov r0, #0 ; mov r1, r12 (= r0)
 *   001488D4 bl 00148724
 * and armcc needs no instruction for a bool argument either, so the source matches. On i386 the callee widens a bool
 * argument itself (movzbl): 00148724 got the handle's low byte, 0052FBA0 found no such actor, and 0014835C, which
 * lets the last rod's pillars collapse, was not called. The new rod's 00147DBC still took their collision away
 * (0024FED0), so the old row stood there without being solid: with the Sand Rod until its time was up, with the Nice
 * Sand Rod (no time limit) for good (GitHub #213). CLASS narrow parameter (BOOT_LOG 239). Confidence: high. */
#include "ghidra_types.h"

extern int func_00148724(undefined4 param_1, undefined4 *param_2, uint param_3, uint param_4, int param_5);

int func_001488B8(undefined4 *param_1, uint param_2, uint param_3, int param_4)
{
    return func_00148724(0, param_1, param_2, param_3, param_4);
}
