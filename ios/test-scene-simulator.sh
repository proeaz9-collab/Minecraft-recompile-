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
data_dir="$(xcrun simctl get_app_container "$device" "$bundle" data)"
# Fresh installation. Both captures must correspond to the very same app launch.
launch="$(xcrun simctl launch "$device" "$bundle" --hb-scene-sequence)"
pid="${launch##*: }"
[[ "$pid" =~ ^[0-9]+$ ]]
for side in left right; do
    pan=0
    if [[ "$side" == right ]]; then
        pan=15
        touch "$data_dir/tmp/hb-scene-pan-right"
    fi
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
cp "$data_dir/tmp/hb-scene-proof.json" "$out/guest-frame-sequence.json"
python3 - "$out/guest-frame-sequence.json" "$pid" <<'CHECK'
import json,sys
with open(sys.argv[1]) as f: p=json.load(f)
assert p["app_pid"]==int(sys.argv[2]) and 0<p["left_guest_frame"]<p["right_guest_frame"], p
assert p["queue_drains"]==p["right_guest_frame"] and p["queue_wraps"]>0 and p["queue_get"]>0x10000,p
assert p["array_frames"]==p["queue_drains"] and p["vertices_fetched"]==207*p["array_frames"],p
assert p["indexed_frames"]==p["array_frames"] and p["indices_fetched"]==p["vertices_fetched"],p
print("Same-process guest counters and indexed fetch evidence:",p)
CHECK
printf '%s\n' 'Verified two Metal camera frames and advancing guest heap counter in one iPhone Simulator process.' > "$out/render-result.txt"
