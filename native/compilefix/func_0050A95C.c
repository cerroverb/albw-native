/* compilefix: func_0050A95C, the converted stage-2 text (build/decomp/ghidra_fallback/ghidra_analyzed5_v4/005/func_0050A95C.c) with inlined two-sided approaches
 * restored (tools/approach_fix.py, BOOT_LOG 150).
 * The second one, with a flag, was still one-sided (BOOT_LOG 249): +0x45C towards 0.01 by 0.1 a frame while +0x467 is set,
 * then state 0 (EU 50AA24 vcmpe value, target ; 50AA2C bhs 50AA54 ; 50AA58 ble 50AA7C ; 50AA5C vsub ; 50AA60..50AA78). */
// MAPFIX-INTEGRATED v1
#include "ghidra_types.h"

extern int func_00168E9C(int *param_1,int param_2,int *param_3);
extern int func_00169A80(int *param_1,undefined4 param_2,undefined4 param_3,int *param_4);
extern int func_0066B580(undefined4 *param_1,undefined1 param_2);
extern float DAT_0050ab04;
extern int DAT_0050ab08;
extern float DAT_0050ab0c;
extern float DAT_0050ab10;
extern float DAT_0050ab14;

// USA 0050A95C <- EU 0050A934 (Ghidra, non-matching)
// MAPFIX: tools/ghidra_name_fixes.json applied (do not apply again)
// GLOBAL DAT_0050ab04 float
// GLOBAL DAT_0050ab08 int
// GLOBAL DAT_0050ab0c float
// GLOBAL DAT_0050ab10 float
// GLOBAL DAT_0050ab14 float

/* WARNING: Removing unreachable block (ram,0x0050a9c4) */
/* WARNING: Removing unreachable block (ram,0x0050a9c8) */
/* WARNING: Removing unreachable block (ram,0x0050a9dc) */
/* WARNING: Removing unreachable block (ram,0x0050aa58) */
/* WARNING: Removing unreachable block (ram,0x0050aa5c) */
/* WARNING: Removing unreachable block (ram,0x0050aa6c) */

#ifndef ALBW_APPROACH_DEFINED
#define ALBW_APPROACH_DEFINED
/* inlined two-sided approach (tools/approach_fix.py, BOOT_LOG 150): v -> t by s, no overshoot */
static float albw_approach(float v, float t, float s) {
    float n;
    if (v < t) { n = v + s; return (t <= n || v > n) ? t : n; }
    if (v > t) { n = v - s; if (n <= t) return t; return n <= v ? n : t; }
    return v;
}
#endif
/* the inlined two-sided approach with its flag (BOOT_LOG 249): *v -> t by s, no overshoot. 1: arrived. Equal (or a NaN):
 * arrived, nothing stored (EU `bhs`, then `movle; ble` on the same flags) */
static int albw_arrive(float *v, float t, float s) {
    float c = *v, n;
    if (c < t) { n = c + s; if (t <= n || c > n) { *v = t; return 1; } }
    else {
        if (!(c > t)) return 1;
        n = c - s;
        if (n <= t || n > c) { *v = t; return 1; }
    }
    *v = n;
    return 0;
}
undefined4 func_0050A95C(int param_1,undefined4 param_2,undefined4 param_3,int *param_4)

{
  float *pfVar1;
  int iVar2;
  float fVar3;
  float fVar4;
  
  func_00169A80(*(int **)(param_1 + 0x410),param_2,param_3,param_4);
  func_00168E9C(*(int **)(param_1 + 0x410),*(int *)(param_1 + 0x40c),(int *)0x0);
  fVar4 = DAT_0050ab0c;
  fVar3 = DAT_0050ab04;
  if (*(short *)(param_1 + 0x2c) == 1) {
    fVar3 = (*(float *)(DAT_0050ab08 + 4) / *(float *)(DAT_0050ab08 + -0x14)) * DAT_0050ab04;
  }
  pfVar1 = (float *)(param_1 + 0x458);
  *pfVar1 = albw_approach(*pfVar1, DAT_0050ab0c, fVar3);   /* two-sided approach restored (approach_fix) */
  if (*(char *)(param_1 + 0x467) == '\0') {
    iVar2 = *(int *)(*(int *)(param_1 + 0x410) + 0x14);
    if (*(char *)(iVar2 + 0x1c) == '\0') {
      if (*(float *)(iVar2 + 0x10) < fVar4) {
        if (fVar4 < *(float *)(iVar2 + 8)) {
          return 0;
        }
      }
      else if (*(float *)(iVar2 + 8) != *(float *)(iVar2 + 0x14)) {
        return 0;
      }
      if ((*(char *)(param_1 + 0x465) != '\0') && (*(char *)(param_1 + 0x466) == '\0')) {
        return func_0066B580((undefined4 *)(param_1 + 0x418),2);
      }
      goto LAB_0050aa7c;
    }
  }
  else {
    pfVar1 = (float *)(param_1 + 0x45c);
    if (albw_arrive(pfVar1,DAT_0050ab14,DAT_0050ab10)) {
LAB_0050aa7c:
      return func_0066B580((undefined4 *)(param_1 + 0x418),0);
    }
  }
  return 0;
}

