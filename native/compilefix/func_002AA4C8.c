/* compilefix: USA 002AA4C8 (EU 002AA4A4), EnemyJellyGiibo on the move: turns to Link when he is on its level, and its height
 * (+0x3D4) moves towards the one it was placed at (+0xC) by 0.02 a frame.
 * The game does it from both sides: EU 2AA53C vcmpe value, target ; 2AA544 bhs 2AA568 ; 2AA56C ble ; 2AA570 vsub ;
 * 2AA574..2AA594. In the text a height above that one was set to it at once (BOOT_LOG 249).
 * The text is the converted one but for that; it had lost the half "value above its target", which Ghidra took for
 * unreachable (the branch after `bhs` tests the same flags again). */
#include "ghidra_types.h"

extern int func_00115C70(float *param_1,float *param_2,float *param_3);
extern int func_0014FAFC(int param_1,uint param_2,float fparam_0);
extern int func_0051D27C(int *param_1,int param_2,int param_3);
extern int func_00520FC0(void);
extern int func_006623B0(undefined4 *param_1,undefined1 param_2);
extern int func_0068C690(float *param_1);
extern float DAT_002aa5bc;
extern int *DAT_002aa5c0;
extern float DAT_002aa5c4;
extern float DAT_002aa5c8;

// USA 002AA4C8 <- EU 002AA4A4 (Ghidra, non-matching)
// GLOBAL DAT_002aa5bc float
// GLOBAL DAT_002aa5c0 int *
// GLOBAL DAT_002aa5c4 float
// GLOBAL DAT_002aa5c8 float

/* WARNING: Removing unreachable block (ram,0x002aa56c) */
/* WARNING: Removing unreachable block (ram,0x002aa570) */
/* WARNING: Removing unreachable block (ram,0x002aa580) */

#ifndef ALBW_APPROACH_DEFINED
#define ALBW_APPROACH_DEFINED
/* inlined two-sided approach (BOOT_LOG 150, 249): v -> t by s, no overshoot; nothing happens when either is a NaN */
static float albw_approach(float v, float t, float s) {
    float n;
    if (v < t) { n = v + s; return (t <= n || v > n) ? t : n; }
    if (v > t) { n = v - s; return (n <= t || n > v) ? t : n; }
    return v;
}
#endif
void func_002AA4C8(int param_1)

{
  int *piVar1;
  float *pfVar2;
  int iVar3;
  float fVar4;
  _Alignas(8) unsigned char albw_frame[0x30];
  #define local_28 (*(float *)(albw_frame + 0x8))
  #define uStack_24 (*(undefined4 *)(albw_frame + 0xc))
  #define uStack_20 (*(undefined4 *)(albw_frame + 0x10))
  #define local_1c (*(float *)(albw_frame + 0x14))
  #define uStack_18 (*(undefined4 *)(albw_frame + 0x18))
  #define uStack_14 (*(undefined4 *)(albw_frame + 0x1c))
  pfVar2 = (float *)func_00520FC0();
  fVar4 = pfVar2[1] - *(float *)(param_1 + 0x3d4);
  if (fVar4 <= DAT_002aa5bc) {
    fVar4 = -fVar4;
  }
  if ((int)ALBW_AS_U32(fVar4) < 0x3f000000) {
    func_00115C70(&local_1c,pfVar2,(float *)(param_1 + 0x3d0));
    local_28 = local_1c;
    uStack_24 = uStack_18;
    uStack_20 = uStack_14;
    iVar3 = func_0068C690(&local_28);
    piVar1 = DAT_002aa5c0;
    *(int *)(param_1 + 0x8f0) = iVar3;
    func_0051D27C((int *)(param_1 + 0x8f4),iVar3,*piVar1);
    func_0014FAFC(param_1,*(uint *)(param_1 + 0x8f4),DAT_002aa5c4);
  }
  *(float *)(param_1 + 0x3d4) =
       albw_approach(*(float *)(param_1 + 0x3d4),*(float *)(param_1 + 0xc),DAT_002aa5c8);
  if (*(int *)(param_1 + 0x8f8) < *(int *)(param_1 + 0x8bc)) {
    func_006623B0((undefined4 *)(param_1 + 0x8bc),0);
  }
  return;
}
