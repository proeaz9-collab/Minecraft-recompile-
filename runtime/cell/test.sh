#!/bin/sh
set -eu
cd "$(dirname "$0")"
tmp=$(mktemp -d)
trap 'rm -rf "$tmp"' EXIT
"${CC:-cc}" -std=c11 -pedantic -Wall -Wextra -Werror -O2 spu.c lv2.c ppu_lv2.c pad.c ppu_dma.c ../ppu.c test.c -o "$tmp/test-cell"
"$tmp/test-cell"
