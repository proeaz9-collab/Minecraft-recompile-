#!/usr/bin/env bash
# Compile the identical prepared C and run the real portable display bridge.
set -euo pipefail
cd "$(dirname "$0")/.."
source examples/abi_target.sh
export HB_VMX_FRAME_INPUT_DIR="${HB_VMX_FRAME_INPUT_DIR:?set to one original VMX frame input directory}"
out="${1:-build/vmx-frame-portable}"
mkdir -p "$out"
out="$(cd "$out" && pwd)"
HB_VMX_FRAME_PREPARE_ONLY=1 bash ios/build-ipa.sh "$out"
p="$out/vmx-frame-prepared"
"${HB_ABI_TEST_CC:-${CC:-cc}}" -std=c11 -pedantic -Wall -Wextra -Werror -I runtime -I runtime/cell -I ios \
    "$p/guest.c" runtime/ppu.c runtime/cell/{lv2,ppu_lv2,rofs,spu,spu_elf,pad,ppu_pad}.c \
    ios/{GuestBridge,RSXQueue,RSXArrays,RSXScene,RSXClear}.c examples/psl1ght_vmx_frame_probe.c \
    -lm -o "$out/vmx-frame-host"
hb_abi_run "$out/vmx-frame-host" "$p/vmx-frame.rgba" "$out/vmx-frame.argb"
python3 -B ios/vmx_frame_assets.py verify "$HB_VMX_FRAME_INPUT_DIR" "$p" --frame "$out/vmx-frame.argb"
