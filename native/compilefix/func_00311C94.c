/* compilefix: USA 00311C94 (EU 00311C70), the converted stage-2 text: which way a talk with Ravio goes on (NpcShopManRental, +0x58
 * of its table; 0036D558 hands the number on). Question 4: how many of his things Link has bought, as 0, 1, 2 (two to eight) or 3
 * (all nine) (EU 00311CE0 cmp r5, #1 ; 00311CEC cmp r0, #6 ; 00311CF0 movhi r0, #3 ; 00311D20 mov r0, #2). Question 3: one of
 * them (4, 10 or 6 of 0055696C) is not there, rented or bought, 0, 1 or 2 (EU 00311D8C r5 ; 00311D94 r4 ; 00311D84 r6, set by
 * 00311D04 mov r6, #2). The text had the type bool, so 2 and 3 became 1. (BOOT_LOG 249) */
#include "ghidra_types.h"

extern int func_00194BFC(int param_1);
extern int func_003125C8(int param_1,undefined4 param_2);
extern int func_0055696C(int param_1,int param_2);
extern int *DAT_00311db8;

// USA 00311C94 <- EU 00311C70 (Ghidra, non-matching)
// GLOBAL DAT_00311db8 int *

/* WARNING: Type propagation algorithm not settling */

int func_00311C94(int param_1,undefined4 param_2,int param_3,int param_4)

{
  int *piVar1;
  bool bVar2;
  int iVar3;
  uint uVar4;
  int iVar5;
  int iVar6;

  piVar1 = DAT_00311db8;
  iVar6 = 0;
  iVar5 = 0;
  if (param_3 == 4) {
    do {
      iVar3 = func_00194BFC(iVar5);
      if (iVar3 != 1) {
        uVar4 = func_0055696C(*piVar1,iVar3);
        iVar6 = iVar6 + (uint)(1 < uVar4);
      }
      iVar5 = iVar5 + 1;
    } while (iVar5 < 10);
    if (iVar6 != 0) {
      if (iVar6 == 1) {
        return 1;
      }
      if (iVar6 - 2U < 7) {
        return 2;
      }
      return 3;
    }
  }
  else {
    if (param_3 == 3) {
      iVar5 = *DAT_00311db8;
      if (param_4 == 0) {
        iVar5 = func_0055696C(iVar5,4);
      }
      else if (param_4 == 1) {
        iVar5 = func_0055696C(iVar5,10);
      }
      else {
        if (param_4 != 2) {
          return 2;
        }
        iVar5 = func_0055696C(iVar5,6);
      }
      if (iVar5 != 0) {
        if (iVar5 == 1) {
          return 1;
        }
        return 2;
      }
      return 0;
    }
    if (param_4 != 0) {
      bVar2 = func_003125C8(param_1,param_4);
      return bVar2;
    }
    if (*(char *)(param_1 + 0xa39) == '\0') {
      return 1;
    }
  }
  return 0;
}
