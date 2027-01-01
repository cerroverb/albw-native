/* compilefix: USA 00298DA0 (EU 00298D7C), an actor's function +0x34 (is it ready?): the matched source calls it `void`, but
 * the game gives back 0 or 1 in r0 (EU 00298DB8..00298DCC), and the caller of all actors, 0014DDEC, reads that (EU 0014DE04,
 * 0014DE1C). It worked because %eax happened not to be 0 (BOOT_LOG 250). From the converted text of the same code (00298CD8). */
#include "ghidra_types.h"

extern int func_00588BF0(int param_1,int param_2);
extern int func_00589030(int param_1,int param_2);
extern int *DAT_00298dd0;

// GLOBAL DAT_00298dd0 int *

int func_00298DA0(int param_1)

{
  int iVar2;

  if (*(char *)(param_1 + 0x34b) == '\0') {
    iVar2 = func_00589030(*DAT_00298dd0,*(int *)(param_1 + 0x2cc));
    *(char *)(param_1 + 0x34b) = (char)iVar2;
    if (iVar2 == 0 && func_00588BF0(param_1,0) == 0) {
      return 0;
    }
  }
  *(undefined1 *)(param_1 + 0x34a) = 1;
  *(undefined1 *)(param_1 + 0x354) = 1;
  return 1;
}
