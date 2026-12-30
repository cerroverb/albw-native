#!/usr/bin/env bash
# Build and run every native/gameplay unit test for -m32 and -m64 (from anywhere).
# Flags = the build's float model (SSE single precision, no FMA contraction); -no-pie so that
# test stubs called through 32-bit game vtable words have addresses below 4 GiB on -m64.
set -uo pipefail
cd "$(dirname "$0")/../../.."
OUT=${TMPDIR:-/tmp}/albw_gameplay_tests; mkdir -p "$OUT"
G=native/gameplay
fail=0
# -m64 sources of a P32=1 run: the decompiled-code files (native/compilefix, native/robust, ...) go
# through tools/ptr32.py --native first, as tools/link64.sh builds them (4-byte game pointer words)
p32() {
    local a d
    SRC64=(-include native/include/gptr.h)
    for a in "$@"; do
        case $a in
        native/compilefix/*.c|native/robust/*.c|native/game/*.c|native/framework/*.c|native/core/*.c|native/route/*.c|native/hot/*.c)
            d=$OUT/p32/$(dirname "$a"); mkdir -p "$d"
            python3 tools/ptr32.py --native "$a" "$d/$(basename "$a")" || return 1
            SRC64+=(-I"$(dirname "$a")" "$d/$(basename "$a")") ;;
        *) SRC64+=("$a") ;;
        esac
    done
}
run() {   # name sources...
    local name=$1; shift
    for m in 32 64; do
        local X="" SRC64=("$@"); [ $m = 64 ] && X=-fms-extensions
        if [ $m = 64 ] && [ "${P32:-0}" = 1 ] && ! p32 "$@"; then echo "BUILD FAILED: $name ptr32"; fail=1; continue; fi
        if ! clang -m$m $X -no-pie -fno-pic -O2 -std=gnu11 -Wall -Wextra -Wno-unused-parameter \
                -msse2 -mfpmath=sse -ffp-contract=off -Inative/include -I$G -I$G/test \
                -I../albw-decomp-ai/shared/include "${SRC64[@]}" -lm -o "$OUT/$name$m"; then
            echo "BUILD FAILED: $name -m$m"; fail=1; continue
        fi
        "$OUT/$name$m" || { echo "TEST FAILED: $name -m$m"; fail=1; }
    done
}
bash $G/test/run_math_tests.sh || fail=1
run player $G/test/player_test.c $G/func_004CEAF0.c $G/func_0053EDD8.c $G/func_004C1388.c $G/func_002917AC.c
run collision $G/test/collision_test.c $G/func_0042DA98.c $G/func_0042D8F4.c $G/func_0042CF00.c
run residual $G/test/residual_test.c $G/func_0051D2F4.c $G/func_00581A18.c $G/func_00115960.c $G/func_0051E5F8.c
run kcl_box $G/test/kcl_box_test.c $G/func_0042EFB0.c $G/func_0043081C.c $G/func_004317D4.c
run knockback $G/test/knockback_test.c $G/func_002B0D7C.c $G/func_002AD8A0.c $G/func_002AEA54.c \
    $G/func_002AF4DC.c $G/func_002AF59C.c $G/func_002AE9F8.c $G/func_002ADF60.c $G/func_002ACBAC.c \
    $G/func_002B1710.c $G/func_002AEA9C.c $G/func_002AF624.c $G/func_002AE1BC.c $G/func_002AE214.c
run sweep $G/test/sweep_test.c $G/func_004A7620.c $G/func_004A9F98.c $G/func_00115C54.c \
    $G/func_00115C70.c $G/func_00115D70.c
run wall $G/test/wall_test.c $G/func_0038E13C.c $G/func_0038EA34.c $G/func_0038E8C8.c \
    $G/func_00115C54.c $G/func_00115C70.c $G/func_00115D70.c $G/func_00115DC8.c
run action $G/test/action_test.c $G/func_002908B8.c
run notice $G/test/notice_test.c native/compilefix/func_00339B54.c
run tanf -Inative/robust $G/test/tanf_test.c native/compilefix/func_00591804.c native/robust/func_005919C4.c
run icefloor $G/test/icefloor_test.c $G/func_001920E4.c
run selector383 -Idecomp/include $G/test/selector383_test.c native/compilefix/func_00383DF8.c
run argorder -Idecomp/include $G/test/argorder_test.c native/compilefix/func_002A52D8.c native/compilefix/func_00109D78.c
run selfret161 $G/test/selfret161_test.c native/compilefix/func_00161178.c
run sandrod -Idecomp/include $G/test/sandrod_test.c native/compilefix/func_001488B8.c
run narrow_result -Idecomp/include $G/test/narrow_result_test.c native/compilefix/narrow_results.c
P32=1 run lost_value -Idecomp/include $G/test/lost_value_test.c native/compilefix/lost_values.c native/compilefix/func_002500F4.c \
    native/compilefix/func_00408C50.c native/compilefix/func_00408E40.c $G/func_00115C54.c $G/func_00115C70.c $G/func_00115D70.c $G/func_00115DC8.c
P32=1 run lost_result -Idecomp/include $G/test/lost_result_test.c native/compilefix/func_00590570.c \
    native/compilefix/func_00587970.c native/compilefix/func_00587A78.c native/compilefix/func_00587BE0.c \
    native/compilefix/func_00587CE8.c native/compilefix/func_00587DDC.c native/compilefix/func_00587EB4.c \
    native/compilefix/func_0034D780.c native/compilefix/func_00554D78.c native/compilefix/func_0050E4E8.c native/compilefix/func_0050ECC8.c
P32=1 run rtclear -Idecomp/include $G/test/rtclear_test.c native/game/func_002FF4C0.c
P32=1 run indirect_args -Idecomp/include $G/test/indirect_args_test.c native/compilefix/func_003103B4.c \
    native/robust/func_00625804.c native/robust/func_0060BC9C.c native/robust/func_0063A680.c
P32=1 run dropped_args -Idecomp/include -Wl,--defsym,DAT_00000009=9 $G/test/dropped_args_test.c \
    native/compilefix/func_004762C4.c native/compilefix/func_003B1740.c native/compilefix/func_003B2718.c \
    native/compilefix/func_003B8C28.c native/compilefix/func_003B99B8.c native/compilefix/func_00490CD0.c \
    native/compilefix/func_0055DA84.c native/compilefix/func_0055DB00.c native/compilefix/func_0040A588.c
P32=1 run forwarded_args -Idecomp/include $G/test/forwarded_args_test.c native/compilefix/func_003B1998.c \
    native/compilefix/func_003B2F7C.c native/compilefix/func_003B4108.c native/compilefix/func_003B7F94.c \
    native/compilefix/func_003BEF58.c native/compilefix/func_003C3BC4.c native/compilefix/func_00428F60.c \
    native/compilefix/func_002B193C.c $G/func_00115C70.c $G/func_00115D70.c $G/func_00115DC8.c
# (whole converted texts: with the flags tools/link.sh gives decompiled code)
P32=1 run call_args -Idecomp/include -Wno-error=int-conversion -Wno-error=incompatible-pointer-types $G/test/call_args_test.c \
    native/compilefix/func_002760A4.c native/compilefix/func_003425C4.c native/compilefix/func_004F8774.c \
    native/compilefix/func_003F9538.c native/compilefix/func_003F6F80.c native/compilefix/func_002FD2CC.c \
    native/compilefix/func_004A6568.c native/compilefix/func_00412404.c native/compilefix/func_00414730.c \
    native/compilefix/func_0030F86C.c native/compilefix/func_00183AE8.c native/compilefix/func_00391CEC.c \
    native/compilefix/func_003AEEB4.c native/compilefix/func_003C1FC4.c native/compilefix/func_003C1C74.c \
    native/compilefix/func_0031D4FC.c native/compilefix/func_0031D578.c native/compilefix/func_003D029C.c \
    native/compilefix/func_001E5884.c native/compilefix/func_00138FE8.c native/compilefix/func_001C09D0.c \
    native/compilefix/func_002035C8.c native/compilefix/func_0037A9E8.c native/compilefix/func_005291BC.c \
    native/compilefix/func_00548B78.c native/compilefix/func_004C9684.c native/compilefix/func_004B7460.c \
    native/compilefix/func_00555CF8.c \
    $G/func_00115C54.c $G/func_00115C70.c $G/func_00115D70.c $G/func_00115DC8.c
# found by running converted functions beside the game's own code (BOOT_LOG 249)
TEXT=(-Idecomp/include -fwrapv -ftrivial-auto-var-init=zero -Wno-error=int-conversion -Wno-error=incompatible-pointer-types)
P32=1 run approach "${TEXT[@]}" $G/test/approach_test.c \
    native/compilefix/func_0036ED40.c native/compilefix/func_0015AF20.c native/compilefix/func_001A786C.c \
    native/compilefix/func_002AA4C8.c native/compilefix/func_0028FE68.c native/compilefix/func_0050A500.c \
    native/compilefix/func_001282AC.c native/compilefix/func_00318C78.c native/compilefix/func_0031280C.c \
    native/compilefix/func_0050A95C.c native/compilefix/func_0027C590.c native/compilefix/func_0029FBDC.c $G/func_00115C54.c \
    $G/func_00115C70.c $G/func_00115D70.c
P32=1 run sign_tests "${TEXT[@]}" $G/test/sign_tests_test.c \
    native/compilefix/func_00454CB8.c native/compilefix/func_00469774.c native/compilefix/func_00448A94.c \
    native/compilefix/func_00393648.c native/compilefix/func_00393644.c native/compilefix/func_001AD140.c native/compilefix/func_00266858.c \
    native/compilefix/func_002EA8F8.c native/compilefix/func_002F1B2C.c native/compilefix/func_0016BCBC.c \
    native/compilefix/func_00564398.c native/core/crt_aeabi.c
P32=1 run camera_focus "${TEXT[@]}" $G/test/camera_focus_test.c \
    native/compilefix/func_0021EF8C.c native/compilefix/func_00267404.c native/compilefix/func_002A2A34.c \
    native/compilefix/func_00224658.c native/compilefix/func_00328634.c native/compilefix/func_00328730.c \
    native/compilefix/func_00328738.c native/compilefix/func_0032D154.c native/compilefix/func_0034B340.c \
    native/compilefix/func_0015B77C.c native/compilefix/func_002E8400.c native/compilefix/func_002E15CC.c $G/func_00115C54.c \
    $G/func_00115C70.c $G/func_00115D70.c
P32=1 run results "${TEXT[@]}" $G/test/results_test.c \
    native/compilefix/func_0024E128.c native/compilefix/func_001E78AC.c native/compilefix/func_002B3834.c \
    native/compilefix/func_00311C94.c $G/func_00115C54.c $G/func_00115C70.c $G/func_00115DC8.c
# #175 / BOOT_LOG 236: a decomp object exporting a thunk as a weak alias of a stale local copy of its target
# (tools/build_decomp.py's flags and objcopy steps for that job), linked with the native/compilefix files of
# both addresses that exist.   thunk_alias NAME SNAPSHOT_SOURCE TARGET THUNK TEST
thunk_alias() {
    local name=$1 src=decomp/src/ghidra_fallback/ghidra_analyzed5_v4/$2 b=$3 a=$4 test=$5 d oc nm syms fix=() f
    d=$OUT/$name
    oc=$(command -v llvm-objcopy || command -v objcopy) || { echo "BUILD FAILED: $name (no objcopy)"; fail=1; return; }
    nm=$(command -v llvm-nm || command -v nm) || { echo "BUILD FAILED: $name (no nm)"; fail=1; return; }
    mkdir -p "$d"
    for f in native/compilefix/$b.c native/compilefix/$a.c; do [ -f "$f" ] && fix+=("$f"); done
    if ! clang --target=i686-linux-gnu -c -O1 -g0 -w -ffunction-sections -fdata-sections -fno-common \
            -fno-strict-aliasing -fwrapv -fno-exceptions -include native/albw_native.h -msse2 -mfpmath=sse \
            -ffp-contract=off -Idecomp/include -I"$(dirname "$src")" -fstack-protector-strong -DALBW_V4 \
            -ftrivial-auto-var-init=zero -std=gnu11 -Wno-error=implicit-function-declaration \
            -Wno-error=int-conversion -Wno-error=incompatible-pointer-types -Wno-error=incompatible-function-pointer-types \
            -Wno-error=return-type "$src" -o "$d/stale.o" ||
       ! "$oc" --weaken-symbol=$b --add-symbol $a=.text.$b:0,weak,function \
            --localize-symbol=$b "$d/stale.o" "$d/stale.final.o" ||
       ! clang -m32 -no-pie -fno-pic -O2 -std=gnu11 -Wall -Wextra -Wno-unused-parameter -msse2 -mfpmath=sse \
            -ffp-contract=off -w -Wno-error=int-conversion -DALBW_V4 -fwrapv -ftrivial-auto-var-init=zero \
            -include native/albw_native.h -Inative/include -Idecomp/include -Inative/compilefix \
            $G/test/$test "${fix[@]}" "$d/stale.final.o" -o "$d/${name}32"; then
        echo "BUILD FAILED: $name"; fail=1; return
    fi
    # still the shape under test: the thunk a weak alias at the address of a local copy of its target
    syms=$("$nm" "$d/stale.final.o" | awk -v a="$a" -v b="$b" '$3 == a || $3 == b')
    if ! awk -v a="$a" -v b="$b" '$3 == a { wa = $1 $2 } $3 == b { tb = $1 $2 } END { exit !(wa ~ /W$/ && tb ~ /t$/ && substr(wa, 1, length(wa) - 1) == substr(tb, 1, length(tb) - 1)) }' <<<"$syms"; then
        echo "TEST FAILED: $name: the stale object is not a weak $a on a local $b:"; echo "$syms"; fail=1
    fi
    "$d/${name}32" || { echo "TEST FAILED: $name -m32"; fail=1; }
}
thunk_alias thunk_alias 004/func_004CE004.c func_004CD4D4 func_004CE004 thunk_alias_test.c
thunk_alias thunk_alias_004F68AC 002/func_00217C80.c func_004F68AC func_00217C80 thunk_alias_004F68AC_test.c
exit $fail
