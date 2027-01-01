/* compilefix: USA 0049F8F0 (EU 0049F8C8), sead's task manager is asked for another task (a change of place): a copy of the
 * request with the asker in it (+0x68) goes to 0049D884, whose answer (0: it cannot be done now) is this function's: EU
 * 49F8EC bl ; 49F8F0 add sp ; 49F8F4 pop {r4, pc} leaves r0 alone. The matched source is a `void`; its caller 0014B00C then
 * saw what the compiler had left in the register (BOOT_LOG 250). */
#include "ghidra_types.h"

extern undefined8 func_00110D44(undefined4 *param_1,byte *param_2,uint param_3);
extern undefined4 func_0049D884(int param_1,byte *param_2);

// USA 0049F8F0 <- EU 0049F8C8

int func_0049F8F0(int param_1,int param_2)

{
  _Alignas(8) unsigned char albw_frame[0x80];

  func_00110D44((undefined4 *)albw_frame,(byte *)param_2,0x80);
  *(int *)(albw_frame + 0x68) = param_1;
  return func_0049D884(*(int *)(param_1 + 0x5c),albw_frame);
}
