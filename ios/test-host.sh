#!/usr/bin/env bash
set -euo pipefail
cd "$(dirname "$0")"
d="$(mktemp -d)"
trap 'rm -rf "$d"' EXIT
"${CC:-cc}" -std=c11 -Wall -Wextra -Werror -pedantic HostSurface.c RSXClear.c HostSurfaceTest.c -lm -o "$d/host-test"
"$d/host-test"
cd ..
for mode in normal bad-length bad-address late-fault; do
    python3 -B ios/make_bridge_demo.py "$d/bridge.elf" --mode "$mode"
    python3 -B tools/ppu_aot.py "$d/bridge.elf" -o "$d/guest.c"
    flags=()
    if [[ "$mode" != normal ]]; then flags+=(-DEXPECT_GUEST_FAULT); fi
    "${CC:-cc}" -std=c11 -Wall -Wextra -Werror -pedantic ${flags[@]+"${flags[@]}"} \
        -I runtime -I runtime/cell -I ios runtime/ppu.c runtime/cell/lv2.c runtime/cell/ppu_lv2.c runtime/cell/spu.c runtime/cell/spu_elf.c runtime/cell/rofs.c runtime/cell/pad.c runtime/cell/ppu_pad.c \
        ios/RSXClear.c ios/RSXScene.c ios/RSXArrays.c ios/RSXQueue.c ios/GuestBridge.c ios/GuestBridgeTest.c "$d/guest.c" -lm -o "$d/guest-bridge-test"
    "$d/guest-bridge-test"
done
echo "Translated PPC64 guest bridge passed: input, clear, tone and fault rollback."
