#!/usr/bin/env bash
# CPU only: original homebrew AOT frame through guest imports and RSX queue.
# Compile once, repeat with HB_BENCH_RUNNER or directly; never infer iPhone FPS.
set -euo pipefail
cd "$(dirname "$0")/.."
out="${1:?usage: bash examples/bench_indexed_scene.sh OUTPUT_DIRECTORY [FRAMES]}"
mkdir -p "$out"
out="$(cd "$out" && pwd)"
python3 -B ios/make_scene_demo.py "$out/scene.elf" --public-gcm --indexed --arrays --queue --pad-imports --imports --opd32 --fifo --streaming --asset "$out/scene.mesh"
python3 -B tools/ppu_aot.py "$out/scene.elf" --entry-format opd32 --bind-homebrew -o "$out/scene.c"
flags=()
if [[ "${HB_BENCH_GPROF:-0}" == 1 ]];then flags+=(-pg);fi
"${CC:-cc}" -O2 -std=c11 -pedantic -Wall -Wextra -Werror "${flags[@]}" -I runtime -I runtime/cell -I ios \
    runtime/ppu.c runtime/cell/{lv2,ppu_lv2,spu,spu_elf,rofs,pad,ppu_pad}.c \
    ios/{RSXArrays,RSXQueue,GuestBridge,RSXClear,RSXScene}.c "$out/scene.c" examples/bench_indexed_scene.c -lm -o "$out/bench-indexed"
cd "$out"
if [[ -n "${HB_BENCH_RUNNER:-}" ]];then
    "$HB_BENCH_RUNNER" "$out/bench-indexed" "$out/scene.mesh" "${2:-20000}"
else
    "$out/bench-indexed" "$out/scene.mesh" "${2:-20000}"
fi
