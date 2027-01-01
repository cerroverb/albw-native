/* compilefix: USA 0058D794 (EU 0058D76C), three numbers of a game that is being played (0057559C, from +0x124 -> +0x110), and
 * whether any of them is not 0: EU 58D778 jumps to 0057559C and leaves its answer, 58D77C mov r0, #0 without a game. 00373EEC
 * asks for it (EU 374044 cmp r0, #0), a question of a conversation. The matched source is a `void`: without a game the answer was
 * what the register held, the address of one of the numbers, so yes instead of no (BOOT_LOG 250). */
#include "ghidra_types.h"

extern bool func_0057559C(int param_1,byte *param_2,byte *param_3,byte *param_4);

// USA 0058D794 <- EU 0058D76C

undefined4 func_0058D794(int param_1,byte *param_2,byte *param_3,byte *param_4)

{
  if (*(int *)(param_1 + 0x124) != 0) {
    return func_0057559C(*(int *)(param_1 + 0x124),param_2,param_3,param_4) != 0;
  }
  *param_4 = 0;
  *param_3 = 0;
  *param_2 = 0;
  return 0;
}
