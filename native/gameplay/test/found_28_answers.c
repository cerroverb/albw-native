/* For the compiler only (run_tests.sh): each function of answers_handed_on.c gives back a whole word. The matched sources that it replaces say
 * `void` and are right by luck on i386, so that found_28_test.c cannot tell them apart there; with one of them this does not compile. */
#include <stdint.h>
#define ONE(a) uint32_t func_##a(uint32_t self);
ONE(0051B0B4) ONE(005391EC) ONE(0056D488) ONE(005845D8) ONE(0058A4A8) ONE(0058D860) ONE(0058D874) ONE(0058DB74) ONE(0058DC10) ONE(0058DE90)
ONE(0058DC40) ONE(00578DAC) ONE(0058D8F0) ONE(00101F80)
uint32_t func_0053ADFC(void);
uint32_t func_0053AE18(void);
uint32_t func_004EDEDC(uint32_t self, uint32_t at, uint32_t other);
uint32_t func_003D2330(uint32_t size, uint32_t align);
uint32_t func_0040D9A0(uint32_t self, uint32_t a);
uint32_t func_0056C508(uint32_t self, uint32_t a);
#include "../../compilefix/answers_handed_on.c"
