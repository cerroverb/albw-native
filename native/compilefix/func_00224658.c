/* compilefix: USA 00224658 (EU 00224658), EnemyTogegoma: while +0x46C is set it gives the camera its place (+0x3D0) with
 * weight 1, then comes the base class's step.
 * The matched C++ declares the weight as a whole number (EU 00224674 mov r2, #1 ; 00224684 bl 001E8440). The linked 001E8440 takes
 * a float that carries the bits: the same stack word on i386, but another register on ARM (r2 and s0) and x86-64, where the
 * weight was whatever that register held (BOOT_LOG 249). 0020CE20 and 00229FE0 had the same. */
#include "ghidra_types.h"

extern int func_0014E138(int param_1,int param_2);
extern int func_001E8440(int param_1,float *param_2,float param_3);
extern uint32_t data_00708998[];

void func_00224658(int param_1,int param_2)

{
  if (*(char *)(param_1 + 0x46c) != '\0') {
    func_001E8440(*(int *)(data_00708998[0] + 0x18),(float *)(param_1 + 0x3d0),ALBW_AS_F32(1));
  }
  func_0014E138(param_1,param_2);
}
