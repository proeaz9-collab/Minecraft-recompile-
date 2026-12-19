#!/usr/bin/env bash
# Compare every 64-bit result and complete CR to an independent PPC CPU.
set -euo pipefail
cd "$(dirname "$0")/.."; d="$(mktemp -d)"; trap 'rm -rf "$d"' EXIT
source examples/abi_target.sh
as="${PPC_AS:-powerpc64-linux-gnu-as}"; ld="${PPC_LD:-powerpc64-linux-gnu-ld}"; qemu="${QEMU_PPC64:-qemu-ppc64}"
mode="${1:-rotates}"
case "$mode" in
  rotates) gen=examples/make_word_rotate_reference.py; label='word rotate/mask/insert and one-field CR reads'; width=16 ;;
  sra) gen=examples/make_sra_reference.py; label='arithmetic right shifts (result, full CR and XER)'; width=24 ;;
  cr) gen=examples/make_cr_reference.py; label='condition-register logic and field moves (CR, branch, XER)'; width=24 ;;
  endian) gen=examples/make_endian_reference.py; label='byte-reversed loads and stores (load, stored bytes, reload, CR)'; width=32 ;;
  clz) gen=examples/make_clz_reference.py; label='word/doubleword leading zeros (result, full CR and XER)'; width=24 ;;
  *) echo "usage: $0 [rotates|clz|sra|cr|endian]" >&2; exit 2 ;;
esac
n="$(python3 "$gen" "$d/suite.s")"
"$as" -a64 -o "$d/g.o" "$d/suite.s"; "$ld" -static -e rotate_suite "$d/g.o" -o "$d/g.elf"
python3 -B tools/ppu_aot.py "$d/g.elf" -o "$d/g.c"
"${HB_ORACLE_TEST_CC:-${HB_ABI_TEST_CC:-${CC:-cc}}}" -std=c11 -Wall -Wextra -Werror -pedantic -I runtime runtime/ppu.c "$d/g.c" examples/word_rotate_dump.c -o "$d/aot"
if [[ -n "${HB_ORACLE_TEST_RUNNER:-}" ]];then
    "$HB_ORACLE_TEST_RUNNER" "$d/aot" "$n" > "$d/aot.bin"
else
    hb_abi_run "$d/aot" "$n" > "$d/aot.bin"
fi
# Reference-only adapter with Linux stdout/exit syscalls, not sent to the AOT.
cat > "$d/ref.s" <<ASM
.abiversion 2
.text
.globl ref_entry
ref_entry:
    bl rotate_suite
    mr 4,3
    li 3,1
    li 5,$n
    li 0,4
    sc
    cmpdi 3,$n
    bne fail
    li 3,0
    b exit_ref
fail: li 3,1
exit_ref: li 0,1
    sc
.section .note.GNU-stack,"",@progbits
ASM
"$as" -a64 "$d/ref.s" -o "$d/ref.o"; "$ld" -static -e ref_entry "$d/ref.o" "$d/g.o" -o "$d/ref.elf"
if [[ "$mode" == sra ]];then "$qemu" -cpu 970 "$d/ref.elf" > "$d/cpu.bin";else "$qemu" "$d/ref.elf" > "$d/cpu.bin";fi
test "$(wc -c < "$d/cpu.bin")" -eq "$n"
cmp "$d/cpu.bin" "$d/aot.bin"
echo "$((n/width)) full cases match QEMU PowerPC64 for $label."
