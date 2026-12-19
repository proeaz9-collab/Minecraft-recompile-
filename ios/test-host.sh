#!/usr/bin/env bash
set -euo pipefail
cd "$(dirname "$0")"
d="$(mktemp -d)"
trap 'rm -rf "$d"' EXIT
"${CC:-cc}" -std=c11 -Wall -Wextra -Werror -pedantic HostSurface.c RSXClear.c HostSurfaceTest.c -lm -o "$d/host-test"
"$d/host-test"
