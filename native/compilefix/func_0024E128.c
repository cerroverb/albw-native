/* compilefix: USA 0024E128 (EU 0024E128), the converted stage-2 text: "is this actor updated in this frame?" of the volcano on
 * Death Mountain (ObjMeganeLava, the word at +0x18 of its table). It ends with a jump to 004ECEB0 (EU 0024E1D8 b 0x4ece88), the
 * answer most actors give: 1 when no event is running (EU 004ECEA0 moveq r0, #1), else what the running event says (00584B1C).
 * The text had taken 004ECEB0 in and answered 0 when no event is running, so the volcano was updated in events only and no
 * rocks fell. (BOOT_LOG 249) */
#include "ghidra_types.h"

extern int func_004CF478(int param_1,int param_2);
extern float func_0051D588(int param_1,float *param_2);
extern int func_00520FC0(void);
extern int func_005841D8(int param_1,undefined4 param_2);
extern int func_004ECEB0(int param_1);
extern int iRam0024e1e4;
extern int *piRam0024e1ec;
extern undefined4 *puRam0024e1e8;
extern int *DAT_0024e1dc;
extern int DAT_0024e1e0;

// USA 0024E128 <- EU 0024E128 (Ghidra, non-matching)
// GLOBAL DAT_0024e1dc int *
// GLOBAL DAT_0024e1e0 int
// GLOBAL UNK_0024e1e4 int
// GLOBAL UNK_0024e1e8 undefined4 *
// GLOBAL UNK_0024e1ec int *

undefined4 func_0024E128(int param_1)

{
  int *piVar1;
  int iVar2;
  float fVar4;

  fVar4 = func_0051D588(*(int *)(*DAT_0024e1dc + 0x18),(float *)(param_1 + 0x3d0));
  func_004CF478(*(int *)(param_1 + 0x40c),(uint)((int)ALBW_AS_U32(fVar4) <= DAT_0024e1e0));
  iVar2 = func_00520FC0();
  *(bool *)(param_1 + 0x709) =
       iRam0024e1e4 <= (int)ALBW_AS_U32((*(float *)(param_1 + 0x3d4) - *(float *)(iVar2 + 4)));
  piVar1 = piRam0024e1ec;
  if (*(char *)(param_1 + 0x70a) == '\0') {
    iVar2 = func_005841D8(*piRam0024e1ec,*puRam0024e1e8);
    *(int *)(*(int *)(*piVar1 + 0x3dbe8) + 4) = iVar2 + 1;
    *(undefined1 *)(param_1 + 0x70a) = 1;
  }
  return func_004ECEB0(param_1);
}
