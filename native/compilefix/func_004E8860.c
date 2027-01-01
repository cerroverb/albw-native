/* compilefix: func_004E8860 (ObjHeart, the small heart that lies about: Link takes it, its function +0x4C), the converted stage-2 text: it gives back
 * whether he could, 1 or 0 (EU 4E8858 cmp r0, #0 ; beq to the end ; 4E8894 mov r0, #1, which the strb behind it uses as well); printed as
 * `void`. The caller of all such things, 0037C82C, goes by it (EU 37CA00): %eax held the number of the stack guard, always a yes, so the
 * heart counted as taken when he could not (001DD484: no life left, or +0x6C1). BOOT_LOG 253. */
#include "ghidra_types.h"

extern int func_001DD484(int param_1,int param_2,undefined4 param_3);
extern int func_004EA104(int param_1,int *param_2,int param_3);
extern int func_00547514(int param_1);
extern int *DAT_004e88a4;
extern int DAT_004e88b8;
extern int *DAT_004e88bc;
extern char s_SE_PL_HEART_GET_004e88a8[];

// USA 004E8860 <- EU 004E8838 (Ghidra, non-matching)
// GLOBAL DAT_004e88a4 int *
// GLOBAL DAT_004e88b8 int
// GLOBAL DAT_004e88bc int *
// GLOBAL s_SE_PL_HEART_GET_004e88a8 string

int func_004E8860(int param_1)

{
  int iVar1;
  _Alignas(8) unsigned char albw_frame[0x10];
  #define local_10 (*(int *)(albw_frame + 0x0))
  #define local_c (*(char * *)(albw_frame + 0x4))
  iVar1 = func_001DD484(*DAT_004e88a4,4,1);
  if (iVar1 != 0) {
    local_c = s_SE_PL_HEART_GET_004e88a8;
    local_10 = DAT_004e88b8;
    func_004EA104(*DAT_004e88bc,&local_10,0);
    if (*(short *)(param_1 + 0x2c) == 1) {
      func_00547514(param_1 + 4);
    }
    *(undefined1 *)(param_1 + 0x2d7) = 1;
    return 1;
  }
  return 0;
}
