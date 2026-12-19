#!/usr/bin/env bash
# Linux, original program and verified public open-source source files only.
set -euo pipefail
cd "$(dirname "$0")/.."; root="$PWD"; d="$(mktemp -d)"; trap 'rm -rf "$d"' EXIT
source examples/abi_target.sh
sdk="${HB_PSL1GHT_CACHE:-$d/upstream}"
python3 -B tools/fetch_psl1ght_fixture.py "$sdk"
sdk="$(cd "$sdk" && pwd)"
as="${PPC_AS:-powerpc64-linux-gnu-as}";ld="${PPC_LD:-powerpc64-linux-gnu-ld}"
cd "$d"
for spec in 'ppu/sprx/common/exports.S stubs' 'ppu/crt/crt0.S crt0' 'ppu/crt/lv2-sprx.S meta'; do
    read -r input object <<< "$spec"
    cpp -P -x assembler-with-cpp -D__ASSEMBLY__ -I"$sdk" -I"$sdk/ppu/sprx/libsysfs" "$sdk/$input" "$object.s"
    "$as" -mcell -mregnames -a64 "$object.s" -o "$object.o"
done
"${PPC_CLANG:-clang}" --target=powerpc64-linux-gnu -mabi=elfv1 -mcpu=970 -O1 -ffreestanding -fno-addrsig \
    -fno-stack-protector -fno-pic -S "$root/examples/psl1ght_guest.c" -o guest.s
"$as" -a64 guest.s -o guest.o
"$ld" --gc-sections -m elf64ppc -T "$sdk/ppu/crt/lv2.ld" crt0.o guest.o stubs.o meta.o -o homebrew.elf
# This unmodified upstream ELF-only utility fills the import counts and
# ordinary descriptor metadata in our freshly assembled input; no SELF tooling.
"${CC:-cc}" -O2 "$sdk/tools/sprxlinker/linker.c" -l:libelf.so.1 -o postlink
./postlink homebrew.elf
sha256sum homebrew.elf > unchanged
python3 -B "$root/tools/ppu_aot.py" homebrew.elf --entry-format opd32 --bind-sysfs -o program.c
sha256sum -c unchanged
"${HB_FS_TEST_CC:-${HB_ABI_TEST_CC:-${CC:-cc}}}" -std=c11 -Wall -Wextra -Werror -pedantic -I "$root/runtime" -I "$root/runtime/cell" \
    program.c "$root/runtime/ppu.c" "$root/runtime/cell/"{lv2,ppu_lv2,rofs,spu,spu_elf}.c "$root/examples/psl1ght_fs_probe.c" -o run
if [[ -n "${HB_FS_TEST_RUNNER:-}" ]];then "$HB_FS_TEST_RUNNER" ./run;else hb_abi_run ./run;fi
python3 -B "$root/examples/check_psl1ght_layout.py" homebrew.elf
if [[ -n "${HB_FS_TEST_OUTPUT:-}" ]];then cp homebrew.elf "$HB_FS_TEST_OUTPUT";fi

# Original sample lookup with real public fs open/read/seek/close and
# compiler-generated signed 64-bit conversion across two 32-bit boundaries.
"${PPC_CLANG:-clang}" --target=powerpc64-linux-gnu -mabi=elfv1 -mcpu=970 -O1 -ffreestanding -fno-addrsig \
    -fno-stack-protector -fno-pic -S "$root/examples/psl1ght_timeline_guest.c" -o timeline.s
for op in fctid fctidz;do grep -Eq "^[[:space:]]*$op[[:space:]]" timeline.s;done
"$as" -a64 timeline.s -o timeline.o
"$ld" --gc-sections -m elf64ppc -T "$sdk/ppu/crt/lv2.ld" crt0.o timeline.o stubs.o meta.o -o timeline.elf
./postlink timeline.elf
sha256sum timeline.elf > unchanged
python3 -B "$root/tools/ppu_aot.py" timeline.elf --entry-format opd32 --bind-sysfs -o timeline.c
sha256sum -c unchanged
"${HB_ABI_TEST_CC:-${CC:-cc}}" -std=c11 -Wall -Wextra -Werror -pedantic -I "$root/runtime" -I "$root/runtime/cell" \
    timeline.c "$root/runtime/ppu.c" "$root/runtime/cell/"{lv2,ppu_lv2,rofs,spu,spu_elf}.c \
    "$root/examples/psl1ght_timeline_probe.c" -lm -o timeline
hb_abi_run ./timeline

# The real CRT and sys_fs stubs also load a guest-owned VMX strip resource.
"${PPC_CLANG:-clang}" --target=powerpc64-linux-gnu -mabi=elfv1 -mcpu=970 -maltivec -O1 -ffreestanding \
    -fno-addrsig -fno-stack-protector -fno-pic -DHB_VMX_RESOURCE -Dguest_entry=_initialize \
    -S "$root/examples/vmx_strip_guest.c" -o vmx_strip.s
"$as" -a64 -mcell vmx_strip.s -o vmx_strip.o
"$ld" --gc-sections -m elf64ppc -T "$sdk/ppu/crt/lv2.ld" crt0.o vmx_strip.o stubs.o meta.o -o vmx_strip.elf
./postlink vmx_strip.elf
sha256sum vmx_strip.elf > unchanged
python3 -B "$root/tools/ppu_aot.py" vmx_strip.elf --entry-format opd32 --bind-sysfs -o vmx_strip.c
sha256sum -c unchanged
"${HB_ABI_TEST_CC:-${CC:-cc}}" -std=c11 -Wall -Wextra -Werror -pedantic -I "$root/runtime" -I "$root/runtime/cell" \
    vmx_strip.c "$root/runtime/ppu.c" "$root/runtime/cell/"{lv2,ppu_lv2,rofs,spu,spu_elf}.c \
    "$root/examples/psl1ght_vmx_probe.c" -o vmx_strip
hb_abi_run ./vmx_strip

# Same real CRT/ld/postlink, now two upstream stub libraries. No graphics
# private ABI or synthetic syscall in the original guest.
cpp -P -x assembler-with-cpp -D__ASSEMBLY__ -I"$sdk" -I"$sdk/ppu/sprx/libgcm_sys" "$sdk/ppu/sprx/common/exports.S" gcm.s
"$as" -mcell -mregnames -a64 gcm.s -o gcm.o
"${PPC_CLANG:-clang}" --target=powerpc64-linux-gnu -mabi=elfv1 -mcpu=970 -O1 -ffreestanding -fno-addrsig \
    -fno-stack-protector -fno-pic -S "$root/examples/psl1ght_gcm_guest.c" -o geometry.s
"$as" -a64 geometry.s -o geometry.o
"$ld" --gc-sections -m elf64ppc -T "$sdk/ppu/crt/lv2.ld" crt0.o geometry.o stubs.o gcm.o meta.o -o scene.elf
./postlink scene.elf
python3 -B "$root/tools/ppu_aot.py" scene.elf --entry-format opd32 --bind-homebrew -o scene.c
"${HB_ABI_TEST_CC:-${CC:-cc}}" -std=c11 -Wall -Wextra -Werror -pedantic -I "$root/runtime" -I "$root/runtime/cell" -I "$root/ios" \
    scene.c "$root/runtime/ppu.c" "$root/runtime/cell/"{lv2,ppu_lv2,rofs,spu,spu_elf,pad,ppu_pad}.c \
    "$root/ios/"{GuestBridge,RSXQueue,RSXArrays,RSXScene,RSXClear}.c "$root/examples/psl1ght_gcm_probe.c" -lm -o gcm_guest
hb_abi_run ./gcm_guest

# A third ordinary ELF uses precisely the same upstream stubs to scan out
# CPU-written initial pixels and local queued RSX operations. No game
# assets, private presentation or JIT. Optional HB_SCANOUT_PPM dumps the last frame.
"${PPC_CLANG:-clang}" --target=powerpc64-linux-gnu -mabi=elfv1 -mcpu=970 -O1 -ffreestanding -fno-addrsig \
    -fno-stack-protector -fno-pic -S "$root/examples/psl1ght_scanout_guest.c" -o scanout.s
"$as" -a64 scanout.s -o scanout.o
"$ld" --gc-sections -m elf64ppc -T "$sdk/ppu/crt/lv2.ld" crt0.o scanout.o gcm.o meta.o -o scanout.elf
./postlink scanout.elf
python3 -B "$root/tools/ppu_aot.py" scanout.elf --entry-format opd32 --bind-homebrew -o scanout.c
"${HB_ABI_TEST_CC:-${CC:-cc}}" -std=c11 -Wall -Wextra -Werror -pedantic -I "$root/runtime" -I "$root/runtime/cell" -I "$root/ios" \
    scanout.c "$root/runtime/ppu.c" "$root/runtime/cell/"{lv2,ppu_lv2,rofs,spu,spu_elf,pad,ppu_pad}.c \
    "$root/ios/"{GuestBridge,RSXQueue,RSXArrays,RSXScene,RSXClear}.c "$root/examples/psl1ght_scanout_probe.c" -lm -o scanout
hb_abi_run ./scanout
if [[ -n "${HB_SCANOUT_OUTPUT:-}" ]]; then cp scanout.elf "$HB_SCANOUT_OUTPUT";fi

# Fourth original ELF: verify CR-driven routes through the public homebrew CRT.
"${PPC_CLANG:-clang}" --target=powerpc64-linux-gnu -mabi=elfv1 -mcpu=970 -O1 -ffreestanding -fno-addrsig \
    -fno-stack-protector -fno-pic -Dguest_entry=_initialize -S "$root/examples/cr_branch_homebrew.c" -o cr.s
"$as" -a64 cr.s -o cr.o
"$ld" --gc-sections -m elf64ppc -T "$sdk/ppu/crt/lv2.ld" crt0.o cr.o meta.o -o branch.elf
./postlink branch.elf
sha256sum branch.elf > unchanged
python3 -B "$root/tools/ppu_aot.py" branch.elf --entry-format opd32 -o branch.c
sha256sum -c unchanged
"${HB_ABI_TEST_CC:-${CC:-cc}}" -std=c11 -pedantic -Wall -Wextra -Werror -I "$root/runtime" \
    branch.c "$root/runtime/ppu.c" "$root/examples/run.c" -o branch
[[ "$(hb_abi_run ./branch)" == 'status=0 r3=42' ]]
echo 'Original CR branches passed through PSL1GHT startup: two allowed and two rejected cases, final guest result 42.'
if [[ -n "${HB_BRANCH_OUTPUT:-}" ]];then cp branch.elf "$HB_BRANCH_OUTPUT";fi

# Mixed BE/LE header from a mounted original fixture through public sysFs.
# LLVM produces the real indexed byte-reversed loads and stores.
"${PPC_CLANG:-clang}" --target=powerpc64-linux-gnu -mabi=elfv1 -mcpu=970 -O1 -ffreestanding -fno-addrsig \
    -fno-stack-protector -fno-pic -DHB_HEADER_FROM_FILE -Dguest_entry=_initialize -S "$root/examples/endian_header_homebrew.c" -o le.s
for op in lhbrx lwbrx sthbrx stwbrx;do grep -Eq "[[:space:]]$op[.[:space:]]" le.s;done
"$as" -a64 le.s -o le.o
"$ld" --gc-sections -m elf64ppc -T "$sdk/ppu/crt/lv2.ld" crt0.o le.o stubs.o meta.o -o endian.elf
./postlink endian.elf
sha256sum endian.elf > unchanged
python3 -B "$root/tools/ppu_aot.py" endian.elf --entry-format opd32 --bind-sysfs -o endian.c
sha256sum -c unchanged
"${HB_ENDIAN_TEST_CC:-${HB_ABI_TEST_CC:-${CC:-cc}}}" -std=c11 -pedantic -Wall -Wextra -Werror -I "$root/runtime" -I "$root/runtime/cell" \
    endian.c "$root/runtime/ppu.c" "$root/runtime/cell/"{lv2,ppu_lv2,rofs,spu,spu_elf}.c "$root/examples/endian_header_probe.c" -o endian
if [[ -n "${HB_ENDIAN_TEST_RUNNER:-}" ]];then "$HB_ENDIAN_TEST_RUNNER" ./endian;else hb_abi_run ./endian;fi
if [[ -n "${HB_ENDIAN_OUTPUT:-}" ]];then cp endian.elf "$HB_ENDIAN_OUTPUT";fi

# One original program joins public sys_fs, sys_io and cellGcmSys together.
cpp -P -x assembler-with-cpp -D__ASSEMBLY__ -I"$sdk" -I"$sdk/ppu/sprx/libio" "$sdk/ppu/sprx/common/exports.S" io.s
"$as" -mcell -mregnames -a64 io.s -o io.o
"${PPC_CLANG:-clang}" --target=powerpc64-linux-gnu -mabi=elfv1 -mcpu=970 -O1 -ffreestanding -fno-addrsig \
    -fno-stack-protector -fno-pic -S "$root/examples/psl1ght_marker_guest.c" -o marker.s
"$as" -a64 marker.s -o marker.o
"$ld" --gc-sections -m elf64ppc -T "$sdk/ppu/crt/lv2.ld" crt0.o marker.o stubs.o gcm.o io.o meta.o -o marker.elf
./postlink marker.elf
sha256sum marker.elf > unchanged
python3 -B "$root/tools/ppu_aot.py" marker.elf --entry-format opd32 --bind-homebrew -o marker.c
sha256sum -c unchanged
"${HB_MARKER_TEST_CC:-${HB_ABI_TEST_CC:-${CC:-cc}}}" -std=c11 -pedantic -Wall -Wextra -Werror -I "$root/runtime" -I "$root/runtime/cell" -I "$root/ios" \
    marker.c "$root/runtime/ppu.c" "$root/runtime/cell/"{lv2,ppu_lv2,rofs,spu,spu_elf,pad,ppu_pad}.c \
    "$root/ios/"{GuestBridge,RSXQueue,RSXArrays,RSXScene,RSXClear,HostSurface}.c "$root/examples/psl1ght_marker_probe.c" -lm -o marker
if [[ -n "${HB_MARKER_TEST_RUNNER:-}" ]];then "$HB_MARKER_TEST_RUNNER" ./marker;else hb_abi_run ./marker;fi
if [[ -n "${HB_MARKER_OUTPUT:-}" ]];then cp marker.elf "$HB_MARKER_OUTPUT";fi

# Public SPU group / DMA -> main-IO texture -> RSX draw -> public scanout.
"${PPC_CLANG:-clang}" --target=powerpc64-linux-gnu -mabi=elfv1 -mcpu=970 -O1 -ffreestanding -fno-addrsig \
    -fno-stack-protector -fno-pic -S "$root/examples/psl1ght_spu_texture_guest.c" -o spu_texture.s
"$as" -a64 spu_texture.s -o spu_texture.o
"$ld" --gc-sections -m elf64ppc -T "$sdk/ppu/crt/lv2.ld" crt0.o spu_texture.o stubs.o gcm.o meta.o -o spu_texture.elf
./postlink spu_texture.elf
python3 -B "$root/examples/make_spu_texture_fixture.py" texture_worker.elf
python3 -B "$root/examples/make_spu_texture_fixture.py" texture_control.elf --no-retarget
python3 -B "$root/ios/spu_texture_assets.py" make-pack texture.hbpack
sha256sum spu_texture.elf texture_worker.elf texture.hbpack > unchanged
python3 -B "$root/tools/ppu_aot.py" spu_texture.elf --entry-format opd32 --bind-homebrew -o spu_texture.c
sha256sum -c unchanged
"${HB_SPU_TEXTURE_CC:-${HB_ABI_TEST_CC:-${CC:-cc}}}" -std=c11 -pedantic -Wall -Wextra -Werror -I "$root/runtime" -I "$root/runtime/cell" -I "$root/ios" \
    spu_texture.c "$root/runtime/ppu.c" "$root/runtime/cell/"{lv2,ppu_lv2,rofs,spu,spu_elf,pad,ppu_pad}.c \
    "$root/ios/"{GuestBridge,RSXQueue,RSXArrays,RSXScene,RSXClear,HostSurface,SPUTextureHost}.c "$root/examples/psl1ght_spu_texture_probe.c" -lm -o spu_texture
run_texture(){
    if [[ -n "${HB_SPU_TEXTURE_RUNNER:-}" ]];then "$HB_SPU_TEXTURE_RUNNER" ./spu_texture "$@";else hb_abi_run ./spu_texture "$@";fi
}
run_texture texture_worker.elf texture.hbpack
HB_SPU_TEXTURE_FRAMES="${HB_SPU_TEXTURE_CONTROL_FRAMES:-}" run_texture texture_control.elf texture.hbpack --no-retarget
if [[ -n "${HB_SPU_TEXTURE_OUTPUT:-}" ]];then cp spu_texture.elf texture_worker.elf texture.hbpack "$HB_SPU_TEXTURE_OUTPUT/";fi

# Exact fragment cutouts from real public GCM commands; no blending hardware.
for mode in alpha bad_alpha;do
    flags=()
    if [[ "$mode" == bad_alpha ]];then flags+=(-DHB_BAD_ALPHA=1);fi
    "${PPC_CLANG:-clang}" --target=powerpc64-linux-gnu -mabi=elfv1 -mcpu=970 -O1 -ffreestanding -fno-addrsig \
        -fno-stack-protector -fno-pic "${flags[@]}" -S "$root/examples/psl1ght_alpha_guest.c" -o "$mode.s"
    "$as" -a64 "$mode.s" -o "$mode.o"
    "$ld" --gc-sections -m elf64ppc -T "$sdk/ppu/crt/lv2.ld" crt0.o "$mode.o" stubs.o gcm.o meta.o -o "$mode.elf"
    ./postlink "$mode.elf"
    sha256sum "$mode.elf" > unchanged
    python3 -B "$root/tools/ppu_aot.py" "$mode.elf" --entry-format opd32 --bind-homebrew -o "$mode.c"
    sha256sum -c unchanged
    "${HB_ALPHA_TEST_CC:-${HB_ABI_TEST_CC:-${CC:-cc}}}" -std=c11 -pedantic -Wall -Wextra -Werror -I "$root/runtime" -I "$root/runtime/cell" -I "$root/ios" \
        "$mode.c" "$root/runtime/ppu.c" "$root/runtime/cell/"{lv2,ppu_lv2,rofs,spu,spu_elf,pad,ppu_pad}.c \
        "$root/ios/"{GuestBridge,RSXQueue,RSXArrays,RSXScene,RSXClear,AlphaHost,HostSurface}.c "$root/examples/psl1ght_alpha_probe.c" -lm -o "$mode"
    args=()
    if [[ "$mode" == bad_alpha ]];then args+=(--bad-alpha);fi
    if [[ -n "${HB_ALPHA_TEST_RUNNER:-}" ]];then "$HB_ALPHA_TEST_RUNNER" "./$mode" "${args[@]}";else hb_abi_run "./$mode" "${args[@]}";fi
done
if [[ -n "${HB_ALPHA_TEST_OUTPUT:-}" ]];then cp alpha.elf bad_alpha.elf "$HB_ALPHA_TEST_OUTPUT/";fi
