#!/usr/bin/env bash
# Run the independently built, original eight-flip guest on a target host.
# Supply only the original readable ELF built by examples/test_psl1ght.sh.
# CC sets the target C compiler; HB_RUNNER can name e.g. qemu-aarch64.
set -euo pipefail
cd "$(dirname "$0")/.."
source examples/abi_target.sh
in="${1:?expected path to original eight-flip scanout ELF}"
[[ -f "$in" ]] || { echo "missing ELF: $in" >&2; exit 1; }
d="$(mktemp -d)"; trap 'rm -rf "$d"' EXIT
sha256sum "$in" > "$d/unchanged"
# Consume the actual preparation output that the native build uses.
HB_SCANOUT_INPUT_ELF="$in" HB_SCANOUT_PREPARE_ONLY=1 bash ios/build-ipa.sh "$d"
prepared="$d/scanout-prepared"
python3 -B ios/scanout_assets.py verify "$prepared/scanout-manifest.json" "$in"
"${HB_ABI_TEST_CC:-${CC:-cc}}" -O2 -std=c11 -pedantic -Wall -Wextra -Werror -I runtime -I runtime/cell -I ios \
    "$prepared/guest.c" runtime/ppu.c runtime/cell/{lv2,ppu_lv2,rofs,spu,spu_elf,pad,ppu_pad}.c \
    ios/{GuestBridge,RSXQueue,RSXArrays,RSXScene,RSXClear}.c examples/psl1ght_scanout_probe.c -lm -o "$d/probe"
if [[ -n "${HB_RUNNER:-}" ]];then "$HB_RUNNER" "$d/probe";else hb_abi_run "$d/probe";fi
sha256sum -c "$d/unchanged"
if [[ -n "${HB_PROBE_OUTPUT:-}" ]];then cp "$d/probe" "$HB_PROBE_OUTPUT";fi
