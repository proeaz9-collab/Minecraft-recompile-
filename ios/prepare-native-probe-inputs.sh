#!/usr/bin/env bash
# The exact Linux step used by the Simulator jobs to build and prove originals.
set -euo pipefail
cd "$(dirname "$0")/.."
out="${1:?usage: prepare-native-probe-inputs.sh NEW_DIRECTORY}"
mkdir "$out"
out="$(cd "$out" && pwd)"
scratch="$(mktemp -d)";trap 'rm -rf "$scratch"' EXIT
export HB_PSL1GHT_CACHE="${HB_PSL1GHT_CACHE:-$scratch/upstream}"
bash examples/build_psl1ght_spu_mailbox_texture.sh "$out/mailbox"
HB_SPU_TEXTURE_CASE=mailbox HB_SPU_TEXTURE_INPUT_DIR="$out/mailbox" \
    bash ios/test-spu-texture-preparation.sh "$scratch/mailbox-portable"
mkdir "$out/pad-av"
HB_PAD_AV_CHECK_PREPARATION=1 HB_PAD_AV_OUTPUT="$out/pad-av" \
    bash examples/test_psl1ght_pad_av.sh
mkdir "$out/save-relaunch"
HB_SAVE_OUTPUT="$out/save-relaunch" bash examples/test_psl1ght_save.sh
HB_SAVE_PROBE=1 HB_SAVE_PREPARE_ONLY=1 HB_ELF="$out/save-relaunch/save.elf" \
    bash ios/build-ipa.sh "$scratch/save-prepare"
cmp "$out/save-relaunch/save.elf" "$scratch/save-prepare/save-prepared/save.elf"
