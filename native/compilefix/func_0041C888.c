/* compilefix: USA 0041C888 (EU 0041C868), the sound driver's command "this memory is going away" (0040FAC4, EU 4100EC): tells
 * everyone in the list of 0041C81C (players, tracks and voices that read sound data) the range, function +8 of each, so that
 * they stop reading it. The game's compiler put the list, a variable inside 0041C81C (007A87D8, with its guard 00725798), into
 * this function as well; the converted text therefore names the game's address. But 0041C81C ships from a matched source, whose
 * list is a variable of its own: everybody entered himself there (0041C870, 0041C880, 0041BF88 ...), and this function went
 * through another list that was always empty. Nobody was told, and what still played went on reading memory that had been given
 * to something else. The list is asked for now; that way it also is the one in save states of older versions (BOOT_LOG 250).
 * (The links are 4 bytes, as the game has them. The development build for x86-64, tools/link64.sh, compiles the matched source
 * with 8-byte pointers, like every one that has no Ghidra version: decomp/README.md, "64-bit layout".) */
#include "ghidra_types.h"

extern int func_0041C81C(void);

// USA 0041C888 <- EU 0041C868

void func_0041C888(undefined4 param_1,int param_2,int param_3)

{
  int *piVar1;
  int *piVar2;
  int *piVar3;

  piVar1 = (int *)func_0041C81C() + 1;                /* the list's end: its first and last link */
  piVar2 = (int *)*piVar1;
  while (piVar2 != piVar1) {
    piVar3 = (int *)*piVar2;
    (**(code **)(piVar2[-1] + 8))(piVar2 + -1,param_2,param_2 + param_3);
    piVar2 = piVar3;
  }
  return;
}
