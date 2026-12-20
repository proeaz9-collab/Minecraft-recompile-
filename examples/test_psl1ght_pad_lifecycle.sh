#!/usr/bin/env bash
# Original PPC64 ELF and public PSL1GHT sys_io records; injected host samples only.
set -euo pipefail
cd "$(dirname "$0")/..";root="$PWD"
source examples/abi_target.sh
d="$(mktemp -d)";trap 'rm -rf "$d"' EXIT
sdk="${HB_PSL1GHT_CACHE:-$d/upstream}"
python3 -B tools/fetch_psl1ght_fixture.py "$sdk"
sdk="$(cd "$sdk" && pwd)"
as="${PPC_AS:-powerpc64-linux-gnu-as}";ld="${PPC_LD:-powerpc64-linux-gnu-ld}"
cd "$d"
for spec in 'ppu/sprx/common/exports.S stubs' 'ppu/crt/crt0.S crt0' 'ppu/crt/lv2-sprx.S meta';do
    read -r input output <<< "$spec"
    cpp -P -x assembler-with-cpp -D__ASSEMBLY__ -I"$sdk" -I"$sdk/ppu/sprx/libio" "$sdk/$input" "$output.s"
    "$as" -mcell -mregnames -a64 "$output.s" -o "$output.o"
done
"${PPC_CLANG:-clang}" --target=powerpc64-linux-gnu -mabi=elfv1 -mcpu=970 -mno-altivec -O1 -ffreestanding \
    -fno-addrsig -fno-stack-protector -fno-pic -S "$root/examples/psl1ght_pad_lifecycle_guest.c" -o guest.s
"$as" -a64 guest.s -o guest.o
"$ld" --gc-sections -m elf64ppc -T "$sdk/ppu/crt/lv2.ld" crt0.o guest.o stubs.o meta.o -o lifecycle.elf
"${CC:-cc}" -O2 "$sdk/tools/sprxlinker/linker.c" -l:libelf.so.1 -o postlink
./postlink lifecycle.elf
sha256sum lifecycle.elf > unchanged
python3 -B "$root/tools/ppu_aot.py" lifecycle.elf --entry-format opd32 --bind-homebrew -o guest.c
"${HB_ABI_TEST_CC:-${CC:-cc}}" -std=c11 -O2 -pedantic -Wall -Wextra -Werror \
    -I "$root/runtime" -I "$root/runtime/cell" -I "$root/ios" guest.c "$root/runtime/ppu.c" \
    "$root/runtime/cell/"{lv2,ppu_lv2,rofs,spu,spu_elf,pad,ppu_pad}.c \
    "$root/ios/"{GuestBridge,RSXQueue,RSXArrays,RSXScene,RSXClear}.c \
    "$root/examples/psl1ght_pad_lifecycle_probe.c" -lm -o run
hb_abi_run ./run > observed
cat observed
sha256sum -c unchanged
if [[ -n "${HB_PAD_LIFECYCLE_OUTPUT:-}" ]];then
    install -m 644 observed lifecycle.elf "${HB_PAD_LIFECYCLE_OUTPUT}"
fi
