#!/usr/bin/env bash
# Real Simulator process terminations. The harness never creates a save file.
set -euo pipefail
cd "$(dirname "$0")/.."
[[ "$(uname -s)" == Darwin && "$(uname -m)" == arm64 ]] || {
    echo 'Save relaunch needs Apple-silicon macOS and Xcode; not run.' >&2;exit 2;
}
elf="${HB_SAVE_ELF:?set HB_SAVE_ELF to the original Linux-proven save.elf}"
out="${1:-build/save-simulator}"
mkdir -p "$out"
out="$(cd "$out" && pwd)"
xcrun --find simctl >/dev/null
xcrun simctl list -j devices available > "$out/available-simulators.json"
read -r type runtime <<< "$(python3 - "$out/available-simulators.json" <<'PY'
import json
import sys
from pathlib import Path
devices=json.loads(Path(sys.argv[1]).read_text())["devices"]
for runtime, listings in reversed(list(devices.items())):
    if ".iOS-" not in runtime:
        continue
    for device in listings:
        if device.get("isAvailable") and device["name"].startswith("iPhone") and device.get("deviceTypeIdentifier"):
            print(device["deviceTypeIdentifier"],runtime)
            sys.exit()
sys.exit("No available iPhone type/runtime")
PY
)"
[[ -n "$type" && -n "$runtime" ]]
HB_ELF="$elf" HB_SAVE_PROBE=1 HB_SAVE_PREPARE_ONLY=0 HB_TARGET=simulator bash ios/build-ipa.sh "$out"
app="$out/HomebrewAOT.app"
[[ "$(xcrun lipo -archs "$app/HomebrewAOT")" == arm64 ]]
codesign --verify --strict "$app"
device="$(xcrun simctl create "Homebrew Save Proof $$" "$type" "$runtime")"
[[ "$device" =~ ^[0-9A-Fa-f-]{36}$ ]]
# Never reuse or erase an existing Simulator that might contain user data.
cleanup(){
    xcrun simctl shutdown "$device" >/dev/null 2>&1 || true
    xcrun simctl delete "$device" >/dev/null 2>&1 || true
}
trap cleanup EXIT
xcrun simctl boot "$device"
xcrun simctl bootstatus "$device" -b
bundle=dev.homebrew.ppuaot.saveprobe
xcrun simctl install "$device" "$app"
installed="$(xcrun simctl get_app_container "$device" "$bundle" app)"
data="$(xcrun simctl get_app_container "$device" "$bundle" data)"
cp "$installed/save-probe-identity.json" "$out/"
disk="$data/Library/Application Support/HomebrewAOT-SaveProbe/state.bin"
proof="$data/tmp/hb-save-proof.json"
pids=" "
: > "$out/save-result.txt"
step=0
for event in 'read 0 0' 'write 0 1' 'read 1 1' 'write 1 2' 'read 2 2';do
    read -r mode before after <<< "$event"
    step=$((step+1))
    rm -f "$proof"
    launch="$(xcrun simctl launch "$device" "$bundle" "--hb-save-check-$mode")"
    pid="${launch##*: }"
    [[ "$pid" =~ ^[1-9][0-9]*$ && "$pids" != *" $pid "* ]]
    pids="$pids$pid "
    [[ "$(xcrun simctl get_app_container "$device" "$bundle" data)" == "$data" ]]
    for attempt in {1..30};do
        [[ -f "$proof" ]] && break
        sleep .5
    done
    cp "$proof" "$out/save-step-$step.json"
    python3 -B ios/verify_save_relaunch.py "$out/save-step-$step.json" "$disk" "$elf" "$pid" "$mode" "$before" "$after"
    xcrun simctl terminate "$device" "$bundle"
    printf '%s %s: %s → %s (PID %s)\n' "$step" "$mode" "$before" "$after" "$pid" | tee -a "$out/save-result.txt"
done
printf '%s\n' 'Five fresh Simulator processes shared one unmodified container; original homebrew reads restored 0, 1 and 2.' | tee -a "$out/save-result.txt"
