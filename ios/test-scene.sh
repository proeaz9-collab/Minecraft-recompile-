#!/usr/bin/env bash
set -euo pipefail
cd "$(dirname "$0")/.."
d="$(mktemp -d)"
trap 'rm -rf "$d"' EXIT
for mode in normal corrupt streaming; do
    guest_flags=()
    native_flags=()
    if [[ "$mode" == corrupt ]]; then guest_flags=(--corrupt); native_flags=(-DEXPECT_SCENE_FAULT); fi
    if [[ "$mode" == streaming ]]; then guest_flags=(--streaming); native_flags=(-DEXPECT_STREAM); fi
    python3 -B ios/make_scene_demo.py "$d/scene.elf" ${guest_flags[@]+"${guest_flags[@]}"}
    python3 -B tools/ppu_aot.py "$d/scene.elf" -o "$d/scene.c"
    "${CC:-cc}" -std=c11 -pedantic -Wall -Wextra -Werror -I runtime -I runtime/cell -I ios \
        ${native_flags[@]+"${native_flags[@]}"} runtime/ppu.c runtime/cell/lv2.c runtime/cell/ppu_lv2.c \
        ios/GuestBridge.c ios/RSXClear.c ios/RSXScene.c ios/SceneProbe.c "$d/scene.c" -lm -o "$d/scene"
    "$d/scene"
done
echo "Translated guest emits valid colored triangles, moves them by input, and rolls back malformed packets."
