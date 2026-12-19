#!/usr/bin/env bash
set -euo pipefail
cd "$(dirname "$0")/.."
out="${1:-build/scene-simulator}"
mkdir -p "$out"
out="$(cd "$out" && pwd)"
xcrun simctl list -j devices available > "$out/available-simulators.json"
device="$(python3 - "$out/available-simulators.json" <<'PY'
import json,sys
with open(sys.argv[1]) as f: listing=json.load(f)["devices"]
for runtime,devices in reversed(list(listing.items())):
    if ".iOS-" not in runtime:continue
    for d in devices:
        if d.get("isAvailable") and d["name"].startswith("iPhone"):
            print(d["udid"]);sys.exit()
sys.exit("No available iPhone Simulator")
PY
)"
HB_TARGET=simulator HB_SCENE_DEMO=1 bash ios/build-ipa.sh "$out"
xcrun simctl boot "$device"
trap 'xcrun simctl shutdown "$device" >/dev/null 2>&1 || true' EXIT
xcrun simctl bootstatus "$device" -b
xcrun simctl install "$device" "$out/HomebrewAOT.app"
bundle=dev.homebrew.ppuaot
for side in left right; do
    xcrun simctl terminate "$device" "$bundle" >/dev/null 2>&1 || true
    xcrun simctl launch "$device" "$bundle" "--hb-scene-$side"
    pan=0; if [[ "$side" == right ]];then pan=15; fi
    ok=false
    for attempt in 1 2 3 4 5; do
        sleep 2
        xcrun simctl io "$device" screenshot "$out/scene-$side.png"
        if "${HB_VERIFY_PYTHON:-python3}" ios/verify_scene_screenshot.py "$out/scene-$side.png" "$pan"; then
            ok=true;break
        fi
    done
    "$ok"
done
printf '%s\n' 'Verified actual Metal rendering of two guest-controlled camera positions on iPhone Simulator.' > "$out/render-result.txt"
