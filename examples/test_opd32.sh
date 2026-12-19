#!/usr/bin/env bash
set -euo pipefail
cd "$(dirname "$0")/.."
source examples/abi_target.sh
d="$(mktemp -d)"
trap 'rm -rf "$d"' EXIT
as="${PPC_AS:-powerpc64-linux-gnu-as}"
ld="${PPC_LD:-powerpc64-linux-gnu-ld}"
nm="${PPC_NM:-powerpc64-linux-gnu-nm}"
qemu="${QEMU_PPC64:-qemu-ppc64}"
"$as" -a64 examples/opd32_guest.s -o "$d/guest.o"
"$ld" -static -e entry_opd "$d/guest.o" -o "$d/guest.elf"
root="0x$("$nm" "$d/guest.elf" | awk '$3=="step_opd" {print $1}')"
[[ "$root" =~ ^0x[[:xdigit:]]+$ ]]
run() {
    python3 -B tools/ppu_aot.py "$d/guest.elf" --entry-format opd32 "$@" -o "$d/guest.c"
    "${HB_ABI_TEST_CC:-${CC:-cc}}" -std=c11 -pedantic -Wall -Wextra -Werror -Iruntime runtime/ppu.c "$d/guest.c" examples/run.c -o "$d/test"
    hb_abi_run "$d/test"
}
result="$(run --opd32-root "$root")"
[[ "$result" == 'status=0 r3=42' ]]
rc=0; no_root="$(run)" || rc=$?
[[ "$rc" == 2 && "$no_root" == status=2\ r3=* ]]
# Linux reference adapter explicitly loads the same compact descriptor. It is
# not part of the input to the recompiler and does not pretend to run PS3 OS.
cat > "$d/ref.s" <<'ASM'
.abiversion 2
.text
.globl ref_entry
ref_entry:
    lis 11,entry_opd@ha
    addi 11,11,entry_opd@l
    lwz 12,0(11)
    lwz 2,4(11)
    mtctr 12
    bctrl
    li 0,1
    sc
.section .note.GNU-stack,"",@progbits
ASM
"$as" -a64 "$d/ref.s" -o "$d/ref.o"
"$ld" -e ref_entry -static "$d/ref.o" "$d/guest.o" -o "$d/ref.elf"
rc=0; "$qemu" "$d/ref.elf" || rc=$?
[[ "$rc" == 42 ]]
echo 'Compact OPD32 entry in RX and separate indirect OPD32 target: AOT=42; QEMU=42; omitted target rejected.'
