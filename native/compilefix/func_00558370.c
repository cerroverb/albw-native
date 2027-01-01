/* compilefix: USA 00558370 (EU 00558348), the converted stage-2 text.
 * How far from the middle of the picture Link may be before the camera leaves the region that it is held in: sideways 0.93 (s0), up and
 * down 1.0, or 0.6 for the cameras of kind 4, 5, 6 and 8 in scenes of kind 7 and 0x25 (s1: EU 558350 vldr s1 = [5583BC]; 5583A4..5583A8
 * vldrne s1 = [5583CC]). The text had lost the second number, and its caller 002E12C0 went on with 0 (BOOT_LOG 250). */
#include "ghidra_types.h"

extern int *DAT_005583b8;
extern undefined4 DAT_005583bc;
extern undefined4 DAT_005583c0;
extern undefined4 DAT_005583c4;
extern float DAT_005583c8;

float *albw_s012_get(void);   /* s0..s2 of a result (native/runtime/vec3ret.c) */

// USA 00558370 <- EU 00558348 (Ghidra, non-matching)
// GLOBAL DAT_005583b8 int *
// GLOBAL DAT_005583bc undefined4
// GLOBAL DAT_005583c0 undefined4
// GLOBAL DAT_005583c4 undefined4
// GLOBAL DAT_005583c8 float
// GLOBAL UNK_005583cc undefined4

float func_00558370(int param_1,undefined4 *param_2)

{
  char cVar1;
  undefined4 uVar2;
  
  float *s012 = albw_s012_get();

  s012[0] = DAT_005583c8;
  s012[1] = ALBW_AS_F32(DAT_005583bc);
  cVar1 = *(char *)(param_1 + 0x10);
  uVar2 = DAT_005583c0;
  if ((cVar1 == '\x04' || cVar1 == '\x05') || (cVar1 == '\x06' || cVar1 == '\b')) {
    if (*(char *)(*DAT_005583b8 + 0x18) == '\a' || *(char *)(*DAT_005583b8 + 0x18) == '%') {
      s012[1] = 0.6f;   /* [5583CC] */
    }
    if (param_2 == (undefined4 *)0x0) {
      return DAT_005583c8;
    }
  }
  else {
    if (param_2 == (undefined4 *)0x0) {
      return DAT_005583c8;
    }
    if (*(char *)(*DAT_005583b8 + 0x18) == '\a' || *(char *)(*DAT_005583b8 + 0x18) == '%') {
      uVar2 = DAT_005583c4;
    }
  }
  *param_2 = uVar2;
  return DAT_005583c8;
}

