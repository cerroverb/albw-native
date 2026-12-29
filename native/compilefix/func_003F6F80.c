/* compilefix: USA 003F6F80 (EU 003F6F60), the converted stage-2 text: gives back the vertex memory of a kind of particle.
 * The allocator's virtual +0xC takes (allocator, block): EU 003F6F68 ldr r1, [r0, #4] ; 003F6F94 bx r3. The text had left the
 * block out. (BOOT_LOG 245) */
#include "ghidra_types.h"


// USA 003F6F80 <- EU 003F6F60 (Ghidra, non-matching)

undefined4 func_003F6F80(int param_1,int *param_2)

{
  int in_r3;
  bool bVar1;

  bVar1 = *(int *)(param_1 + 4) != 0;
  if (bVar1) {
    in_r3 = *(int *)(param_1 + 8);
  }
  if ((bVar1 && in_r3 != 0) && (*(char *)(param_1 + 0xc) == '\0')) {
                    /* WARNING: Could not recover jumptable at 0x003f6f94. Too many branches */
                    /* WARNING: Treating indirect jump as call */
    return (**(code **)(*param_2 + 0xc))(param_2,*(undefined4 *)(param_1 + 4));
  }
  return 0;
}
