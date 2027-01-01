/* compilefix: USA 0040F54C (EU 0040F52C): asks the sound file that 0040F74C opened (003C8B84). When that fails, the function
 * at +0x48 (00410CBC) is called with the error and the word at +0x4C, the archive that owns the file: EU 40F598 ldrne r1,
 * [r4, #0x4C] ; 40F5A0 blxne r2. The text had lost the second argument (BOOT_LOG 250).
 * It had also lost its own second parameter, the priority that 003C8B84 sets: r1 goes through untouched (EU 40F52C..40F550,
 * 40F56C); 0056BBE4 passes -16, -8 or 8. (The port's files have no priorities: 003C9A1C does nothing.) */
#include "ghidra_types.h"

extern int func_0010AC24(undefined4 param_1,undefined4 param_2);
extern int func_003C8B84(int *param_1,int param_2);

// USA 0040F54C <- EU 0040F52C [EDITED REGION: check by hand] (Ghidra, non-matching)

int func_0040F54C(int param_1,int param_2)

{
  int *piVar1;
  int iVar2;
  int iVar3;

  iVar3 = *(int *)(param_1 + 0x34);
  piVar1 = (int *)(*(uint *)(*(int *)(param_1 + 0x34) + 4) & 0xfffffffe);
  if (*(char *)(iVar3 + 0x1c) == '\0') {
    iVar3 = func_003C8B84(piVar1,param_2);
    iVar2 = 1;
    if (iVar3 < 0) {
      func_0010AC24(iVar3,0x40f578);
    }
  }
  else {
    iVar2 = func_003C8B84(piVar1,param_2);
    *(int *)(iVar3 + 0x18) = iVar2;
    iVar2 = (iVar2 >> 0x1f) + 1;
    if (iVar2 == 0) {
      if (*(code **)(param_1 + 0x48) != (code *)0x0) {
        (**(code **)(param_1 + 0x48))(*(undefined4 *)(*(int *)(param_1 + 0x34) + 0x18),*(undefined4 *)(param_1 + 0x4c));
      }
    }
  }
  return iVar2;
}
