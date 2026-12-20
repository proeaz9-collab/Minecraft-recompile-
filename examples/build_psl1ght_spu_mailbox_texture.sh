#!/usr/bin/env bash
# Fresh original PPC64/SPU ELFs and palette pack, no game data or Apple toolchain.
set -euo pipefail
cd "$(dirname "$0")/.."; root="$PWD"
out="${1:-build/spu-mailbox-inputs}"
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
"${PPC_CLANG:-clang}" --target=powerpc64-linux-gnu -mabi=elfv1 -mcpu=970 -mno-altivec -O1 \
    -ffreestanding -fno-addrsig -fno-stack-protector -fno-pic -DHB_TEXTURE_MAILBOX \
    -S "$root/examples/psl1ght_spu_texture_guest.c" -o guest.s
grep -Eq '^[[:space:]]*sc([[:space:]]|$)' guest.s
"$as" -a64 guest.s -o guest.o
"$ld" --gc-sections -m elf64ppc -T "$sdk/ppu/crt/lv2.ld" crt0.o guest.o libsysfs.o libgcm_sys.o meta.o -o spu_texture.elf
"${CC:-cc}" -O2 "$sdk/tools/sprxlinker/linker.c" -l:libelf.so.1 -o postlink
./postlink spu_texture.elf
python3 -B "$root/examples/make_spu_texture_fixture.py" texture_worker.elf --mailbox
python3 -B "$root/ios/spu_texture_assets.py" make-pack texture.hbpack
install -m 644 spu_texture.elf texture_worker.elf texture.hbpack "$out"
