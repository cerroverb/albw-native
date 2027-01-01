#!/usr/bin/env python3
"""Type checks of a class printed as `void` (BOOT_LOG 250).

Every class has a virtual `bool isKindOf(const TypeNode *t)`: is t my own type, or one that the class above me knows?

    static TypeNode own;                         (made on the first call)
    return t == &own ? 1 : Base::isKindOf(t);    (EU 0051D764: cmp r0, r4; moveq r0, #1; blne ...)

Ghidra printed 60 of the 850 as `void f(..)`, without the 1. They work with today's compiler, because %eax then holds the
address of `own`, which is not 0. Nothing in the C says so: another compiler, another setting or another processor may leave
a 0 there, and then a chest is no chest any more.

For every linked Ghidra text of exactly this form this writes native/compilefix/func_X.c, which gives back the answer.

  tools/void_typecheck_fix.py [--dry-run]
"""
import os
import re
import sys

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
FORM = re.compile(r"""void (func_[0-9A-F]{8})\(undefined4 param_1,undefined4 \*param_2\)

\{
  int iVar1;\s+if \(\(\(\*(DAT_\w+) & 1\) == 0\) && \(iVar1 = func_00100174\(\(int \*\)\2\), iVar1 != 0\)\) \{
    \*(DAT_\w+) = DAT_\w+;
  \}
  if \(\3 != param_2\) \{
    (func_[0-9A-F]{8})\(param_2\);
  \}
  return;
\}
""")


def main():
    dry = '--dry-run' in sys.argv
    os.chdir(ROOT)
    done = 0
    for obj in sorted(set(re.findall(r'\S+/obj/(\S+/func_[0-9A-F]{8}\.c)\.final\.o', open('build/objs.txt').read()))):
        path = 'build/decomp/' + obj
        if 'ghidra_fallback' not in obj or not os.path.exists(path):
            continue
        with open(path, errors='replace') as f:
            text = f.read()
        m = FORM.search(text)
        if not m or 'extern int %s(' % m[4] not in text:
            continue
        own = m[0].replace('void ', 'int ', 1).replace('    %s(param_2);' % m[4], '    return %s(param_2);' % m[4])
        own = own.replace('  return;\n}', '  return 1;\n}')
        head = '/* compilefix: %s, the converted stage-2 text: the type check of a class, printed as `void`, gives back its\n' % m[1]
        head += ' * answer (tools/void_typecheck_fix.py, BOOT_LOG 250). */\n'
        print(m[1])
        if not dry:
            with open('native/compilefix/%s.c' % m[1], 'w', newline='\n') as f:
                f.write(head + re.sub(r'[ \t]+\n', '\n', text.replace(m[0], own)))
        done += 1
    print('%d type checks' % done)


if __name__ == '__main__':
    main()
