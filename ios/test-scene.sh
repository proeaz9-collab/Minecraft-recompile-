#!/usr/bin/env bash
set -euo pipefail
cd "$(dirname "$0")/.."
d="$(mktemp -d)"
trap 'rm -rf "$d"' EXIT
"${CC:-cc}" -std=c11 -pedantic -Wall -Wextra -Werror -I ios ios/RSXScene.c ios/RSXImmediateTest.c -o "$d/packet"
"$d/packet"
for mode in normal corrupt streaming assets fifo fifo-corrupt; do
    guest_flags=()
    native_flags=()
    entry_format=auto; import_flags=()
    if [[ "$mode" == corrupt ]]; then guest_flags=(--corrupt); native_flags=(-DEXPECT_SCENE_FAULT); fi
    if [[ "$mode" == streaming ]]; then guest_flags=(--streaming); native_flags=(-DEXPECT_STREAM); fi
    if [[ "$mode" == assets ]]; then guest_flags=(--pad-imports --imports --opd32 --fifo --streaming --asset "$d/scene.mesh"); native_flags=(-DEXPECT_ASSETS); entry_format=opd32; import_flags=(--bind-homebrew); fi
    if [[ "$mode" == fifo ]]; then guest_flags=(--fifo --streaming); native_flags=(-DEXPECT_STREAM); fi
    if [[ "$mode" == fifo-corrupt ]]; then guest_flags=(--fifo --corrupt); native_flags=(-DEXPECT_SCENE_FAULT); fi
    python3 -B ios/make_scene_demo.py "$d/scene.elf" ${guest_flags[@]+"${guest_flags[@]}"}
    python3 -B tools/ppu_aot.py "$d/scene.elf" --entry-format "$entry_format" ${import_flags[@]+"${import_flags[@]}"} -o "$d/scene.c"
    "${CC:-cc}" -std=c11 -pedantic -Wall -Wextra -Werror -I runtime -I runtime/cell -I ios \
        ${native_flags[@]+"${native_flags[@]}"} runtime/ppu.c runtime/cell/lv2.c runtime/cell/ppu_lv2.c runtime/cell/rofs.c runtime/cell/pad.c runtime/cell/ppu_pad.c \
        ios/GuestBridge.c ios/RSXClear.c ios/RSXScene.c ios/SceneProbe.c "$d/scene.c" -lm -o "$d/scene"
    if [[ "$mode" == assets ]]; then "$d/scene" "$d/scene.mesh"; else "$d/scene"; fi
done
echo "Validated direct RSX method packets and translated guest FIFO: geometry, camera, asset response, rejected tails."
