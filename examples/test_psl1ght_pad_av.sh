#!/usr/bin/env bash
# Original combined public-input, guest-generated sound and GCM scanout ELF.
set -euo pipefail
cd "$(dirname "$0")/..";root="$PWD"
source examples/abi_target.sh
d="$(mktemp -d)";trap 'rm -rf "$d"' EXIT
sdk="${HB_PSL1GHT_CACHE:-$d/upstream}"
python3 -B tools/fetch_psl1ght_fixture.py "$sdk" --audio
sdk="$(cd "$sdk" && pwd)"
as="${PPC_AS:-powerpc64-linux-gnu-as}";ld="${PPC_LD:-powerpc64-linux-gnu-ld}"
cd "$d"
for spec in 'ppu/crt/crt0.S crt0' 'ppu/crt/lv2-sprx.S meta';do
    read -r input output <<< "$spec"
    cpp -P -x assembler-with-cpp -D__ASSEMBLY__ -I"$sdk" "$sdk/$input" "$output.s"
    "$as" -mcell -mregnames -a64 "$output.s" -o "$output.o"
done
for lib in libio libaudio libgcm_sys;do
    cpp -P -x assembler-with-cpp -D__ASSEMBLY__ -I"$sdk" -I"$sdk/ppu/sprx/$lib" \
        "$sdk/ppu/sprx/common/exports.S" "$lib.s"
    "$as" -mcell -mregnames -a64 "$lib.s" -o "$lib.o"
done
"${PPC_CLANG:-clang}" --target=powerpc64-linux-gnu -mabi=elfv1 -mcpu=970 -mno-altivec -O1 -ffreestanding \
    -fno-addrsig -fno-stack-protector -fno-pic -S "$root/examples/psl1ght_pad_av_guest.c" -o guest.s
"$as" -a64 guest.s -o guest.o
"$ld" --gc-sections -m elf64ppc -T "$sdk/ppu/crt/lv2.ld" crt0.o guest.o libio.o libaudio.o libgcm_sys.o meta.o -o pad_av.elf
"${CC:-cc}" -O2 "$sdk/tools/sprxlinker/linker.c" -l:libelf.so.1 -o postlink
./postlink pad_av.elf
sha256sum pad_av.elf > unchanged
if [[ "${HB_PAD_AV_CHECK_PREPARATION:-0}" == 1 ]];then
    HB_PAD_AV_INPUT_ELF="$d/pad_av.elf" HB_PAD_AV_PREPARE_ONLY=1 bash "$root/ios/build-ipa.sh" "$d/prep"
    python3 -B "$root/ios/pad_av_assets.py" verify pad_av.elf "$d/prep/pad-av-prepared/pad-av-manifest.json"
    cp "$d/prep/pad-av-prepared/guest.c" guest.c
else
    python3 -B "$root/tools/ppu_aot.py" pad_av.elf --entry-format opd32 --bind-homebrew -o guest.c
fi
"${HB_ABI_TEST_CC:-${CC:-cc}}" -std=c11 -O2 -pedantic -Wall -Wextra -Werror \
    -I "$root/runtime" -I "$root/runtime/cell" -I "$root/ios" guest.c "$root/runtime/ppu.c" \
    "$root/runtime/cell/"{lv2,ppu_lv2,rofs,spu,spu_elf,pad,ppu_pad}.c \
    "$root/ios/"{GuestBridge,RSXQueue,RSXArrays,RSXScene,RSXClear}.c \
    "$root/examples/psl1ght_pad_av_probe.c" -lm -o run
hb_abi_run ./run observed.av
python3 -B "$root/examples/check_pad_av.py" observed.av
sha256sum -c unchanged
if [[ -n "${HB_PAD_AV_OUTPUT:-}" ]];then
    install -m 644 pad_av.elf observed.av "$HB_PAD_AV_OUTPUT"
fi
