/* compilefix: USA 001E78AC (EU 001E78AC), the converted stage-2 text: the step Link is made to take at his first weather vane, and
 * the way he faces (AreaFirstSave; called by 001E7A2C). The way from Link to this area's place, level and of length 1, gives the
 * angle at +0xAD8; added to Link's position it is the goal at +0xACC. For the angle the game negates a negative x or z in a
 * register (EU 001E7948 vneg.f32 s1, s1 ; 001E798C vneg.f32 s2, s2) and the vector itself stays as it is until it is added
 * (EU 001E7A00 mov r2, sp ; 001E7A0C bl 0x115c54). The text wrote the negated value back into the vector, so whenever exactly
 * one of the two was negative the goal was on the wrong side of Link in that axis. (BOOT_LOG 249) */
#include "ghidra_types.h"

extern int func_00115C54(float *param_1,float *param_2,float *param_3);
extern int func_00115C70(float *param_1,float *param_2,float *param_3);
extern float func_00115DC8(float *param_1);
extern int func_004905E0(float fparam_0);
extern int *DAT_001e7a24;
extern float DAT_001e7a28;

// USA 001E78AC <- EU 001E78AC (Ghidra, non-matching)
// GLOBAL DAT_001e7a24 int *
// GLOBAL DAT_001e7a28 float

void func_001E78AC(int param_1)

{
  int *piVar1;
  int iVar2;
  float fVar3;
  float fVar4;
  _Alignas(8) unsigned char albw_frame[0x30];
  #define local_28 (*(float *)(albw_frame + 0x8))
  #define local_24 (*(float *)(albw_frame + 0xc))
  #define local_20 (*(float *)(albw_frame + 0x10))
  piVar1 = DAT_001e7a24;
  func_00115C70(&local_28,(float *)(param_1 + 0x3d0),*(float **)(*DAT_001e7a24 + 0x1c));
  local_24 = DAT_001e7a28;
  fVar3 = DAT_001e7a28;
  func_00115DC8(&local_28);
  if (local_20 == fVar3 && local_28 == fVar3) {
    iVar2 = 0;
  }
  else if (!(fVar3 <= local_20)) {   /* blt, here and below: also taken for a not-a-number */
    if (!(fVar3 <= local_28)) {
      if (!(local_20 <= local_28)) {
        iVar2 = func_004905E0(local_20 / local_28);
        iVar2 = -0x40000000 - iVar2;
      }
      else {
        iVar2 = func_004905E0(local_28 / local_20);
        iVar2 = iVar2 + -0x80000000;
      }
    }
    else {
      fVar4 = -local_20;
      if (!(local_28 <= fVar4)) {
        iVar2 = func_004905E0(fVar4 / local_28);
        iVar2 = iVar2 + 0x40000000;
      }
      else {
        iVar2 = func_004905E0(local_28 / fVar4);
        iVar2 = -0x80000000 - iVar2;
      }
    }
  }
  else if (!(fVar3 <= local_28)) {
    fVar4 = -local_28;
    if (!(fVar4 <= local_20)) {
      iVar2 = func_004905E0(local_20 / fVar4);
      iVar2 = iVar2 + -0x40000000;
    }
    else {
      iVar2 = func_004905E0(fVar4 / local_20);
      iVar2 = -iVar2;
    }
  }
  else if (!(local_28 <= local_20)) {
    iVar2 = func_004905E0(local_20 / local_28);
    iVar2 = 0x40000000 - iVar2;
  }
  else {
    iVar2 = func_004905E0(local_28 / local_20);
  }
  *(int *)(param_1 + 0xad8) = iVar2;
  func_00115C54((float *)(param_1 + 0xacc),*(float **)(*piVar1 + 0x1c),&local_28);
  *(undefined4 *)(param_1 + 0xad0) = *(undefined4 *)(param_1 + 0x3d4);
  return;
}
