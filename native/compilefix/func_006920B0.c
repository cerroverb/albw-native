/* compilefix: USA 006920B0 (EU 00692088): the ARM runtime's float to unsigned 64-bit number (f2ulz), high word in r1.
 * The game shifts by registers (EU 6920A0 lsr r1, r3, r2 ; 6920A8 lsrhs ; 6920B0 lsllo): on ARM 32 and more places give 0. The
 * text did the same with C's >> and <<, where the PC takes the count modulo 32: every number from 1 to 2^32 got a high word that
 * is not 0, and one between 0 and 1 was not 0 (BOOT_LOG 250). Nothing calls it today: its only user, 0041B66C, is
 * native/compilefix/func_0041B66C.c and has its own. */
#include "ghidra_types.h"

extern int func_00114D80(uint param_1,uint param_2,uint param_3);

// USA 006920B0 <- EU 00692088 (Ghidra, non-matching)

/* WARNING: Control flow encountered bad instruction data */

/* the ARM's shifts by a register: 0 from 32 places on */
static uint albw_lsr(uint x, uint n) { n &= 0xff; return n < 0x20 ? x >> n : 0; }
static uint albw_lsl(uint x, uint n) { n &= 0xff; return n < 0x20 ? x << n : 0; }

undefined8 func_006920B0(int param_1,uint param_2)

{
  int iVar1;
  uint uVar2;
  uint uVar3;
  uint uVar4;
  bool bVar5;

  uVar3 = param_1 >> 0x17;
  uVar4 = param_1 << 8;
  if (uVar3 != 0) {
    uVar4 = uVar4 | 0x80000000;
  }
  if ((int)uVar3 < 0) {
    if ((uint)(param_1 << 1) < 0x7f000000) {
      return 0;
    }
  }
  else {
    bVar5 = uVar3 < 0xbf;
    iVar1 = -uVar3;
    uVar3 = iVar1 + 0xbe;
    if (bVar5) {
      if (uVar3 < 0x20) {
        uVar2 = albw_lsl(uVar4,0x20 - uVar3);
      }
      else {
        uVar2 = albw_lsr(uVar4,iVar1 + 0x9eU);
      }
      return CONCAT44(albw_lsr(uVar4,uVar3),uVar2);
    }
  }
  func_00114D80(param_1,param_2,uVar3);
                    /* WARNING: Bad instruction - Truncating control flow here */
  halt_baddata();
}
