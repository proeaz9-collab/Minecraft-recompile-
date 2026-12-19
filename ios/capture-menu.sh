#!/usr/bin/env bash
# Capture the same CPU menu framebuffer that Main.m submits to Metal.
set -euo pipefail
cd "$(dirname "$0")/.."
out="${1:-build/menu}"
mkdir -p "$out"
d="$(mktemp -d)"
trap 'rm -rf "$d"' EXIT
python3 -B ios/make_bridge_demo.py "$d/menu.elf" --mode menu
python3 -B tools/ppu_aot.py "$d/menu.elf" -o "$d/menu.c"
"${CC:-cc}" -std=c11 -Wall -Wextra -Werror -pedantic -I runtime -I runtime/cell -I ios \
    runtime/ppu.c runtime/cell/lv2.c runtime/cell/ppu_lv2.c runtime/cell/spu.c runtime/cell/spu_elf.c runtime/cell/rofs.c runtime/cell/pad.c runtime/cell/ppu_pad.c ios/RSXClear.c ios/RSXScene.c ios/RSXArrays.c ios/RSXQueue.c ios/GuestBridge.c \
    ios/HomebrewMenu.c ios/MenuCapture.c "$d/menu.c" -lm -o "$d/capture"
"$d/capture" "$d/initial.ppm" "$d/run-probe.ppm" "$d/audio-probe.ppm"
python3 -B - "$d" "$out" <<'PY'
from pathlib import Path
import struct
import sys
import zlib

source,target=map(Path,sys.argv[1:])
def chunk(tag,payload):
    return struct.pack(">I",len(payload))+tag+payload+struct.pack(">I",zlib.crc32(tag+payload))
for stem in ("initial","run-probe","audio-probe"):
    ppm=(source/(stem+".ppm")).read_bytes()
    header=b"P6\n256 144\n255\n"
    assert ppm.startswith(header) and len(ppm)==len(header)+256*144*3
    data=ppm[len(header):]
    rows=b"".join(b"\0"+data[i:i+768] for i in range(0,len(data),768))
    png=b"\x89PNG\r\n\x1a\n"+chunk(b"IHDR",struct.pack(">IIBBBBB",256,144,8,2,0,0,0))
    png+=chunk(b"IDAT",zlib.compress(rows,9))+chunk(b"IEND",b"")
    (target/(stem+".png")).write_bytes(png)
assert len({(target/(stem+".png")).read_bytes() for stem in ("initial","run-probe","audio-probe")})==3
PY
echo "Captured translated homebrew menu frames: $out"
