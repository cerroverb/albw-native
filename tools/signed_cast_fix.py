#!/usr/bin/env python3
"""Numbers below 0 that become 0 on ARM, and numbers that do not stop at 2^31: `(uint)x` of a float in a converted text (BOOT_LOG 250).

The game turns floats into whole numbers with vcvt.s32.f32, which knows numbers below 0. Where Ghidra took the variable for
one without a sign, it prints `(uint)x`. C says nothing about what that gives for a number below 0: the i386 build happens to
get the right bits, on ARM (Android) the compiler uses vcvt.u32.f32, which gives 0. An angle then only turns one way.
From 2^31 on, an angle of half a turn, the game's number stays 7FFFFFFF, and `(uint)x` goes on, on every platform (as read, only
00394E74, the camera's quakes, gets beyond that, and 002283D4 just to it).
(Where the game itself has vcvt.u32.f32, Ghidra prints VectorFloatToUnsigned(x, 3).)

For every linked Ghidra text with such a cast this writes native/compilefix/func_X.c with VectorFloatToSigned(x, 3) in its
place; in the texts that are there already it is replaced. tools/tests/signed_cast_test.py watches over them.

  tools/signed_cast_fix.py [--dry-run]       (a built tree; about a minute)
"""
import glob
import os
import re
import subprocess
import sys
from concurrent.futures import ThreadPoolExecutor

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
sys.path.insert(0, os.path.join(ROOT, 'tools'))
from albw_jobs import albw_jobs  # noqa: E402

FLAGS = ['--target=i686-linux-gnu', '-w', '-std=gnu11', '-DALBW_V4', '-msse2', '-mfpmath=sse', '-include', 'native/albw_native.h',
         '-Idecomp/include', '-Inative/include', '-Inative', '-Inative/compilefix', '-Inative/gameplay'] + [
         '-Wno-error=' + w for w in ('implicit-function-declaration', 'int-conversion', 'incompatible-pointer-types',
                                     'incompatible-function-pointer-types', 'return-type')]


def casts(path):
    """[(line, column)] where the text at `path` turns a float into a number without a sign, in a function of the game; None: not compiled"""
    r = subprocess.run(['clang', *FLAGS, '-I' + os.path.dirname(path), '-S', '-emit-llvm', '-O0', '-g', path, '-o', '-'], capture_output=True, text=True)
    if r.returncode:
        return None
    spots, name = [], ''
    places = {m[1]: (int(m[2]), int(m[3])) for m in re.finditer(r'^!(\d+) = !DILocation\(line: (\d+), column: (\d+)', r.stdout, re.M)}
    for line in r.stdout.split('\n'):
        m = re.match(r'define .*?@(\w+)\(', line)
        name = m[1] if m else name
        m = re.search(r' = fptoui \w+ [^ ]+ to i\d+, !dbg !(\d+)', line)
        if m and name.startswith('func_'):
            spots.append(places[m[1]])
    return spots


# (a pointer, or one of the types of ghidra_types.h)
TYPE = re.compile(r'\(\s*(?:const\s+)?(?:\w+\s*\*[\s*]*|(?:u?int3?|s?byte|[dq]?word|undefined[1-8]?|u?(?:char|short|long|longlong)|u?int\d+_t|'
                  r'(?:un)?signed(?:\s+(?:char|short|int|long))*|float[48]?|double|bool)\s*)\)')


def match(text, i):
    """the place after the bracket that closes the one at i"""
    deep = 0
    for k in range(i, len(text)):
        deep += (text[k] in '([') - (text[k] in ')]')
        if not deep:
            return k + 1
    raise ValueError('no closing bracket')


def operand(text, i):
    """the place after the expression that a cast in front of i takes"""
    while text[i].isspace():
        i += 1
    if text[i] in '*-!~&':
        return operand(text, i + 1)
    if text[i] == '(':
        end = match(text, i)
        if TYPE.fullmatch(text, i, end):                                       # another cast ((x) * y is a number in brackets)
            return operand(text, end)
        i = end
    else:
        i += len(re.match(r'\w+', text[i:])[0])
    while text[i] in '([':
        i = match(text, i)
    return i


def fixed(text, spots):
    lines = [0]
    for l in text.split('\n'):
        lines.append(lines[-1] + len(l) + 1)
    for line, column in sorted(spots, reverse=True):
        at = lines[line - 1] + column - 1
        if not text.startswith('(uint)', at):
            raise ValueError('line %d: %s' % (line, text[at:at + 40]))
        end = operand(text, at + 6)
        x = text[at + 6:end].strip()
        x = x[1:-1] if x[0] == '(' and match(x, 0) == len(x) else x
        text = text[:at] + 'VectorFloatToSigned(' + x + ',3)' + text[end:]
    return text


def main():
    dry = '--dry-run' in sys.argv
    os.chdir(ROOT)
    native = {os.path.basename(p): p for p in glob.glob('native/compilefix/func_*.c')}
    other = {os.path.basename(p) for d in ('robust', 'gameplay', 'game', 'hot', 'framework', 'core', 'route') for p in glob.glob('native/%s/func_*.c' % d)}
    texts = ['build/decomp/' + p for p in sorted(set(re.findall(r'\S+/obj/(\S+/func_[0-9A-F]{8}\.c)\.final\.o', open('build/objs.txt').read())))]
    texts = sorted(native.values()) + [p for p in texts if 'ghidra_fallback' in p and os.path.basename(p) not in native and os.path.basename(p) not in other]
    done = 0
    with ThreadPoolExecutor(albw_jobs()) as ex:
        for path, spots in zip(texts, ex.map(casts, texts)):
            if spots is None:
                print('not compiled: ' + path)
            if not spots:
                continue
            with open(path, errors='replace') as f:
                text = f.read()
            name = os.path.basename(path)[:-2]
            new = fixed(text, spots)
            if path not in native.values():
                new = re.sub(r'[ \t]+\n', '\n', new)
                new = ('/* compilefix: %s, the converted stage-2 text: %s below 0 as well when a float becomes a whole number, as the game\'s\n'
                       ' * vcvt.s32.f32 does it; `(uint)x` gave 0 for that on ARM (tools/signed_cast_fix.py, BOOT_LOG 250). */\n'
                       % (name, 'a number' if len(spots) == 1 else '%d numbers' % len(spots))) + new
            print(name, ', '.join('line %d' % l for l, _ in spots))
            if not dry:
                with open('native/compilefix/%s.c' % name, 'w', newline='\n') as f:
                    f.write(new)
            done += 1
    print('%d texts' % done)


if __name__ == '__main__':
    main()
