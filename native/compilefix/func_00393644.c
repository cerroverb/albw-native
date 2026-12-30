/* compilefix: USA 00393644 (EU 00393620) is `mov r0, r0` and runs on into 00393648. The table of AreaCameraAddDistance
 * (006E7288, +0x1C) holds this address. The snapshot has a second copy of the body under this name, which the correction of 00393648
 * did not reach (BOOT_LOG 249; the same kind as 236, but no branch and no weak alias, so tools/link_checks.py thunks does not see it). */
#include "ghidra_types.h"

extern undefined4 func_00393648(int param_1);

undefined4 func_00393644(int param_1)

{
  return func_00393648(param_1);
}
