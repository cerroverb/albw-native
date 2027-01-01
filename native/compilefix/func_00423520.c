/* compilefix: USA 00423520 (EU 00423500), one state of the item short cut ("@ASE_S_ITEM_SHORT_CUT_OFF" is its last sound):
 * after 30 frames it says to 0045F6B0 which of the two sides is chosen, from the distance d = [[0070B850]+0x14] - self[+0xF0].
 * The game: EU 423550 ldr r1, =12.0 ; 423560 cmp r1, r0 ; bgt 423590: both words are signed, d >= 12: side 1. Then EU 423594
 * cmn r0, #0x3EC00000 ; blo: d > -12: none (0), otherwise side 2.
 * In the text the pool word was `undefined4`, which has no sign, so C compared without one: every negative d was "12 or more".
 * Side 2 was never reached, and anything left of the middle chose side 1 (BOOT_LOG 250). */
#include "ghidra_types.h"

extern int func_002313DC(int param_1);
extern int func_00231524(int param_1);
extern int func_0045F6B0(int param_1,int param_2,undefined1 param_3);
extern int func_00522958(int param_1);
extern int func_00533078(undefined4 param_1,int *param_2,undefined4 param_3);
extern int func_0066BFFC(undefined4 *param_1,char param_2);
extern int *DAT_0042363c;
extern int *DAT_00423640;
extern undefined DAT_00423644;
extern int DAT_00423660;
extern char s__ASE_S_ITEM_SHORT_CUT_OFF_00423646[];
extern char s_cf_00423646[];
extern undefined4 _DAT_00423644;

// USA 00423520 <- EU 00423500 (Ghidra, non-matching)
// GLOBAL DAT_0042363c int *
// GLOBAL DAT_00423640 int *
// GLOBAL DAT_00423644 undefined
// GLOBAL DAT_00423660 int
// GLOBAL s_cf_00423646 string

/* WARNING: Globals starting with '_' overlap smaller symbols at the same address */

undefined4 func_00423520(int param_1)

{
  int *piVar1;
  int iVar2;
  float fVar3;
  _Alignas(8) unsigned char albw_frame[0x20];
  #define local_18 (*(int *)(albw_frame + 0x8))
  #define local_14 (*(char * *)(albw_frame + 0xc))
  piVar1 = DAT_0042363c;
  iVar2 = func_00522958(*DAT_0042363c);
  if (iVar2 == 0) {
    func_002313DC(param_1 + 200);
    func_002313DC(param_1 + 0xd4);
    func_0066BFFC((undefined4 *)(param_1 + 0x38),'\x03');
    local_14 = s__ASE_S_ITEM_SHORT_CUT_OFF_00423646 + 2;
    local_18 = DAT_00423660;
    func_00533078(param_1,&local_18,0);
  }
  else if (*(short *)(param_1 + 0xf4) < 0x1e) {
    *(short *)(param_1 + 0xf4) = *(short *)(param_1 + 0xf4) + 1;
  }
  else {
    iVar2 = *(int *)(*DAT_00423640 + 0xe8);
    if (iVar2 != 0) {
      fVar3 = *(float *)(*piVar1 + 0x14) - *(float *)(param_1 + 0xf0);
      if ((int)_DAT_00423644 <= (int)ALBW_AS_U32(fVar3)) {
        func_0045F6B0(iVar2,1,0);
        func_00231524(param_1 + 200);
        return func_002313DC(param_1 + 0xd4);
      }
      if ((uint)ALBW_AS_U32(fVar3) < 0xc1400000) {
        func_0045F6B0(iVar2,0,0);
        func_002313DC(param_1 + 200);
        return func_002313DC(param_1 + 0xd4);
      }
      func_002313DC(param_1 + 200);
      func_00231524(param_1 + 0xd4);
      return func_0045F6B0(iVar2,2,0);
    }
  }
  return 0;
}
