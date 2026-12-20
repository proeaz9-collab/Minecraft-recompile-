#!/usr/bin/env bash
# Platform-independent restart and rollback test for the original save probe.
set -euo pipefail
cd "$(dirname "$0")/..";root="$PWD"
source examples/abi_target.sh
d="$(mktemp -d)";trap 'rm -rf "$d"' EXIT
sdk="${HB_PSL1GHT_CACHE:-$d/upstream}"
python3 -B tools/fetch_psl1ght_fixture.py "$sdk"
sdk="$(cd "$sdk" && pwd)"
as="${PPC_AS:-powerpc64-linux-gnu-as}";ld="${PPC_LD:-powerpc64-linux-gnu-ld}"
if [[ -n "${HB_SAVE_OUTPUT:-}" ]];then output="$(cd "$HB_SAVE_OUTPUT" && pwd)";fi
cd "$d"
for spec in 'ppu/sprx/common/exports.S stubs' 'ppu/crt/crt0.S crt0' 'ppu/crt/lv2-sprx.S meta';do
    read -r input dest <<< "$spec"
    cpp -P -x assembler-with-cpp -D__ASSEMBLY__ -I"$sdk" -I"$sdk/ppu/sprx/libsysfs" "$sdk/$input" "$dest.s"
    "$as" -mcell -mregnames -a64 "$dest.s" -o "$dest.o"
done
"${PPC_CLANG:-clang}" --target=powerpc64-linux-gnu -mabi=elfv1 -mcpu=970 -mno-altivec -O1 -ffreestanding     -fno-addrsig -fno-stack-protector -fno-pic -S "$root/examples/psl1ght_save_guest.c" -o save.s
"$as" -a64 save.s -o save.o
"$ld" --gc-sections -m elf64ppc -T "$sdk/ppu/crt/lv2.ld" crt0.o save.o stubs.o meta.o -o save.elf
"${CC:-cc}" -O2 "$sdk/tools/sprxlinker/linker.c" -l:libelf.so.1 -o postlink
./postlink save.elf
sha256sum save.elf > unchanged
python3 -B "$root/tools/ppu_aot.py" save.elf --entry-format opd32 --bind-sysfs -o guest.c
"${HB_ABI_TEST_CC:-${CC:-cc}}" -std=c11 -O2 -pedantic -Wall -Wextra -Werror     -I "$root/runtime" -I "$root/runtime/cell" -I "$root/ios" guest.c "$root/runtime/ppu.c"     "$root/runtime/cell/"{lv2,ppu_lv2,rofs,spu,spu_elf,pad,ppu_pad}.c     "$root/ios/"{GuestBridge,GuestSave,RSXQueue,RSXArrays,RSXScene,RSXClear}.c     "$root/examples/psl1ght_save_probe.c" -lm -o run
mkdir -m 700 save-root frame-root backend-control
test "$(hb_abi_run ./run read save-root)" = 0
test ! -e save-root/state.bin
test "$(hb_abi_run ./run write save-root)" = 1
test "$(hb_abi_run ./run read save-root)" = 1
cp save-root/state.bin committed-1
test "$(hb_abi_run ./run fault save-root)" = "rolled back after yield"
cmp save-root/state.bin committed-1
test "$(hb_abi_run ./run read save-root)" = 1
test "$(hb_abi_run ./run write save-root)" = 2
test "$(hb_abi_run ./run read save-root)" = 2
test "$(hb_abi_run ./run frame frame-root)" = "committed before next frame"
test "$(hb_abi_run ./run read frame-root)" = 1
cmp frame-root/state.bin committed-1
printf 'untouched' > backend-control/protected-local-control
test "$(hb_abi_run ./run commit-fails backend-control)" = "write refused"
test "$(cat backend-control/protected-local-control)" = untouched
test -L backend-control/state.bin
test "$(hb_abi_run ./run reject backend-control)" = rejected
ln -s save-root linked-root
test "$(hb_abi_run ./run reject linked-root)" = rejected
test -z "$(find . -name '.stage-*' -print)"
python3 -B - <<'PY'
from pathlib import Path
import stat
import struct
for path, count in ((Path("committed-1"),1),(Path("save-root/state.bin"),2)):
    expected=struct.pack(">IIII",0x48534231,count,0,0xffffffff ^ count)
    assert path.read_bytes()==expected, path
    assert stat.S_IMODE(path.stat().st_mode)==0o600, path
assert sorted(p.name for p in Path("save-root").iterdir()) == ["state.bin"]
PY
sha256sum -c unchanged
printf '%s\n' 'Fresh processes restored 0 -> 1 -> 2; guest fault and backing-file failure preserved committed data.'
if [[ -n "${output:-}" ]];then install -m 644 save.elf save-root/state.bin "$output";fi
