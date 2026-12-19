#!/usr/bin/env bash
set -euo pipefail
exec bash "$(dirname "$0")/test_ppu_reference.sh" fpu
