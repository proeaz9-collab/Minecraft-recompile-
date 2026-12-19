#!/usr/bin/env bash
# End-to-end original fixture, no Apple tools or imported title.
set -euo pipefail
cd "$(dirname "$0")/.."
d="$(mktemp -d)"; trap 'rm -rf "$d"' EXIT
for mode in normal bad-elf bad-size readonly overlap outside repeat-get wrong-reply wrong-stop no-put late-opcode stall budget duplicate;do
    python3 -B ios/make_spu_job_demo.py "$d/ppu.elf" --mode "$mode" --spu-elf "$d/spu.elf"
    sha256sum "$d/ppu.elf" "$d/spu.elf" > "$d/check"
    python3 -B tools/ppu_aot.py "$d/ppu.elf" -o "$d/guest.c"
    "${CC:-cc}" -std=c11 -pedantic -Wall -Wextra -Werror -DHB_TEST_SPU -I runtime -I runtime/cell -I ios \
        "$d/guest.c" runtime/ppu.c runtime/cell/{lv2,ppu_lv2,rofs,pad,ppu_pad,spu,spu_elf,hb_spu_job}.c \
        ios/{GuestBridge,RSXQueue,RSXClear,RSXArrays,RSXScene}.c examples/ppu_spu_job_probe.c -lm -o "$d/native"
    if [[ -n "${HB_RUNNER:-}" ]];then "$HB_RUNNER" "$d/native" "$mode";else "$d/native" "$mode";fi
    sha256sum -c "$d/check" >/dev/null
    if [[ "$mode" == normal && -n "${HB_SPU_OUTPUT_DIR:-}" ]];then
        cp "$d/"{ppu.elf,spu.elf} "$HB_SPU_OUTPUT_DIR/"
    fi
done
