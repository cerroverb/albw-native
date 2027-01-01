/* compilefix: USA 00459ECC (EU 00459EA4), on the screen with the save files: the enter function of one of its states (table at
 * EU 6A5CEC). If the smaller state machine at +0x1A0 is in state 2 it starts that one's text again with 0045A090(screen): EU
 * 459ECC bleq with r0 still as this function got it. The matched source hands an unset variable on (it only had to give the
 * same machine code), and the PC's compiler makes 0 of it: 0045A090 then writes to address 0x14C, a crash (BOOT_LOG 250).
 * 0045A89C has the same. */
#include "ghidra_types.h"

extern void func_0045A090(int param_1);
extern void func_0066D544(int param_1,int param_2);
extern int func_0066E58C(int param_1,int param_2);
extern int func_00459280(int param_1);
extern void func_002DFB38(int param_1);
extern int data_007139B8[];
extern int data_007142B0;

// USA 00459ECC <- EU 00459EA4

void func_00459ECC(int param_1)

{
  int *piVar1;

  *(int *)(param_1 + 0x1fc) = data_007139B8[1];
  if (*(char *)(param_1 + 0x1a4) == '\0') {
    func_0066D544(param_1 + 0x1a0,1);
  }
  else if (*(char *)(param_1 + 0x1a4) == '\x02') {
    func_0045A090(param_1);
  }
  piVar1 = (int *)(param_1 + 0x1e4);
  if (*(uint *)(param_1 + 0x230) < 3) {
    piVar1 = piVar1 + *(uint *)(param_1 + 0x230);
  }
  func_0066E58C(*piVar1 + 200,0xe);
  func_00459280(param_1);
  *(undefined4 *)(param_1 + 0x210) = 0xffffffff;
  func_002DFB38(data_007142B0);
  return;
}
