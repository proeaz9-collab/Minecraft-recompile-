#!/usr/bin/env bash
# Build the original PPC64 program and two synthetic 64-byte resources.
set -euo pipefail
cd "$(dirname "$0")/.."; root="$PWD"
out="${1:-build/vmx-frame-inputs}"
mkdir -p "$out"
out="$(cd "$out" && pwd)"
d="$(mktemp -d)";trap 'rm -rf "$d"' EXIT
sdk="${HB_PSL1GHT_CACHE:-$d/upstream}"
python3 -B tools/fetch_psl1ght_fixture.py "$sdk"
sdk="$(cd "$sdk" && pwd)"
as="${PPC_AS:-powerpc64-linux-gnu-as}"; ld="${PPC_LD:-powerpc64-linux-gnu-ld}"
cd "$d"
for spec in 'ppu/crt/crt0.S crt0' 'ppu/crt/lv2-sprx.S meta'; do
    read -r input object <<< "$spec"
    cpp -P -x assembler-with-cpp -D__ASSEMBLY__ -I"$sdk" "$sdk/$input" "$object.s"
    "$as" -mcell -mregnames -a64 "$object.s" -o "$object.o"
done
for lib in libsysfs libgcm_sys;do
    cpp -P -x assembler-with-cpp -D__ASSEMBLY__ -I"$sdk" -I"$sdk/ppu/sprx/$lib" \
        "$sdk/ppu/sprx/common/exports.S" "$lib.s"
    "$as" -mcell -mregnames -a64 "$lib.s" -o "$lib.o"
done
"${PPC_CLANG:-clang}" --target=powerpc64-linux-gnu -mabi=elfv1 -mcpu=970 -maltivec -O1 -ffreestanding \
    -fno-addrsig -fno-stack-protector -fno-pic -S "$root/examples/psl1ght_vmx_frame_guest.c" -o guest.s
for opcode in lvx stvx vaddubs vsububs vavgub;do
    grep -Eq "^[[:space:]]*$opcode[[:space:]]" guest.s
done
"$as" -a64 -mcell guest.s -o guest.o
"$ld" --gc-sections -m elf64ppc -T "$sdk/ppu/crt/lv2.ld" crt0.o guest.o libsysfs.o libgcm_sys.o meta.o -o vmx-frame.elf
"${CC:-cc}" -O2 "$sdk/tools/sprxlinker/linker.c" -l:libelf.so.1 -o postlink
./postlink vmx-frame.elf
mkdir -p "$out/day" "$out/night"
cp vmx-frame.elf "$out/day/"
cp vmx-frame.elf "$out/night/"
python3 -B - "$out" <<'PY'
import sys
from pathlib import Path
root=Path(sys.argv[1])
day=bytes((
  250,12,220,255,5,255,33,255,90,24,166,255,245,95,7,255,
  75,18,61,255,98,120,64,255,114,42,39,255,77,83,55,255,
  38,72,80,33,2,45,200,13,90,65,95,21,27,200,97,127,
  20,8,11,4,22,17,3,15,25,16,33,55,28,45,3,39,
))
night=bytearray(day)
night[0:3]=bytes((19,190,56))
night[16:19]=bytes((170,96,226))
for name,rgba in (("day",day),("night",night)):
    (root/name/"vmx-frame.rgba").write_bytes(rgba)
PY
echo "Prepared original input ELF and two RGBA fixture variants in $out"
