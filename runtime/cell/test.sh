#!/bin/sh
set -eu
cd "$(dirname "$0")"
tmp=$(mktemp -d)
trap 'rm -rf "$tmp"' EXIT
"${CC:-cc}" -std=c11 -pedantic -Wall -Wextra -Werror -O2 spu.c spu_elf.c lv2.c ppu_lv2.c rofs.c pad.c ppu_dma.c ../ppu.c test.c -o "$tmp/test-cell"
"$tmp/test-cell"
"${CC:-cc}" -std=c11 -pedantic -Wall -Wextra -Werror -O2 spu.c spu_elf.c lv2.c ppu_lv2.c rofs.c ../ppu.c test_rofs.c -o "$tmp/test-fs"
"$tmp/test-fs"
"${CC:-cc}" -std=c11 -pedantic -Wall -Wextra -Werror -O2 ../ppu.c pad.c ppu_pad.c test_ppu_pad.c -o "$tmp/test-pad"
"$tmp/test-pad"
"${CC:-cc}" -std=c11 -pedantic -Wall -Wextra -Werror -O2 spu.c spu_elf.c test_spu_elf.c -o "$tmp/test-elf"
"$tmp/test-elf" "$tmp/sample.elf"
"${CC:-cc}" -std=c11 -pedantic -Wall -Wextra -Werror -O2 spu.c spu_elf.c spu_run.c -o "$tmp/spu-run"
"$tmp/spu-run" "$tmp/sample.elf" 4 43 > "$tmp/report"
printf 'mailbox: 0x0000002a\nstopped: 0x1234\n' > "$tmp/expected"
diff -u "$tmp/expected" "$tmp/report"
if "$tmp/spu-run" "$tmp/sample.elf" 3 43 > "$tmp/short-report" 2> "$tmp/short-log"; then exit 1; fi
grep -q 'instruction budget exhausted' "$tmp/short-log"
if "$tmp/spu-run" "$tmp/sample.elf" > "$tmp/empty-report" 2> "$tmp/empty-log"; then exit 1; fi
grep -q 'waiting for an inbound mailbox word' "$tmp/empty-log"
echo 'spu-run: fixture, instruction budget, and stalled mailbox CLI checks passed'
