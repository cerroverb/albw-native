/* compilefix: USA 006769A8 (EU 00676980), word filter: one value into a list of a set of states: a copy of the value, then
 * 00676878, whose result (0: no memory left) is this function's: EU 676994 bl ; 676998 pop {r3, pc} leaves r0 alone, and
 * 003D9234 asks for it (EU 3D92B4 cmp r0, #0). The converted one was `void`: what 003D9234 then saw was the word that the
 * compiler's stack check left in the register, never 0 (BOOT_LOG 250). */
#include "ghidra_types.h"

extern undefined4 func_00676878(undefined4 *param_1,int param_2,undefined4 *param_3,int param_4);

// USA 006769A8 <- EU 00676980

int func_006769A8(undefined4 *param_1,undefined4 *param_2,int param_3)

{
  undefined4 local_10[1];

  local_10[0] = *param_2;
  return func_00676878(param_1,(int)param_2,local_10,param_3);
}
