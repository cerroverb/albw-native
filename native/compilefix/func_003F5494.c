/* compilefix: USA 003F5494 (EU 003F5474): one instruction, `b 003F7794` (003F77B4: one frame of an emitter). The converted file
 * had its own copy of the target, with the mistake that native/compilefix/func_003F77B4.c corrects (BOOT_LOG 250). */
#include "ghidra_types.h"

extern undefined4 func_003F77B4(undefined4 param_1,int *param_2,int param_3);

// USA 003F5494 <- EU 003F5474

undefined4 func_003F5494(undefined4 param_1,int *param_2,int param_3)

{
  return func_003F77B4(param_1,param_2,param_3);
}
