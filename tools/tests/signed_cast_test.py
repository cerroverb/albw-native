#!/usr/bin/env python3
"""No converted text in native/compilefix turns a float into a number without a sign (`(uint)x`): C does not say what a number below 0 gives then, and
ARM gives 0 where the game's vcvt.s32.f32 has the number (tools/signed_cast_fix.py, BOOT_LOG 250). Needs clang, no ROM."""
import glob
import os
import sys
import tempfile
from concurrent.futures import ThreadPoolExecutor

ROOT = os.path.dirname(os.path.dirname(os.path.dirname(os.path.abspath(__file__))))
sys.path.insert(0, os.path.join(ROOT, 'tools'))
from albw_jobs import albw_jobs  # noqa: E402
from signed_cast_fix import casts, fixed  # noqa: E402

SAMPLE = '''#include "ghidra_types.h"
uint func_00100000(float *param_1, uint param_2)
{
  float fVar1, signedangle;
  uint uVar2;
  fVar1 = signedangle = param_1[1];
  uVar2 = (uint)(fVar1 * param_1[2]) + (uint)fVar1 + (uint)(fVar1 < 0) + (uint)*(ushort *)(param_1 + 3) +
          (uint)*(float *)((int)param_1 + (param_2 & 4)) + VectorFloatToUnsigned(fVar1,3);
  uVar2 = uVar2 + (uint)(fVar1) * param_2 + (uint)(float)(int)param_2 * 2;
  uVar2 = uVar2 + (uint)(signedangle) * param_2 + (uint)(float4)fVar1 * param_2;
  return uVar2 + (uint)ALBW_AS_F32(param_2) + (int)fVar1;
}
'''
WANT = '''  uVar2 = VectorFloatToSigned(fVar1 * param_1[2],3) + VectorFloatToSigned(fVar1,3) + (uint)(fVar1 < 0) + (uint)*(ushort *)(param_1 + 3) +
          VectorFloatToSigned(*(float *)((int)param_1 + (param_2 & 4)),3) + VectorFloatToUnsigned(fVar1,3);
  uVar2 = uVar2 + VectorFloatToSigned(fVar1,3) * param_2 + VectorFloatToSigned((float)(int)param_2,3) * 2;
  uVar2 = uVar2 + VectorFloatToSigned(signedangle,3) * param_2 + VectorFloatToSigned((float4)fVar1,3) * param_2;
  return uVar2 + VectorFloatToSigned(ALBW_AS_F32(param_2),3) + (int)fVar1;
'''


def main():
    os.chdir(ROOT)
    with tempfile.TemporaryDirectory() as tmp:
        p = tmp + '/func_00100000.c'
        with open(p, 'w') as f:
            f.write(SAMPLE)
        new = fixed(SAMPLE, casts(p) or [])
        with open(p, 'w') as f:
            f.write(new)
        if WANT not in new or casts(p) != []:
            print('FAIL: signed_cast_fix.py made of the sample:\n' + new)
            return 1
    texts = []
    for p in sorted(glob.glob('native/compilefix/*.c')):
        with open(p, encoding='utf-8', errors='replace') as f:
            if 'ghidra_types.h' in f.read():
                texts.append(p)
    bad = 0
    with ThreadPoolExecutor(albw_jobs()) as ex:
        for p, spots in zip(texts, ex.map(casts, texts)):
            if spots or spots is None:
                bad += 1
                print('FAIL: %s: %s' % (p, 'not compiled' if spots is None else 'line %d: (uint) of a float: tools/signed_cast_fix.py' % spots[0][0]))
    print('signed_cast_test: %d texts, %s' % (len(texts), '%d FAILED' % bad if bad else 'none has a number below 0 cast to one without a sign'))
    return bad > 0


if __name__ == '__main__':
    sys.exit(main())
