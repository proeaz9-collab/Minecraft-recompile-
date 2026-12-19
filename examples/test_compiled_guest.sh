#!/usr/bin/env bash
# Build original C with Clang (PowerPC) and GNU binutils. No SDK/game files.
set -euo pipefail
cd "$(dirname "$0")/.."
d="$(mktemp -d)"
trap 'rm -rf "$d"' EXIT
clang="${PPC_CLANG:-clang}"
as="${PPC_AS:-powerpc64-linux-gnu-as}"
ld="${PPC_LD:-powerpc64-linux-gnu-ld}"
source examples/abi_target.sh
host="${HB_ABI_TEST_CC:-${CC:-cc}}"
for abi in 1 2; do
    "$clang" --target=powerpc64-linux-gnu -mabi="elfv$abi" -ffreestanding -O1 -g0 \
        -fno-addrsig -fno-stack-protector -fno-optimize-sibling-calls -fno-pie \
        -S examples/compiled_guest.c -o "$d/guest.s"
    "$as" -a64 -o "$d/guest.o" "$d/guest.s"
    "$ld" -static -e guest_entry "$d/guest.o" -o "$d/guest.elf"
    python3 -B tools/ppu_aot.py "$d/guest.elf" --code-symbol hb_reduce -o "$d/guest.c"
    "$host" -std=c11 -Wall -Wextra -Werror -pedantic -Iruntime \
        runtime/ppu.c "$d/guest.c" examples/run.c -o "$d/native"
    result="$(hb_abi_run "$d/native")"
    [[ "$result" == 'status=0 r3=42' ]]
    python3 -B tools/ppu_aot.py "$d/guest.elf" -o "$d/guest.c"
    "$host" -std=c11 -Wall -Wextra -Werror -pedantic -Iruntime \
        runtime/ppu.c "$d/guest.c" examples/run.c -o "$d/undeclared"
    set +e
    result="$(hb_abi_run "$d/undeclared")"
    status=$?
    set -e
    [[ $status == 2 && "$result" == status=2\ r3=* ]]
    echo "Compiled PPC64 ELFv$abi: indirect C call returned 42; undeclared target faulted"
done
