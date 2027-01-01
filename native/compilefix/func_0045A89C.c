/* compilefix: USA 0045A89C (EU 0045A874), on the screen with the save files: the enter function of one of its states (table at
 * EU 6A5B9C). Like 00459ECC it starts the text of the smaller state machine at +0x1A0 again when that is in state 2:
 * 0045A090(screen), EU 45A89C bleq with r0 still as this function got it. The matched source hands an unset variable on, 0 on
 * the PC: a write to address 0x14C, a crash (BOOT_LOG 250). */
#include "ghidra_types.h"

extern void func_0045A090(int param_1);
extern void func_0066D544(int param_1,int param_2);
extern void func_0012C790(int param_1);
extern int func_00459280(int param_1);
extern void func_002DFB38(int param_1);
extern int data_00713998[];
extern int data_007142B0;

// USA 0045A89C <- EU 0045A874

void func_0045A89C(int param_1)

{
  *(int *)(param_1 + 0x1fc) = data_00713998[1];
  if (*(char *)(param_1 + 0x1a4) == '\0') {
    func_0066D544(param_1 + 0x1a0,1);
  }
  else if (*(char *)(param_1 + 0x1a4) == '\x02') {
    func_0045A090(param_1);
  }
  func_0012C790(*(int *)(param_1 + 0x1d0));
  func_0012C790(*(int *)(param_1 + 0x1d4));
  func_00459280(param_1);
  *(undefined4 *)(param_1 + 0x210) = 0xffffffff;
  func_002DFB38(data_007142B0);
  return;
}
