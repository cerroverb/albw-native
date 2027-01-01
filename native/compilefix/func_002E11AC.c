/* compilefix: USA 002E11AC (EU 002E1188), a box that grows with each point it gets; +0x1C, a whole number, says whether it has one yet:
 * EU 2E1188 ldr r3, [r0, #0x1c] ; 2E1190 cmp r3, #0 ; 2E1194 beq (the first point). The text compared it as a float, for which
 * 80000000 is a 0, too (BOOT_LOG 250). The text is the converted one but for that. */
#include "ghidra_types.h"


// USA 002E11AC <- EU 002E1188 (Ghidra, non-matching)

void func_002E11AC(float *param_1,float *param_2,float param_3,float fparam_0)

{
  float fVar1;

  fVar1 = *param_2;
  if (ALBW_AS_U32(param_1[7]) == 0) {
    *param_1 = fVar1;
    param_1[1] = param_2[1];
    param_1[2] = param_2[2];
    param_1[3] = *param_2;
    param_1[4] = param_2[1];
    param_1[5] = param_2[2];
  }
  else {
    if (*param_1 <= fVar1) {
      fVar1 = *param_1;
    }
    *param_1 = fVar1;
    fVar1 = param_1[1];
    if (param_2[1] < param_1[1]) {
      fVar1 = param_2[1];
    }
    param_1[1] = fVar1;
    fVar1 = param_1[2];
    if (param_2[2] < param_1[2]) {
      fVar1 = param_2[2];
    }
    param_1[2] = fVar1;
    fVar1 = param_1[3];
    if (param_1[3] <= *param_2) {
      fVar1 = *param_2;
    }
    param_1[3] = fVar1;
    fVar1 = param_1[4];
    if (param_1[4] <= param_2[1]) {
      fVar1 = param_2[1];
    }
    param_1[4] = fVar1;
    fVar1 = param_1[5];
    if (param_1[5] <= param_2[2]) {
      fVar1 = param_2[2];
    }
    param_1[5] = fVar1;
  }
  if ((uint)ALBW_AS_U32(param_3) <= (uint)ALBW_AS_U32(param_1[7])) {
    param_3 = param_1[7];
  }
  param_1[7] = param_3;
  if (fparam_0 <= param_1[8]) {
    fparam_0 = param_1[8];
  }
  param_1[8] = fparam_0;
  return;
}
