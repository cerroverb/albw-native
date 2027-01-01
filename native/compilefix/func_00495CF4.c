/* compilefix: USA 00495CF4 (EU 00495CCC), a debug menu's renderer draws a scroll bar: the whole of it, and then the part from
 * fparam_0 to fparam_1 (0 to 1) of its height. Both go through its own function at +0x28, which takes six words: itself, the
 * place, the size, two colours and a flag, the last two on the stack (EU 495CF0 stm sp, {r0, r7} ; 495D4C stm sp, {r0, r7}).
 * The matched source imitated that stack with a local and passed four words, the second time with three floats behind them
 * (BOOT_LOG 250). Only the debug menus use it. */
#include "ghidra_types.h"

extern undefined4 bss_0079DD48[];
extern undefined4 bss_0079DFCC[];

// USA 00495CF4 <- EU 00495CCC

void func_00495CF4(int *param_1,undefined4 *param_2,float *param_3,float fparam_0,float fparam_1)

{
  float size[2];
  undefined4 place[3];

  (**(code **)(*param_1 + 0x28))(param_1,param_2,param_3,bss_0079DD48,bss_0079DD48,0);
  size[0] = param_3[0];
  size[1] = param_3[1] * (fparam_1 - fparam_0);
  place[0] = param_2[0];
  place[1] = ALBW_AS_U32(ALBW_AS_F32(param_2[1]) - param_3[1] * fparam_0);
  place[2] = 0;
  (**(code **)(*param_1 + 0x28))(param_1,place,size,bss_0079DFCC,bss_0079DFCC,0);
}
