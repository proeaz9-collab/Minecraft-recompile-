#!/usr/bin/env bash
# Portable preparation and verification. Does not produce or run an Apple binary.
set -euo pipefail
cd "$(dirname "$0")/.."
export HB_ALPHA_INPUT_ELF="${HB_ALPHA_INPUT_ELF:?set to the original alpha.elf from examples/test_psl1ght.sh}"
out="${1:-build/alpha-portable}"
mkdir -p "$out"
out="$(cd "$out" && pwd)"
HB_ALPHA_PREPARE_ONLY=1 bash ios/build-ipa.sh "$out"
p="$out/alpha-prepared"
python3 -B ios/alpha_assets.py verify-manifest "$p/alpha-manifest.json"
"${CC:-cc}" -std=c11 -pedantic -Wall -Wextra -Werror -I runtime -I runtime/cell -I ios \
    "$p/guest.c" runtime/ppu.c runtime/cell/{lv2,ppu_lv2,rofs,spu,spu_elf,pad,ppu_pad}.c \
    ios/{GuestBridge,RSXQueue,RSXArrays,RSXScene,RSXClear,AlphaHost,HostSurface}.c \
    examples/psl1ght_alpha_probe.c -lm -o "$out/alpha-portable-host"
export HB_ALPHA_FRAMES="$out"
if [[ -n "${HB_ALPHA_TEST_RUNNER:-}" ]];then
    "$HB_ALPHA_TEST_RUNNER" "$out/alpha-portable-host"
else
    "$out/alpha-portable-host"
fi
"${HB_VERIFY_PYTHON:-python3}" -B ios/verify_alpha_evidence.py local "$out"
