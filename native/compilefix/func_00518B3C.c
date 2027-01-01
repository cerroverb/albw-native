/* compilefix: USA 00518B3C (EU 00518B14), asks sead's task manager for a change of place within the stage: as 0014B00C, with
 * another kind of task (00688770). The answer of 0049F8F0 (0: it cannot be done now) is this function's: EU 518B7C bl ;
 * 518B80 add sp ; 518B84 pop leaves r0 alone. 0014AFE8 hands it on, and 004EF418 asks for it. The matched source is a `void`
 * that ends with the compiler's stack check, so the answer was never 0 (BOOT_LOG 250). */
#include "ghidra_types.h"

extern int func_0014A354(int param_1,int param_2);
extern int func_0049F7B8(void *self,void *cls,uint32_t param);
extern int func_0049F8F0(int param_1,int param_2);
extern undefined4 func_00688770(int *param_1);
extern int data_00712450;
extern byte ro_00694802[];

// USA 00518B3C <- EU 00518B14

int func_00518B3C(int param_1,undefined4 param_2,int param_3)

{
  int iVar1;
  int iVar2;
  _Alignas(8) unsigned char albw_frame[0x88];

  iVar1 = func_0014A354(data_00712450,(uint)ro_00694802[param_3]);
  albw_frame[0x80] = 2;
  *(undefined4 *)(albw_frame + 0x84) = (undefined4)(uintptr_t)func_00688770;
  func_0049F7B8(albw_frame,albw_frame + 0x80,0);
  *(int *)(albw_frame + 0x64) = iVar1;
  iVar2 = *(int *)(param_1 + 0x10);
  if (iVar2 != 0) {
    iVar2 = *(int *)(iVar2 + 0x10);
  }
  *(undefined4 *)(albw_frame + 0x6c) = param_2;
  *(int *)(albw_frame + 0x5c) = iVar2;
  return func_0049F8F0(param_1,(int)albw_frame);
}
