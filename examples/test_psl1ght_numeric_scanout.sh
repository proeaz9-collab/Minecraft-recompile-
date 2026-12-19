#!/usr/bin/env bash
# Original ELF + public PSL1GHT stubs, compared with an independent PPC kernel
# oracle. Linux host test, not an iPhone run or a commercial game.
set -euo pipefail
cd "$(dirname "$0")/.."; root="$PWD"; d="$(mktemp -d)"; trap 'rm -rf "$d"' EXIT
source examples/abi_target.sh
sdk="${HB_PSL1GHT_CACHE:-$d/upstream}"
python3 -B tools/fetch_psl1ght_fixture.py "$sdk"
sdk="$(cd "$sdk" && pwd)"
as="${PPC_AS:-powerpc64-linux-gnu-as}";ld="${PPC_LD:-powerpc64-linux-gnu-ld}"
clang="${PPC_CLANG:-clang}"; qemu="${QEMU_PPC64:-qemu-ppc64}"
src="$root/examples/psl1ght_numeric_scanout_guest.c"
opts=(--target=powerpc64-linux-gnu -mcpu=970 -O1 -ffreestanding -ffp-contract=fast -fno-addrsig -fno-stack-protector -fno-pic)
cd "$d"
for spec in 'ppu/crt/crt0.S crt0' 'ppu/crt/lv2-sprx.S meta'; do
    read -r input object <<< "$spec"
    cpp -P -x assembler-with-cpp -D__ASSEMBLY__ -I"$sdk" "$sdk/$input" "$object.s"
    "$as" -mcell -mregnames -a64 "$object.s" -o "$object.o"
done
for lib in libsysfs libgcm_sys; do
    cpp -P -x assembler-with-cpp -D__ASSEMBLY__ -I"$sdk" -I"$sdk/ppu/sprx/$lib" \
        "$sdk/ppu/sprx/common/exports.S" "$lib.s"
    "$as" -mcell -mregnames -a64 "$lib.s" -o "$lib.o"
done
"$clang" "${opts[@]}" -mabi=elfv1 -S "$src" -o guest.s
# Clang may fold the subtractend sign and select a fused add.
for op in dcbz divw divwu fmuls 'f(n)?m(add|sub)s' 'f(n)?m(add|sub)';do
    grep -Eq "^[[:space:]]*$op[[:space:]]" guest.s || { echo "missing guest operation: $op" >&2; exit 1; }
done
"$as" -a64 guest.s -o guest.o
"$ld" --gc-sections -m elf64ppc -T "$sdk/ppu/crt/lv2.ld" crt0.o guest.o libsysfs.o libgcm_sys.o meta.o -o numeric.elf
"${CC:-cc}" -O2 "$sdk/tools/sprxlinker/linker.c" -l:libelf.so.1 -o postlink
./postlink numeric.elf
sha256sum numeric.elf > unchanged
python3 -B "$root/tools/ppu_aot.py" numeric.elf --entry-format opd32 --bind-homebrew -o numeric.c
sha256sum -c unchanged
"${HB_ABI_TEST_CC:-${CC:-cc}}" -std=c11 -Wall -Wextra -Werror -pedantic -I "$root/runtime" -I "$root/runtime/cell" -I "$root/ios" \
    numeric.c "$root/runtime/ppu.c" "$root/runtime/cell/"{lv2,ppu_lv2,rofs,spu,spu_elf,pad,ppu_pad}.c \
    "$root/ios/"{GuestBridge,RSXQueue,RSXArrays,RSXScene,RSXClear}.c "$root/examples/psl1ght_numeric_scanout_probe.c" -lm -o host

# Linux-only read/write/exit adapter; never passed to the AOT translator.
cat > ref.s <<'ASM'
.abiversion 2
.text
.globl ppc_ref_start
.type ppc_ref_start,@function
ppc_ref_start:
    lis 12,guest_entry@ha
    addi 12,12,guest_entry@l
    mtctr 12
    bctrl
    li 0,1
    sc
.size ppc_ref_start,.-ppc_ref_start
.globl numeric_read
.type numeric_read,@function
numeric_read:
    mr 5,4
    mr 4,3
    li 3,0
    li 0,3
    sc
    blr
.globl numeric_write
.type numeric_write,@function
numeric_write:
    mr 5,4
    mr 4,3
    li 3,1
    li 0,4
    sc
    blr
.section .note.GNU-stack,"",@progbits
ASM
"$clang" "${opts[@]}" -mabi=elfv2 -DHB_NUMERIC_REFERENCE -S "$src" -o ref_guest.s
"$as" -a64 ref_guest.s -o ref_guest.o
"$as" -a64 ref.s -o ref.o
"$ld" -e ppc_ref_start -static ref.o ref_guest.o -o reference.elf
python3 -B - <<'PY'
import struct
from pathlib import Path
f=(1+2**-13,1-2**-13)
d=(1+2**-27,1-2**-27)
for name, bias, span, sf, df in [
    ('base',-20,7,f,d),('integer',-30,3,f,d),
    ('single',-20,7,(1,1),d),('double',-20,7,f,(1,1)),
]:
    Path(name+'.bin').write_bytes(struct.pack('>iIffdd',bias,span,*sf,*df))
PY
sha256sum *.bin > inputs.sha256
for case in base integer single double; do
    rc=0
    "$qemu" -cpu power8 ./reference.elf <"$case.bin" >"$case.reference.argb" || rc=$?
    test "$rc" -eq 42
    hb_abi_run ./host "$case.bin" "$case.host.argb"
    cmp "$case.reference.argb" "$case.host.argb"
done
sha256sum -c inputs.sha256
python3 -B - <<'PY'
from pathlib import Path
def pixels(name):
    data=Path(name+'.host.argb').read_bytes()
    assert len(data)==2*16*9*4
    return [tuple(data[i:i+4]) for i in range(0,len(data),4)]
base,integer,single,double=map(pixels,('base','integer','single','double'))
assert base[:144]!=base[144:]
for i,(p,q,s,d) in enumerate(zip(base,integer,single,double,strict=True)):
    x,y=i%16,(i%144)//16
    if x in (0,15) or y in (0,8):
        assert p==q==s==d==(0,0,0,0)
        continue
    a,r,g,b=p
    assert a==255 and s==(a,r-19,g,b) and d==(a,r,g-23,b)
    assert q[0]==255 and q[1]==r-8
print("Two public GCM frames on four original inputs; all 1152 pixels match independent PowerPC output.")
PY
if [[ -n "${HB_NUMERIC_SCANOUT_OUTPUT:-}" ]];then
    cp numeric.elf *.host.argb "$HB_NUMERIC_SCANOUT_OUTPUT/"
fi
