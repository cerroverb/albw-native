/* compilefix: USA 0014B00C (EU 0014B00C), asks sead's task manager for a change of place: makes the request (0049F7B8) with the
 * kind of fade of param_3 and hands it to 0049F8F0, whose answer (0: it cannot be done now) is this function's: EU 14B074 bl ;
 * 14B078 add sp ; 14B07C pop leaves r0 alone. 004EF418 asks for it (EU 4EF5A0 cmp r0, #0): on 0 it says so to its caller and
 * keeps nothing. The matched source is a `void` that ends with the compiler's stack check, so the answer was never 0: a
 * request that was turned down counted as made (BOOT_LOG 250). */
#include "ghidra_types.h"

extern int func_0014A354(int param_1,int param_2);
extern int func_0049F7B8(void *self,void *cls,uint32_t param);
extern int func_0049F8F0(int param_1,int param_2);
extern void func_006881E4(void);
extern int data_00712450;
extern byte ro_00694802[];

// USA 0014B00C <- EU 0014B00C

int func_0014B00C(int param_1,undefined4 param_2,int param_3,undefined4 param_4)

{
  int iVar1;
  int iVar2;
  _Alignas(8) unsigned char albw_frame[0x88];

  iVar1 = func_0014A354(data_00712450,(uint)ro_00694802[param_3]);
  albw_frame[0x80] = 2;
  *(undefined4 *)(albw_frame + 0x84) = (undefined4)(uintptr_t)func_006881E4;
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
