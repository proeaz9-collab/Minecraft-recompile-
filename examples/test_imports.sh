#!/usr/bin/env bash
set -euo pipefail
cd "$(dirname "$0")/.."
source examples/abi_target.sh
d="$(mktemp -d)"; trap 'rm -rf "$d"' EXIT
"${PPC_AS:-powerpc64-linux-gnu-as}" -a64 examples/import_guest.s -o "$d/g.o"
"${PPC_LD:-powerpc64-linux-gnu-ld}" -e entry_opd -static "$d/g.o" -o "$d/g.elf"
python3 -B tools/ppu_aot.py "$d/g.elf" --entry-format opd32 --bind-sysfs -o "$d/g.c"
"${HB_ABI_TEST_CC:-${CC:-cc}}" -std=c11 -pedantic -Wall -Wextra -Werror -I runtime -I runtime/cell \
    "$d/g.c" runtime/ppu.c runtime/cell/{lv2,ppu_lv2,rofs,spu,spu_elf}.c examples/import_probe.c -o "$d/check"
hb_abi_run "$d/check"
# Unsupported NID and module fail at bind time, and the original source ELF is untouched.
python3 -B - "$d/g.elf" "$d" <<'PY'
from pathlib import Path
import sys
p=Path(sys.argv[1]); data=p.read_bytes(); d=Path(sys.argv[2])
for tag,old,new in [('nid',bytes.fromhex('4d5ff8e22cb51f0d'),bytes.fromhex('111111112cb51f0d')),
                     ('module',b'sys_fs\0',b'non_fs\0')]:
    assert data.count(old)==1
    (d/(tag+'.elf')).write_bytes(data.replace(old,new))
PY
for variant in nid module; do
  if python3 -B tools/ppu_aot.py "$d/$variant.elf" --entry-format opd32 --bind-sysfs -o "$d/fail.c" 2>"$d/log"; then exit 1; fi
  grep -Eq 'unsupported (sys_fs import|import module)' "$d/log"
done

# Independently assembled two-module guest: reverse records and permute slots.
"${PPC_AS:-powerpc64-linux-gnu-as}" -a64 examples/pad_import_guest.s -o "$d/p.o"
"${PPC_LD:-powerpc64-linux-gnu-ld}" -e pad_entry -static "$d/p.o" -o "$d/p.elf"
if python3 -B tools/ppu_aot.py "$d/p.elf" --entry-format opd32 --bind-sysfs -o "$d/fail.c" 2>"$d/log"; then exit 1; fi
grep -q 'unsupported import module' "$d/log"
python3 -B tools/ppu_aot.py "$d/p.elf" --entry-format opd32 --bind-homebrew -o "$d/p.c"
"${HB_ABI_TEST_CC:-${CC:-cc}}" -std=c11 -pedantic -Wall -Wextra -Werror -I runtime -I runtime/cell -I ios \
    "$d/p.c" runtime/ppu.c runtime/cell/{lv2,ppu_lv2,rofs,spu,spu_elf,pad,ppu_pad}.c \
    ios/{GuestBridge,RSXClear,RSXScene,RSXQueue,RSXArrays}.c examples/pad_import_probe.c -lm -o "$d/pad"
hb_abi_run "$d/pad"
