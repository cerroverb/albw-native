/* compilefix: USA 00215694 (EU 00215694): EnemyHockBock goes back to the state it had before (the byte +5 of the state
 * machine at +0x8BC). The number has a sign (EU 21569C ldrsb), -1 is "none"; the text handed it on as an unsigned byte, 0xFF
 * (BOOT_LOG 250). The text is the converted one but for that. */
#include "ghidra_types.h"

extern int func_0065D9FC(undefined4 *param_1,int param_2);
extern int DAT_002156b0;

// USA 00215694 <- EU 00215694 (Ghidra, non-matching)
// GLOBAL DAT_002156b0 int

undefined4 func_00215694(int param_1)

{
  return func_0065D9FC((undefined4 *)(param_1 + 0x8bc),(int)*(char *)(DAT_002156b0 + param_1));
}
