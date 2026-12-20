#!/usr/bin/env bash
set -euo pipefail
cd "$(dirname "$0")/.."
sdk="${HB_PSL1GHT_CACHE:?provide the verified upstream PSL1GHT fixture cache}"
sdk="$(cd "$sdk" && pwd)"
python3 -B tools/fetch_psl1ght_fixture.py "$sdk"
d="$(mktemp -d)";trap 'rm -rf "$d"' EXIT
as="${PPC_AS:-powerpc64-linux-gnu-as}";ld="${PPC_LD:-powerpc64-linux-gnu-ld}"
group_cflags=()
case "${HB_GROUP_CASE:-groups}" in
    groups) source=examples/spu_groups_homebrew.c; probe=examples/spu_groups_probe.c; run_args=() ;;
    image)
        source=examples/spu_image_homebrew.c;probe=examples/spu_image_probe.c
        python3 -B examples/make_spu_prep_fixture.py "$d/worker.elf"
        run_args=("$d/worker.elf")
        ;;
    run)
        source=examples/spu_run_homebrew.c;probe=examples/spu_run_probe.c
        python3 -B examples/make_spu_run_fixture.py "$d"
        run_args=("$d")
        ;;
    dma)
        source=examples/spu_dma_homebrew.c;probe=examples/spu_dma_probe.c
        python3 -B examples/make_spu_dma_fixture.py "$d"
        run_args=("$d")
        ;;
    mailbox)
        group_cflags=(-mno-altivec)
        source=examples/spu_mailbox_homebrew.c;probe=examples/spu_mailbox_probe.c
        python3 -B examples/make_spu_mailbox_fixture.py "$d"
        run_args=("$d")
        ;;
    *) echo 'HB_GROUP_CASE must be groups, image, run, dma or mailbox' >&2;exit 2 ;;
esac
"${PPC_CLANG:-clang}" --target=powerpc64-linux-gnu -mabi=elfv1 -mcpu=970 "${group_cflags[@]}" -O1 -ffreestanding -fno-addrsig \
    -fno-stack-protector -fno-pic -Dguest_entry=_initialize -S "$source" -o "$d/group.s"
grep -Eq '[[:space:]]sc([[:space:]]|$)' "$d/group.s"
"$as" -a64 "$d/group.s" -o "$d/group.o"
for file in crt0 lv2-sprx;do
    cpp -P -x assembler-with-cpp -D__ASSEMBLY__ -I"$sdk" "$sdk/ppu/crt/$file.S" "$d/$file.s"
    "$as" -a64 -mcell -mregnames "$d/$file.s" -o "$d/$file.o"
done
"$ld" --gc-sections -m elf64ppc -T "$sdk/ppu/crt/lv2.ld" "$d/"{crt0,lv2-sprx,group}.o -o "$d/group.elf"
"${CC:-cc}" -O2 "$sdk/tools/sprxlinker/linker.c" -l:libelf.so.1 -o "$d/postlink"
"$d/postlink" "$d/group.elf"
sha256sum "$d/group.elf" > "$d/check"
python3 -B tools/ppu_aot.py "$d/group.elf" --entry-format opd32 -o "$d/group.c"
"${HB_GROUP_TEST_CC:-${CC:-cc}}" -std=c11 -pedantic -Wall -Wextra -Werror -I runtime -I runtime/cell \
    "$d/group.c" runtime/ppu.c runtime/cell/{lv2,ppu_lv2,rofs,spu,spu_elf}.c "$probe" -o "$d/group"
if [[ -n "${HB_GROUP_TEST_RUNNER:-}" ]];then "$HB_GROUP_TEST_RUNNER"  "$d/group" ${run_args[@]+"${run_args[@]}"};else  "$d/group" ${run_args[@]+"${run_args[@]}"};fi
sha256sum -c "$d/check"
if [[ -n "${HB_GROUP_OUTPUT:-}" ]];then cp "$d/group.elf" "$HB_GROUP_OUTPUT";fi
