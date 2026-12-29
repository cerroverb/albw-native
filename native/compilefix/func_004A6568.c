/* compilefix: USA 004A6568 (EU 004A6540), the converted stage-2 text: the places on an actor for its sounds and effects.
 * Each one names a bone; the actor finds it by that name, (this, name), the virtual +8 (00540AF8, 00564A78): EU 004A65AC movs
 * r1, r0 ; 004A65CC blx r2. The text had left the name out, and on i386 the number of the place (0, 1, 2 ..) was used as the
 * address of a text. (BOOT_LOG 245) */
#include "ghidra_types.h"

extern int func_0010CEE0(undefined4 param_1,int *param_2,undefined4 param_3);
extern int func_004A6B60(int *param_1,int param_2);
extern int func_004A6B8C(int *param_1);

// USA 004A6568 <- EU 004A6540 (Ghidra, non-matching)

void func_004A6568(int param_1,int *param_2)

{
  int iVar1;
  undefined4 uVar2;
  char *pcVar3;
  int iVar4;
  int iVar5;

  iVar1 = func_004A6B8C(*(int **)(*(int *)(param_1 + 0xc) + 0xc));
  if (0 < iVar1) {
    uVar2 = func_0010CEE0(iVar1 * 8,param_2,4);
    iVar4 = 0;
    *(undefined4 *)(param_1 + 0x2c) = uVar2;
    *(int *)(param_1 + 0x30) = iVar1;
    iVar1 = 0;
    if (0 < *(int *)(**(int **)(*(int *)(param_1 + 0xc) + 0xc) + 0x14)) {
      do {
        pcVar3 = func_004A6B60(*(int **)(*(int *)(param_1 + 0xc) + 0xc),iVar1);
        iVar5 = iVar4;
        if (pcVar3 != (char *)0x0) {
          *(int *)(*(int *)(param_1 + 0x2c) + iVar4 * 8) = iVar1;
          uVar2 = (**(code **)(**(int **)(param_1 + 0x10) + 8))(*(int **)(param_1 + 0x10),pcVar3);
          iVar5 = iVar4 + 1;
          *(undefined4 *)(*(int *)(param_1 + 0x2c) + iVar4 * 8 + 4) = uVar2;
        }
        iVar1 = iVar1 + 1;
        iVar4 = iVar5;
      } while (iVar1 < *(int *)(**(int **)(*(int *)(param_1 + 0xc) + 0xc) + 0x14));
    }
  }
  uVar2 = func_0010CEE0(*(undefined4 *)(**(int **)(*(int *)(param_1 + 0xc) + 0xc) + 0x18),param_2,4)
  ;
  *(undefined4 *)(param_1 + 0x34) = uVar2;
  iVar1 = 0;
  if (0 < *(int *)(**(int **)(*(int *)(param_1 + 0xc) + 0xc) + 0x18)) {
    do {
      *(undefined1 *)(*(int *)(param_1 + 0x34) + iVar1) = 0;
      iVar1 = iVar1 + 1;
    } while (iVar1 < *(int *)(**(int **)(*(int *)(param_1 + 0xc) + 0xc) + 0x18));
  }
  return;
}
