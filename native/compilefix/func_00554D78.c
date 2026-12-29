/* compilefix: USA 00554D78 (EU 00554D50), written from the EU ARM: the distance of a wall camera.
 * CLASS lost value (BOOT_LOG 241, see lost_values.c): the converted text was void. The ARM returns a float in s0:
 *   r0 = [r0 + 0x1C] ; r1 = ldrsh [the pool's 00554D90 + r0] ; 0: the first row of the table at 00554D94, +4 ;
 *   else [[r0 + 0x94] + 0x18]
 * Only 0034D780 calls it. Confidence: high (instruction-level). */
#include "ghidra_types.h"

extern int DAT_00554d90;
extern int DAT_00554d94;

float func_00554D78(int param_1)
{
  int iVar1 = *(int *)(param_1 + 0x1c);
  int iVar2 = *(short *)(DAT_00554d90 + iVar1);

  if ((-1 < iVar2) && (iVar2 < 1)) {
    return *(float *)(DAT_00554d94 + iVar2 * 0x14 + 4);
  }
  return *(float *)(*(int *)(iVar1 + 0x94) + 0x18);
}
