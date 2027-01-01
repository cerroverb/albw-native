/* compilefix: func_0067F858, the converted stage-2 text (build/decomp/ghidra_fallback/ghidra_analyzed5_v4/006/func_0067F858.c) with `this` restored in 1
 * member-function-pointer call(s) by tools/pmf_this_fix.py (BOOT_LOG 140): this = BASE + (adj >> 1).
 * The number that the function sets (fparam_0: volume, pitch, pan, ... of the tracks of a sequence, which the bits of param_2
 * choose) went missing: EU 67F844 keeps s0, 67F884 gives it to each call, and 416ED0, 416F7C, 41710C, 417A10, 417ADC and 417C5C
 * store it (vstr s0). The text left it out (BOOT_LOG 250). */
#include "ghidra_types.h"


// USA 0067F858 <- EU 0067F830 (Ghidra, non-matching)

void func_0067F858(int param_1,uint param_2,undefined *param_3,uint param_4,float fparam_0)

{
  int iVar1;
  code *pcVar2;
  int iVar3;
  
  iVar3 = 0;
  do {
    if (param_2 == 0) {
      return;
    }
    if ((((param_2 & 1) != 0) && (iVar3 < 0x10)) &&
       (iVar1 = *(int *)(param_1 + iVar3 * 4 + 0x90), iVar1 != 0)) {
      pcVar2 = (code *)param_3;
      if ((param_4 & 1) != 0) {
        pcVar2 = *(code **)(param_3 + *(int *)(iVar1 + ((int)param_4 >> 1)));
      }
      (*(void (*)(int *,float))pcVar2)(((int *)((int)(iVar1) + ((int)param_4 >> 1))),fparam_0);   /* this restored (pmf_this_fix) */
    }
    iVar3 = iVar3 + 1;
    param_2 = param_2 >> 1;
  } while (iVar3 < 0x10);
  return;
}
