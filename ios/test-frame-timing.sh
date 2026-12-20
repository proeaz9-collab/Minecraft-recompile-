#!/usr/bin/env bash
set -euo pipefail
cd "$(dirname "$0")/.."
source examples/abi_target.sh
out="$(mktemp -d)";trap 'rm -rf "$out"' EXIT
"${HB_ABI_TEST_CC:-${CC:-cc}}" -O2 -std=c11 -Wall -Wextra -Werror -pedantic \
    ios/FrameTiming.c ios/FrameTimingTest.c -lm -o "$out/test"
hb_abi_run "$out/test"
