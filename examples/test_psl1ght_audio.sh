#!/usr/bin/env bash
# Original CellAudio PPU fixture through the same audio bridge used by the app.
set -euo pipefail
cd "$(dirname "$0")/..";root="$PWD"
source examples/abi_target.sh
d="$(mktemp -d)";trap 'rm -rf "$d"' EXIT
sdk="${HB_PSL1GHT_CACHE:-$d/upstream}"
python3 -B tools/fetch_psl1ght_fixture.py "$sdk" --audio
sdk="$(cd "$sdk" && pwd)"
as="${PPC_AS:-powerpc64-linux-gnu-as}";ld="${PPC_LD:-powerpc64-linux-gnu-ld}"
cd "$d"
for spec in 'ppu/sprx/common/exports.S stubs' 'ppu/crt/crt0.S crt0' 'ppu/crt/lv2-sprx.S meta';do
    read -r input output <<< "$spec"
    cpp -P -x assembler-with-cpp -D__ASSEMBLY__ -I"$sdk" -I"$sdk/ppu/sprx/libaudio" "$sdk/$input" "$output.s"
    "$as" -mcell -mregnames -a64 "$output.s" -o "$output.o"
done
"${CC:-cc}" -O2 "$sdk/tools/sprxlinker/linker.c" -l:libelf.so.1 -o postlink
for mode in audio late-fault unbound;do
    flags=();host_flags=()
    case "$mode" in
        late-fault) flags=(-DHB_AUDIO_LATE_FAULT);host_flags=(-DHB_AUDIO_EXPECT_FAULT) ;;
        unbound) flags=(-DHB_UNKNOWN_AUDIO) ;;
    esac
    "${PPC_CLANG:-clang}" --target=powerpc64-linux-gnu -mabi=elfv1 -mcpu=970 -mno-altivec -O1 -ffreestanding \
        -fno-addrsig -fno-stack-protector -fno-pic "${flags[@]}" -S "$root/examples/psl1ght_audio_guest.c" -o guest.s
    "$as" -a64 guest.s -o guest.o
    "$ld" --gc-sections -m elf64ppc -T "$sdk/ppu/crt/lv2.ld" crt0.o guest.o stubs.o meta.o -o "$mode.elf"
    ./postlink "$mode.elf"
    sha256sum "$mode.elf" > unchanged
    if [[ "$mode" == unbound ]];then
        if python3 -B "$root/tools/ppu_aot.py" "$mode.elf" --entry-format opd32 --bind-homebrew -o unbound.c 2>reject;then
            echo 'An unsupported CellAudio import was accepted' >&2;exit 1
        fi
        grep -F 'unsupported cellAudio import 0x74a66af0' reject
        test ! -e unbound.c
        continue
    fi
    python3 -B "$root/tools/ppu_aot.py" "$mode.elf" --entry-format opd32 --bind-homebrew -o guest.c
    "${HB_ABI_TEST_CC:-${CC:-cc}}" -std=c11 -O2 -pedantic -Wall -Wextra -Werror "${host_flags[@]}" \
        -I "$root/runtime" -I "$root/runtime/cell" -I "$root/ios" guest.c "$root/runtime/ppu.c" \
        "$root/runtime/cell/"{lv2,ppu_lv2,rofs,spu,spu_elf,pad,ppu_pad}.c \
        "$root/ios/"{GuestBridge,RSXQueue,RSXArrays,RSXScene,RSXClear}.c \
        "$root/examples/psl1ght_audio_probe.c" -lm -o run
    hb_abi_run ./run
    sha256sum -c unchanged
    if [[ "$mode" == audio && -n "${HB_AUDIO_TEST_ELF:-}" ]];then cp "$mode.elf" "$HB_AUDIO_TEST_ELF";fi
done
