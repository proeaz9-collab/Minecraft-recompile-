#!/usr/bin/env bash
# Genuine iPhone Simulator boot/install/launch, plus rendered pixel acceptance.
set -euo pipefail
cd "$(dirname "$0")/.."
out="${1:-build/simulator}"
mkdir -p "$out"
out="$(cd "$out" && pwd)"
xcrun simctl list -j devices available > "$out/available-simulators.json"
device="$(python3 - "$out/available-simulators.json" <<'PY'
import json,sys
with open(sys.argv[1]) as f: listing=json.load(f)["devices"]
for runtime,devices in reversed(list(listing.items())):
    if ".iOS-" not in runtime: continue
    for device in devices:
        if device.get("isAvailable") and device["name"].startswith("iPhone"):
            print(device["udid"])
            sys.exit()
sys.exit("No available iPhone Simulator with an installed iOS runtime")
PY
)"
HB_TARGET=simulator bash ios/build-ipa.sh "$out"
xcrun simctl boot "$device"
trap 'xcrun simctl shutdown "$device" >/dev/null 2>&1 || true' EXIT
xcrun simctl bootstatus "$device" -b
xcrun simctl install "$device" "$out/HomebrewAOT.app"
bundle=dev.homebrew.ppuaot
verify="${HB_VERIFY_PYTHON:-python3}"
capture() {
    local state="$1"; shift
    xcrun simctl terminate "$device" "$bundle" >/dev/null 2>&1 || true
    xcrun simctl launch "$device" "$bundle" "$@"
    local num
    for num in 1 2 3 4 5; do
        sleep 2
        xcrun simctl io "$device" screenshot "$out/$state.png"
        if "$verify" ios/verify_menu_screenshot.py "$out/$state.png" "$state"; then return 0; fi
    done
    return 1
}
if capture initial && capture probe --hb-smoke-probe; then
    printf '%s\n' 'Simulator menu and executed Run Probe verified (normal renderer).' > "$out/render-result.txt"
else
    printf '%s\n' 'Normal Simulator renderer did not meet screenshot check. Trying UIKit software canvas.' >&2
    [[ ! -e "$out/initial.png" ]] || cp "$out/initial.png" "$out/normal-initial.png"
    [[ ! -e "$out/probe.png" ]] || cp "$out/probe.png" "$out/normal-probe.png"
    capture initial --hb-smoke-software
    capture probe --hb-smoke-software --hb-smoke-probe
    printf '%s\n' 'Simulator menu and executed Run Probe verified (UIKit software canvas).' > "$out/render-result.txt"
fi
cat "$out/render-result.txt"
