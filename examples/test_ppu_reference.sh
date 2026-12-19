#!/usr/bin/env bash
# Real PPC64 ELFv2 from original C. Compare AOT execution with QEMU's PPC64 CPU.
set -euo pipefail
cd "$(dirname "$0")/.."
source examples/abi_target.sh
case "${1:-}" in
    fpu) fixture=examples/fpu_guest.c; label="scalar floating-point" ;;
    single-float) fixture=examples/single_float_guest.c; label="scalar single-precision arithmetic" ;;
    fused) fixture=examples/fused_guest.c; label="fused double-precision multiply-add/subtract" ;;
    sra) fixture=examples/sra_guest.c; label="signed arithmetic shifts" ;;
    cr) fixture=examples/cr_branch_homebrew.c; label="condition-register-controlled branches" ;;
    endian) fixture=examples/endian_header_homebrew.c; label="mixed-endian binary header" ;;
    cache-zero) fixture=examples/cache_zero_guest.c; label="PPE cache-block zeroing" ;;
    clz) fixture=examples/clz_guest.c; label="count leading zeros" ;;
    rotword) fixture=examples/word_rotate_guest.c; label="word rotate/mask" ;;
    divide) fixture=examples/divide_guest.c; label="signed and unsigned integer division" ;;
    vmx-strip) fixture=examples/vmx_strip_guest.c; label="VMX saturating RGBA strip filter" ;;
    timeline) fixture=examples/psl1ght_timeline_guest.c; label="signed 64-bit timeline conversion" ;;
    atomics) fixture=examples/atomic_guest.c; label="32/64-bit atomics" ;;
    *) echo "usage: $0 fpu|single-float|fused|vmx-strip|timeline|atomics|divide|cache-zero|rotword|clz|sra|cr|endian" >&2; exit 2 ;;
esac
d="$(mktemp -d)"
trap 'rm -rf "$d"' EXIT
clang="${PPC_CLANG:-clang}"
as="${PPC_AS:-powerpc64-linux-gnu-as}"
ld="${PPC_LD:-powerpc64-linux-gnu-ld}"
cc="${HB_REFERENCE_TEST_CC:-${HB_ABI_TEST_CC:-${CC:-cc}}}"
qemu="${QEMU_PPC64:-qemu-ppc64}"
contract=off
extra=()
if [[ "${1:-}" == timeline ]];then extra=(-DHB_TIMELINE_REFERENCE);fi
if [[ "${1:-}" == vmx-strip ]];then extra=(-maltivec);fi
if [[ "${1:-}" == fused || "${1:-}" == single-float ]];then contract=fast;fi
"$clang" --target=powerpc64-linux-gnu -mabi=elfv2 -mcpu=970 -ffreestanding -O1 -g0 \
    -ffp-contract="$contract" -fno-addrsig -fno-stack-protector -fno-pie \
    ${extra[@]+"${extra[@]}"} -S "$fixture" -o "$d/guest.s"
if [[ "${1:-}" == rotword ]]; then
    # Positive control: the real compiler actually selected a word rotate.
    grep -Eq '[[:space:]](rlwinm|rlwnm|rlwimi|rotlw|rotlwi|slwi|srwi|extrwi|insrwi)[.[:space:]]' "$d/guest.s"
fi
if [[ "${1:-}" == clz ]]; then
    grep -Eq '[[:space:]]cntlzw[.[:space:]]' "$d/guest.s"
    grep -Eq '[[:space:]]cntlzd[.[:space:]]' "$d/guest.s"
fi
if [[ "${1:-}" == sra ]]; then
    for op in sraw srad srawi sradi; do grep -Eq "[[:space:]]$op[.[:space:]]" "$d/guest.s";done
fi
if [[ "${1:-}" == cr ]]; then
    for op in cmpwi crandc cror mcrf mtocrf;do grep -Eq "[[:space:]]$op[.[:space:]]" "$d/guest.s";done
    grep -Eq '[[:space:]](bf|bc)[[:space:]]' "$d/guest.s"
fi
if [[ "${1:-}" == endian ]]; then
    for op in lhbrx lwbrx sthbrx stwbrx;do grep -Eq "[[:space:]]$op[.[:space:]]" "$d/guest.s";done
fi
if [[ "${1:-}" == cache-zero ]]; then
    test "$(grep -Ec '^[[:space:]]*dcbz[[:space:]]' "$d/guest.s")" -eq 2
fi
if [[ "${1:-}" == divide ]]; then
    for op in divw divwu divd divdu;do
        grep -Eq "^[[:space:]]$op[[:space:]]" "$d/guest.s"
    done
    grep -Eq '^[[:space:]]*divdo[.][[:space:]]' "$d/guest.s"
fi
if [[ "${1:-}" == fused ]];then
    for op in fmadd fmsub fnmadd fnmsub;do
        grep -Eq "^[[:space:]]*$op[[:space:]]" "$d/guest.s"
    done
fi
if [[ "${1:-}" == single-float ]];then
    for op in fadds fsubs fmuls fdivs fmadds fmsubs fnmadds fnmsubs;do
        grep -Eq "^[[:space:]]*$op[[:space:]]" "$d/guest.s"
    done
fi
if [[ "${1:-}" == timeline ]];then
    for op in fctid fctidz;do grep -Eq "^[[:space:]]*$op[[:space:]]" "$d/guest.s";done
fi
if [[ "${1:-}" == vmx-strip ]];then
    for op in lvx stvx vaddubs vsububs vavgub vand vandc vor vxor vsel mfvscr mtvscr;do
        grep -Eq "^[[:space:]]*$op[[:space:]]" "$d/guest.s" || { echo "missing VMX opcode: $op" >&2; exit 1; }
    done
fi
if [[ "${1:-}" == vmx-strip ]];then
    "$as" -a64 -mcell -o "$d/guest.o" "$d/guest.s"
else
    "$as" -a64 -o "$d/guest.o" "$d/guest.s"
fi
"$ld" -static -e guest_entry "$d/guest.o" -o "$d/guest.elf"
python3 -B tools/ppu_aot.py "$d/guest.elf" -o "$d/guest.c"
"$cc" -std=c11 -Wall -Wextra -Werror -pedantic -Iruntime \
    runtime/ppu.c "$d/guest.c" examples/run.c -lm -o "$d/native"
if [[ -n "${HB_REFERENCE_TEST_RUNNER:-}" ]];then
    translated="$("$HB_REFERENCE_TEST_RUNNER" "$d/native")"
else
    translated="$(hb_abi_run "$d/native")"
fi
[[ "$translated" == 'status=0 r3=42' ]]
# Linux-only adapter for the independent CPU oracle. The recompiler never
# receives this ELF or implements the host Linux exit syscall.
cat > "$d/reference.s" <<'ASM'
.abiversion 2
.text
.globl ppc_ref_start
.type ppc_ref_start,@function
ppc_ref_start:
    lis 12,guest_entry@ha
    addi 12,12,guest_entry@l
    mtctr 12
    bctrl
    li 0,1
    sc
.size ppc_ref_start,.-ppc_ref_start
.section .note.GNU-stack,"",@progbits
ASM
"$as" -a64 -o "$d/reference.o" "$d/reference.s"
"$ld" -static -e ppc_ref_start "$d/reference.o" "$d/guest.o" -o "$d/reference.elf"
set +e
if [[ "${1:-}" == cache-zero ]];then
    # Match the documented Cell 128-byte behavior, not the 970's optional
    # 32-byte cache-zero mode in QEMU user space.
    "$qemu" -cpu power8 "$d/reference.elf"
else
    "$qemu" "$d/reference.elf"
fi
reference=$?
set -e
[[ "$reference" == 42 ]]
echo "Original C $label guest: translated result=42 and QEMU PowerPC64 reference exit=42"
