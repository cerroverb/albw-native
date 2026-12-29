/* compilefix: USA 00138FE8 (EU 00138FE8), the byte-matched text: a melting block of ice (MojIceCube).
 * The two stack words of the call are arguments, 0 and 0 (EU 00139008 str r0, [sp] ; str r0, [sp, #4] ; bl 0014E2A0, which
 * reads both). The matched text puts them into a local that lies in the right place with armcc, and by luck with today's clang
 * on i386; where arguments go into registers they are missing. (BOOT_LOG 245) */
typedef unsigned int u32;



extern char ro_006F5988[];
extern unsigned func_0034CA20(unsigned);
extern unsigned func_0014E2A0(unsigned, unsigned, unsigned, unsigned, unsigned, unsigned);
extern void func_00150A84(unsigned, unsigned, unsigned);
extern unsigned func_006571B4(unsigned, unsigned);
void func_00138FE8(unsigned a0)
{
  unsigned lv[2];
  unsigned t5, t8, t10, t12, t14;
  func_0034CA20(*(unsigned *)((char *)a0 + 0x43C));
  *(unsigned *)((char *)&lv[0]) = 0;
  *(unsigned *)((char *)&lv[1]) = 0;
  t5 = *(unsigned *)((char *)a0 + 0x438);
  func_0014E2A0(a0, t5, a0 + 0x440, 0x1000, 0, 0);
  t8 = *(unsigned *)((char *)(a0 + 0x400) + 0x3C);
  if (*(unsigned *)((char *)t8) == 0) {
    return;
  }
  t10 = (unsigned)*(signed char *)((char *)t8 + 0x21);
  t12 = (a0 + 0x400) + 0xC;
  if (t10 == 1) {
    *(unsigned *)((char *)&lv[0]) = (unsigned)ro_006F5988;
    *(unsigned *)((char *)&lv[1]) = (unsigned)"SE_IceCube_MELT";
    t14 = (unsigned)&lv[0];
    func_00150A84(a0, t14, 0);
    func_006571B4(t12, 1);
  } else {
    if (t10 == 3) {
      if (*(unsigned char *)((char *)t8 + 0x23) == 1) {
        *(unsigned *)((char *)&lv[0]) = (unsigned)ro_006F5988;
        *(unsigned *)((char *)&lv[1]) = (unsigned)"SE_IceCube_MELT";
        t14 = (unsigned)&lv[0];
        func_00150A84(a0, t14, 0);
        func_006571B4(t12, 1);
      }
    }
  }
  return;
}
