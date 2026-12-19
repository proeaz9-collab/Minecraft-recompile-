#!/usr/bin/env bash
set -euo pipefail
cd "$(dirname "$0")/.."
d="$(mktemp -d)"
trap 'rm -rf "$d"' EXIT
"${CC:-cc}" -std=c11 -pedantic -Wall -Wextra -Werror -I ios ios/RSXScene.c ios/RSXImmediateTest.c -o "$d/packet"
"$d/packet"
"${CC:-cc}" -std=c11 -pedantic -Wall -Wextra -Werror -I ios -I runtime \
  runtime/ppu.c ios/{RSXQueue,RSXQueueTest,RSXScene,RSXClear,RSXArrays}.c -o "$d/queue"
"$d/queue"
"${CC:-cc}" -std=c11 -pedantic -Wall -Wextra -Werror -I ios -I runtime \
  runtime/ppu.c ios/{RSXQueue,GcmBootstrapTest,RSXScene,RSXClear,RSXArrays}.c -o "$d/gcm"
"$d/gcm"
"${CC:-cc}" -std=c11 -pedantic -Wall -Wextra -Werror -I ios -I runtime \
  runtime/ppu.c ios/{RSXQueue,RSXArrayTest,RSXScene,RSXClear,RSXArrays}.c -o "$d/arrays"
"$d/arrays"
for mode in normal corrupt streaming assets array-assets fifo fifo-corrupt queue-corrupt array-corrupt indexed-assets indexed-corrupt indexed-range indexed-public; do
    guest_flags=()
    native_flags=()
    entry_format=auto; import_flags=()
    if [[ "$mode" == corrupt ]]; then guest_flags=(--corrupt); native_flags=(-DEXPECT_SCENE_FAULT); fi
    if [[ "$mode" == streaming ]]; then guest_flags=(--streaming); native_flags=(-DEXPECT_STREAM); fi
    if [[ "$mode" == assets ]]; then guest_flags=(--queue --pad-imports --imports --opd32 --fifo --streaming --asset "$d/scene.mesh"); native_flags=(-DEXPECT_ASSETS); entry_format=opd32; import_flags=(--bind-homebrew); fi
    if [[ "$mode" == queue-corrupt ]]; then guest_flags=(--queue --pad-imports --imports --opd32 --fifo --streaming --corrupt --asset "$d/scene.mesh"); native_flags=(-DEXPECT_QUEUE_FAULT); entry_format=opd32; import_flags=(--bind-homebrew); fi
    if [[ "$mode" == array-* || "$mode" == indexed-* ]]; then
        guest_flags=(--arrays --queue --pad-imports --imports --opd32 --fifo --streaming --asset "$d/scene.mesh")
        native_flags=(-DEXPECT_ASSETS -DEXPECT_ARRAYS);entry_format=opd32;import_flags=(--bind-homebrew)
        if [[ "$mode" == indexed-* ]]; then guest_flags+=(--indexed); native_flags+=(-DEXPECT_INDEXED); fi
        if [[ "$mode" == indexed-public ]]; then guest_flags+=(--public-gcm); native_flags+=(-DEXPECT_GCM);fi
        if [[ "$mode" == indexed-corrupt ]]; then guest_flags+=(--corrupt);native_flags=(-DEXPECT_ASSET_REJECT);fi
        if [[ "$mode" == indexed-range ]]; then guest_flags+=(--bad-index-window);native_flags=(-DEXPECT_QUEUE_FAULT);fi
        if [[ "$mode" == array-corrupt ]]; then guest_flags+=(--corrupt);native_flags=(-DEXPECT_QUEUE_FAULT);fi
    fi
    if [[ "$mode" == fifo ]]; then guest_flags=(--fifo --streaming); native_flags=(-DEXPECT_STREAM); fi
    if [[ "$mode" == fifo-corrupt ]]; then guest_flags=(--fifo --corrupt); native_flags=(-DEXPECT_SCENE_FAULT); fi
    python3 -B ios/make_scene_demo.py "$d/scene.elf" ${guest_flags[@]+"${guest_flags[@]}"}
    python3 -B tools/ppu_aot.py "$d/scene.elf" --entry-format "$entry_format" ${import_flags[@]+"${import_flags[@]}"} -o "$d/scene.c"
    "${CC:-cc}" -std=c11 -pedantic -Wall -Wextra -Werror -I runtime -I runtime/cell -I ios \
        ${native_flags[@]+"${native_flags[@]}"} runtime/ppu.c runtime/cell/lv2.c runtime/cell/ppu_lv2.c runtime/cell/spu.c runtime/cell/spu_elf.c runtime/cell/rofs.c runtime/cell/pad.c runtime/cell/ppu_pad.c \
        ios/RSXArrays.c ios/RSXQueue.c ios/GuestBridge.c ios/RSXClear.c ios/RSXScene.c ios/SceneProbe.c "$d/scene.c" -lm -o "$d/scene"
    if [[ "$mode" == assets || "$mode" == queue-corrupt || "$mode" == array-* || "$mode" == indexed-* ]]; then "$d/scene" "$d/scene.mesh"; else "$d/scene"; fi
done
echo "Validated direct RSX method packets and translated guest FIFO: geometry, camera, asset response, rejected tails."
for mode in normal corrupt func write enable; do
    flags=();ccflags=()
    if [[ "$mode" == corrupt ]]; then flags+=(--corrupt);ccflags+=(-DEXPECT_DEPTH_FAULT);fi
    if [[ "$mode" == func || "$mode" == write || "$mode" == enable ]]; then flags+=(--bad-state "$mode");ccflags+=(-DEXPECT_DEPTH_FAULT);fi
    python3 -B ios/make_depth_demo.py "$d/depth.elf" ${flags[@]+"${flags[@]}"}
    python3 -B tools/ppu_aot.py "$d/depth.elf" -o "$d/depth.c"
    "${CC:-cc}" -std=c11 -pedantic -Wall -Wextra -Werror -I runtime -I runtime/cell -I ios \
      ${ccflags[@]+"${ccflags[@]}"} runtime/ppu.c runtime/cell/{lv2,ppu_lv2,rofs,spu,spu_elf,pad,ppu_pad}.c \
      ios/{RSXArrays,RSXQueue,GuestBridge,RSXClear,RSXScene,DepthProbe}.c "$d/depth.c" -lm -o "$d/depth"
    "$d/depth"
done
