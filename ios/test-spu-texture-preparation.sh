#!/usr/bin/env bash
# Portable preparation and verification only: no Apple binaries or rendering.
set -euo pipefail
cd "$(dirname "$0")/.."
export HB_SPU_TEXTURE_INPUT_DIR="${HB_SPU_TEXTURE_INPUT_DIR:?set the absolute original fixture directory}"
out="${1:-build/spu-texture-local}"
flags=()
case "${HB_SPU_TEXTURE_CASE:-indexed}" in
    indexed) ;;
    mailbox) flags=(--mailbox) ;;
    *) echo 'HB_SPU_TEXTURE_CASE must be indexed or mailbox.' >&2;exit 2 ;;
esac
mkdir -p "$out"
out="$(cd "$out" && pwd)"
HB_SPU_TEXTURE_PREPARE_ONLY=1 bash ios/build-ipa.sh "$out"
prepared="$out/spu-texture-prepared"
python3 -B ios/spu_texture_assets.py ${flags[@]+"${flags[@]}"} verify "$prepared/spu_texture.elf" "$prepared"
"${CC:-cc}" -std=c11 -pedantic -Wall -Wextra -Werror -I runtime -I runtime/cell -I ios \
    "$prepared/guest.c" runtime/ppu.c runtime/cell/{lv2,ppu_lv2,rofs,spu,spu_elf,pad,ppu_pad}.c \
    ios/{GuestBridge,RSXQueue,RSXArrays,RSXScene,RSXClear,HostSurface,SPUTextureHost}.c \
    examples/psl1ght_spu_texture_probe.c -lm -o "$out/spu_texture_host"
export HB_SPU_TEXTURE_FRAMES="$out" HB_SPU_TEXTURE_BGRA=1
if [[ -n "${HB_SPU_TEXTURE_RUNNER:-}" ]];then
    "$HB_SPU_TEXTURE_RUNNER" "$out/spu_texture_host" "$prepared/texture_worker.elf" "$prepared/texture.hbpack" ${flags[@]+"${flags[@]}"}
else
    "$out/spu_texture_host" "$prepared/texture_worker.elf" "$prepared/texture.hbpack" ${flags[@]+"${flags[@]}"}
fi
"${HB_VERIFY_PYTHON:-python3}" -B ios/check_spu_texture_local.py ${flags[@]+"${flags[@]}"} "$out"
