#!/usr/bin/env bash
set -euo pipefail
cd "$(dirname "$0")/.."; root="$PWD"; d="$(mktemp -d)"; trap 'rm -rf "$d"' EXIT
sdk="${HB_PSL1GHT_CACHE:-$d/upstream}"
python3 -B tools/fetch_psl1ght_fixture.py "$sdk"
sdk="$(cd "$sdk" && pwd)"
# The SDK post-linker always runs on the build host. Only the translated
# guest and its probe change architecture if a cross compiler is supplied.
runner=()
if [[ -n "${HB_TLS_TEST_RUNNER:-}" ]]; then runner+=("$HB_TLS_TEST_RUNNER"); fi
if [[ -n "${HB_TLS_ARTIFACT_DIR:-}" ]]; then
    mkdir -p "$HB_TLS_ARTIFACT_DIR"
    artifact_dir="$(cd "$HB_TLS_ARTIFACT_DIR" && pwd)"
fi
as="${PPC_AS:-powerpc64-linux-gnu-as}"; ld="${PPC_LD:-powerpc64-linux-gnu-ld}"
cd "$d"
for spec in 'ppu/crt/crt0.S crt0' 'ppu/crt/lv2-sprx.S meta';do
    read -r input object <<< "$spec"
    cpp -P -x assembler-with-cpp -D__ASSEMBLY__ -I"$sdk" "$sdk/$input" "$object.s"
    "$as" -mcell -mregnames -a64 "$object.s" -o "$object.o"
done
"${CC:-cc}" -O2 "$sdk/tools/sprxlinker/linker.c" -l:libelf.so.1 -o postlink
for zero in 0 1;do
    "${PPC_CLANG:-clang}" --target=powerpc64-linux-gnu -mabi=elfv1 -mcpu=970 -O1 -ffreestanding \
        -fno-addrsig -fno-stack-protector -fno-pic -ftls-model=local-exec -DZERO_ONLY="$zero" -S "$root/examples/psl1ght_tls_guest.c" -o guest.s
    "$as" -a64 guest.s -o guest.o
    "$ld" --gc-sections -m elf64ppc -T "$sdk/ppu/crt/lv2.ld" crt0.o guest.o meta.o -o original.elf
    ./postlink original.elf
    sha256sum original.elf > unchanged
    if python3 -B "$root/tools/ppu_aot.py" original.elf --entry-format opd32 -o program.c 2> rejected;then
        echo 'TLS unexpectedly accepted without opt-in' >&2;exit 1
    fi
    grep 'nonempty PT_TLS requires explicit' rejected
    python3 -B "$root/tools/ppu_aot.py" original.elf --entry-format opd32 --static-tls -o program.c
    python3 -B "$root/examples/check_psl1ght_tls.py" original.elf
    sha256sum -c unchanged
    "${HB_TLS_TEST_CC:-${CC:-cc}}" -std=c11 -pedantic -Wall -Wextra -Werror -DZERO_ONLY="$zero" -I "$root/runtime" \
        "$root/runtime/ppu.c" program.c "$root/examples/psl1ght_tls_probe.c" -o run
    "${runner[@]}" ./run > aot.bin

    cpp -P -x assembler-with-cpp -DZERO_ONLY="$zero" "$root/examples/tls_reference_start.S" ref.s
    "$as" -a64 ref.s -o ref.o
    "$ld" -static -T "$root/examples/tls_reference.ld" ref.o guest.o -o ref.elf
    "${QEMU_PPC64:-qemu-ppc64}" ref.elf > cpu.bin
    test "$(wc -c < cpu.bin)" -eq 16
    cmp aot.bin cpu.bin
    if [[ -n "${artifact_dir:-}" ]]; then
        cp original.elf "$artifact_dir/local-exec-$zero.elf"
        cp aot.bin "$artifact_dir/local-exec-$zero.result"
    fi
    printf 'PSL1GHT static TLS profile %s: translated target and reference PPC64 agree on two separate TLS copies.\n' "$zero"
done
