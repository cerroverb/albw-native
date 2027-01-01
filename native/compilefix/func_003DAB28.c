/* compilefix: USA 003DAB28 (EU 003DAB08), word filter: opens the archive 000400DB00010302 (the lists of bad words). Before
 * that it asks 003C7EC0 how much memory that needs, files * 32 + directories * 24, and gives up above 0x800. The game asks
 * for one file and one directory: EU 3DAB1C..3DAB38: r0 = 0, r2 and r3 the archive, on the stack 0, 1, 1 (r1 is not set and
 * not read). The text asked without arguments, so the answer was made from what lay on the stack (BOOT_LOG 250). */
#include "ghidra_types.h"

extern int func_003C7AEC(int param_1,undefined4 param_2,undefined4 param_3,uint param_4,undefined4 param_5,
                         int param_6,int param_7,int param_8,uint param_9,int param_10);
extern int func_003C7EC0(uint param_1,uint param_2,uint param_3,uint param_4,uint param_5,uint param_6,uint param_7);
extern undefined4 DAT_003dab94;
extern uint DAT_003dab98;
extern uint DAT_003dab9c;
extern int DAT_003daba0;

// USA 003DAB28 <- EU 003DAB08 (Ghidra, non-matching)
// GLOBAL DAT_003dab94 undefined4
// GLOBAL DAT_003dab98 uint
// GLOBAL DAT_003dab9c uint
// GLOBAL DAT_003daba0 int

uint func_003DAB28(int param_1)

{
  undefined4 uVar1;
  uint uVar2;
  int iVar3;
  uint uVar4;

  uVar2 = DAT_003dab98;
  uVar1 = DAT_003dab94;
  iVar3 = func_003C7EC0(0,0,uVar1,uVar2,0,1,1);
  uVar4 = DAT_003dab9c;
  if ((iVar3 < 0x801) &&
     (uVar4 = func_003C7AEC(DAT_003daba0,0,uVar1,uVar2,0,1,1,*(int *)(param_1 + 0x28),0x800,0),
     (uVar4 & 0x80000000) == 0)) {
    *(undefined1 *)(param_1 + 0x19) = 1;
    uVar4 = 0;
  }
  return uVar4;
}
