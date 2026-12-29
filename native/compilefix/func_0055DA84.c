/* compilefix: USA 0055DA84 (EU 0055DA5C), the converted stage-2 text: a queued command that starts an animation of one of four objects.
 * CLASS dropped arguments of an indirect call (BOOT_LOG 129, 228, 243; tools/indirect_args_scan.py lists the place):
 * the start, vtable +4, takes (object, animation, frames of the transition): EU 0055DA6C ldr r1, [r0, #16] ; 0055DA70 ldr r2, [r0, #20] ;
 * 0055DAC4 blx r3. The text passed the object alone. */
#include "ghidra_types.h"

extern int func_001FE944(int param_1,undefined4 param_2,int param_3);

// USA 0055DA84 <- EU 0055DA5C (Ghidra, non-matching)

void func_0055DA84(int param_1,int param_2)

{
  undefined4 *puVar1;
  int *piVar2;
  undefined8 uVar3;

  uVar3 = *(undefined8 *)(param_1 + 0x18);
  puVar1 = (undefined4 *)(param_2 + 0x18a4);
  if (*(uint *)(param_1 + 0xc) < 4) {
    puVar1 = puVar1 + *(uint *)(param_1 + 0xc);
  }
  piVar2 = (int *)*puVar1;
  if (piVar2 != (int *)0x0) {
    if ((*(uint *)(param_1 + 0x10) & 0x40000) == 0) {
      (**(code **)(*piVar2 + 4))(piVar2,*(undefined4 *)(param_1 + 0x10),*(undefined4 *)(param_1 + 0x14));
      piVar2[6] = (int)uVar3;
      piVar2[7] = (int)((ulonglong)uVar3 >> 0x20);
      return;
    }
    func_001FE944((int)piVar2,*(uint *)(param_1 + 0x10) & 0xffff,*(int *)(param_1 + 0x14));
    piVar2[8] = (int)uVar3;
  }
  return;
}
