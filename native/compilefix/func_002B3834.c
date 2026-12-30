/* compilefix: USA 002B3834 (EU 002B3810), the converted stage-2 text: a salamander (EnemySalamander) that is told a place turns
 * its angle (+0x95C) by half a circle if it faces that place. The place is the second parameter, a vector by value: in s0, s1, s2
 * (EU 002B381C vpush {d0, d1} ; 002B3828 add r1, sp, #0x34). The text had no such parameter and took (0, 0, 0) from a local
 * that nothing sets. The caller 002B49A0 passes a struct of three floats, which x86-64 hands over in two registers, so the
 * parameter is that struct and not three floats (the same thing on ARM and i386). (BOOT_LOG 249) */
#include "ghidra_types.h"

extern int func_00115C70(float *param_1,float *param_2,float *param_3);
extern int func_004D80A4(float *param_1,uint param_2,float fparam_0);
extern float DAT_002b3898;
extern float DAT_002b389c;

// USA 002B3834 <- EU 002B3810 (Ghidra, non-matching)
// GLOBAL DAT_002b3898 float
// GLOBAL DAT_002b389c float

typedef struct { float v[3]; } Place;   /* {x, y, z}, as 002B49A0 passes it */

void func_002B3834(int param_1,Place param_2)

{
  float fVar1;
  _Alignas(8) unsigned char albw_frame[0x50];
  #define local_50 (*(float *)(albw_frame + 0x0))
  #define uStack_4c (*(undefined8 *)(albw_frame + 0x4))
  #define local_3c (*(float *)(albw_frame + 0x14))
  #define local_38 (*(float *)(albw_frame + 0x18))
  #define local_34 (*(float *)(albw_frame + 0x1c))
  func_00115C70(&local_50,param_2.v,(float *)(param_1 + 0x3d0));
  local_3c = DAT_002b3898;
  local_38 = DAT_002b3898;
  local_34 = DAT_002b389c;
  fVar1 = DAT_002b3898;
  func_004D80A4(&local_3c,*(uint *)(param_1 + 0x95c),DAT_002b389c);
  if (fVar1 < local_50 * local_3c + ALBW_AS_F32(uStack_4c) * fVar1 +
              ALBW_AS_F32(((ulonglong)uStack_4c >> 0x20)) * local_34) {
    *(int *)(param_1 + 0x95c) = *(int *)(param_1 + 0x95c) + -0x80000000;
  }
  return;
}
