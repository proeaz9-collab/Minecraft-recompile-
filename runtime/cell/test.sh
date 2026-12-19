#!/bin/sh
set -eu
cd "$(dirname "$0")"
tmp=$(mktemp -d)
trap 'rm -rf "$tmp"' EXIT
run() {
    if [ -n "${HB_CELL_TEST_RUNNER:-}" ];then
        "$HB_CELL_TEST_RUNNER" "$@"
    else
        "$@"
    fi
}
"${CC:-cc}" -std=c11 -pedantic -Wall -Wextra -Werror -O2 spu.c spu_elf.c lv2.c ppu_lv2.c rofs.c pad.c ppu_dma.c ../ppu.c test.c -o "$tmp/test-cell"
run "$tmp/test-cell"
"${CC:-cc}" -std=c11 -pedantic -Wall -Wextra -Werror -O2 spu.c spu_elf.c lv2.c ppu_lv2.c rofs.c ../ppu.c test_rofs.c -o "$tmp/test-fs"
run "$tmp/test-fs"
"${CC:-cc}" -std=c11 -pedantic -Wall -Wextra -Werror -O2 ../ppu.c pad.c ppu_pad.c test_ppu_pad.c -o "$tmp/test-pad"
run "$tmp/test-pad"
"${CC:-cc}" -std=c11 -pedantic -Wall -Wextra -Werror -O2 spu.c spu_elf.c test_spu_elf.c -o "$tmp/test-elf"
run "$tmp/test-elf" "$tmp/sample.elf"
"${CC:-cc}" -std=c11 -pedantic -Wall -Wextra -Werror -O2 spu.c spu_elf.c spu_run.c -o "$tmp/spu-run"
run "$tmp/spu-run" "$tmp/sample.elf" 4 43 > "$tmp/report"
printf 'mailbox: 0x0000002a\nstopped: 0x1234\n' > "$tmp/expected"
diff -u "$tmp/expected" "$tmp/report"
if run "$tmp/spu-run" "$tmp/sample.elf" 3 43 > "$tmp/short-report" 2> "$tmp/short-log"; then exit 1; fi
grep -q 'instruction budget exhausted' "$tmp/short-log"
if run "$tmp/spu-run" "$tmp/sample.elf" > "$tmp/empty-report" 2> "$tmp/empty-log"; then exit 1; fi
grep -q 'waiting for an inbound mailbox word' "$tmp/empty-log"
echo 'spu-run: fixture, instruction budget, and stalled mailbox CLI checks passed'
python3 -B ../../examples/make_spu_link_fixture.py "$tmp/links.elf"
run "$tmp/spu-run" "$tmp/links.elf" 16 > "$tmp/links-report"
printf 'mailbox: 0x0000002a\nmailbox: 0x00000208\nmailbox: 0x0000022c\nmailbox: 0x00000240\nstopped: 0x0102\n' > "$tmp/links-expected"
diff -u "$tmp/links-expected" "$tmp/links-report"
if run "$tmp/spu-run" "$tmp/links.elf" 12 > "$tmp/links-short" 2> "$tmp/links-short-log"; then exit 1; fi
grep -q 'instruction budget exhausted' "$tmp/links-short-log"
echo 'spu-run: nested relative, absolute and indirect calls, all link words and instruction budget verified'
python3 -B ../../examples/make_spu_selection_fixture.py "$tmp/selection.elf"
run "$tmp/spu-run" "$tmp/selection.elf" 11 > "$tmp/selection-report"
printf 'mailbox: 0xa1223344\nmailbox: 0x11b233d4\nstopped: 0x0102\n' > "$tmp/selection-expected"
diff -u "$tmp/selection-expected" "$tmp/selection-report"
if run "$tmp/spu-run" "$tmp/selection.elf" 10 > "$tmp/selection-short" 2> "$tmp/selection-short-log"; then exit 1; fi
grep -q 'instruction budget exhausted' "$tmp/selection-short-log"
echo 'spu-run: original SPU byte masks, two aliased selections and instruction budget verified'
python3 -B ../../examples/make_spu_shuffle_fixture.py "$tmp/shuffle.elf"
run "$tmp/spu-run" "$tmp/shuffle.elf" 9 > "$tmp/shuffle-report"
printf 'mailbox: 0x2001ff80\nmailbox: 0x2020ff80\nstopped: 0x0102\n' > "$tmp/shuffle-expected"
diff -u "$tmp/shuffle-expected" "$tmp/shuffle-report"
if run "$tmp/spu-run" "$tmp/shuffle.elf" 8 > "$tmp/shuffle-short" 2> "$tmp/shuffle-short-log"; then exit 1; fi
grep -q 'instruction budget exhausted' "$tmp/shuffle-short-log"
echo 'spu-run: original SPU shuffle handles both sources, fill bytes and destination aliasing'
python3 -B ../../examples/make_spu_insert_fixture.py "$tmp/insert.elf"
run "$tmp/spu-run" "$tmp/insert.elf" 48 > "$tmp/insert-report"
printf 'mailbox: 0x%s\n' 11a43344 5566a3a4 99aabbcc a1a2a3a4 11223344 55667788 a1a2a3a4 b1b2b3b4 > "$tmp/insert-expected"
printf 'stopped: 0x0102\n' >> "$tmp/insert-expected"
diff -u "$tmp/insert-expected" "$tmp/insert-report"
if run "$tmp/spu-run" "$tmp/insert.elf" 47 > "$tmp/insert-short" 2> "$tmp/insert-short-log"; then exit 1; fi
grep -q 'instruction budget exhausted' "$tmp/insert-short-log"
echo 'spu-run: original SPU code inserts bytes in local memory and preserves neighbors'
python3 -B ../../examples/make_spu_quad_fixture.py "$tmp/quad.elf"
run "$tmp/spu-run" "$tmp/quad.elf" 13 > "$tmp/quad-report"
printf 'mailbox: 0x71234567\nmailbox: 0x71234569\nstopped: 0x0102\n' > "$tmp/quad-expected"
diff -u "$tmp/quad-expected" "$tmp/quad-report"
echo 'spu-run: original SPU absolute, relative and indexed quadword loads/stores verified'
python3 -B ../../examples/make_spu_event_fixture.py "$tmp/event.elf"
run "$tmp/spu-run" "$tmp/event.elf" 18 42 > "$tmp/event-report"
printf 'mailbox: 0x%s\n' 00000010 0000002a 00000001 40000004 > "$tmp/event-expected"
printf 'stopped: 0x0102\n' >> "$tmp/event-expected"
diff -u "$tmp/event-expected" "$tmp/event-report"
if run "$tmp/spu-run" "$tmp/event.elf" 18 > "$tmp/event-empty" 2> "$tmp/event-empty-log"; then exit 1; fi
grep -q 'waiting for an SPU event' "$tmp/event-empty-log"
echo 'spu-run: original SPU mask, mailbox/tag events, acknowledgement and event wait verified'
