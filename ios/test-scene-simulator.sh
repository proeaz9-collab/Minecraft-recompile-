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
assert p["queue_drains"]==p["right_guest_frame"] and p["queue_wraps"]>0 and p["public_gcm"] and p["queue_get"] in (4096+96,4096+192),p
assert p["array_frames"]==p["queue_drains"] and p["vertices_fetched"]==207*p["array_frames"],p
assert p["indexed_frames"]==p["array_frames"] and p["indices_fetched"]==p["vertices_fetched"],p
print("Same-process guest counters and indexed fetch evidence:",p)
CHECK
printf '%s\n' 'Verified two Metal camera frames and advancing guest heap counter in one iPhone Simulator process.' > "$out/render-result.txt"

# On the same booted simulator, install a *different original guest* to prove
# actual per-pixel depth occlusion, not a label or pre-sorted host geometry.
xcrun simctl terminate "$device" "$bundle"
tmp_depth="$(mktemp -d)"
python3 -B ios/make_depth_demo.py "$tmp_depth/depth.elf"
HB_ELF="$tmp_depth/depth.elf" HB_TARGET=simulator HB_SCENE_DEMO=1 bash ios/build-ipa.sh "$tmp_depth/build"
xcrun simctl uninstall "$device" "$bundle"
xcrun simctl install "$device" "$tmp_depth/build/HomebrewAOT.app"
data_dir="$(xcrun simctl get_app_container "$device" "$bundle" data)"
launch="$(xcrun simctl launch "$device" "$bundle" --hb-scene-sequence --hb-depth-test)"
depth_pid="${launch##*: }"
[[ "$depth_pid" =~ ^[0-9]+$ ]]
for enabled in 0 1; do
    if [[ "$enabled" == 1 ]]; then touch "$data_dir/tmp/hb-scene-pan-right";fi
    ok=false
    for attempt in 1 2 3 4 5; do
        sleep 2
        xcrun simctl io "$device" screenshot "$out/depth-$enabled.png"
        if "${HB_VERIFY_PYTHON:-python3}" ios/verify_depth_screenshot.py "$out/depth-$enabled.png" "$enabled"; then ok=true;break;fi
    done
    "$ok"
done
cp "$data_dir/tmp/hb-scene-proof.json" "$out/depth-frame-sequence.json"
python3 - "$out/depth-frame-sequence.json" "$depth_pid" <<'CHECK_DEPTH'
import json,sys
p=json.load(open(sys.argv[1]))
assert p["app_pid"]==int(sys.argv[2]) and 0<p["left_guest_frame"]<p["right_guest_frame"] and p["vertices_fetched"]==6*p["array_frames"],p
print("Occlusion guest counters",p)
CHECK_DEPTH
printf '%s\n' 'Verified crossing Z planes on/off in a separate original guest with identical geometry and draw order.' >> "$out/render-result.txt"

# Optional for a local run; in CI the ELF is the same original PPC program
# already tested by the compiler job, linked with real public GCM stubs.
if [[ -n "${HB_SCANOUT_ELF:-}" ]]; then
    xcrun simctl terminate "$device" "$bundle"
    tmp_scanout="$(mktemp -d)"
    HB_ELF="$HB_SCANOUT_ELF" HB_ENTRY_FORMAT=opd32 HB_BIND_HOMEBREW=1 HB_TARGET=simulator bash ios/build-ipa.sh "$tmp_scanout/build"
    xcrun simctl uninstall "$device" "$bundle"
    xcrun simctl install "$device" "$tmp_scanout/build/HomebrewAOT.app"
    data_dir="$(xcrun simctl get_app_container "$device" "$bundle" data)"
    launch="$(xcrun simctl launch "$device" "$bundle" --hb-scene-sequence --hb-scanout-test)"
    scan_pid="${launch##*: }"; [[ "$scan_pid" =~ ^[0-9]+$ ]]
    for id in 2 5; do
        if [[ "$id" == 5 ]]; then touch "$data_dir/tmp/hb-scene-pan-right";fi
        ok=false
        for attempt in 1 2 3 4 5; do
            sleep 2; xcrun simctl io "$device" screenshot "$out/scanout-$id.png"
            if "${HB_VERIFY_PYTHON:-python3}" ios/verify_scanout_screenshot.py "$out/scanout-$id.png" "$id";then ok=true;break;fi
        done
        "$ok"
    done
    cp "$data_dir/tmp/hb-scene-proof.json" "$out/scanout-sequence.json"
    python3 - "$out/scanout-sequence.json" "$scan_pid" "$HB_SCANOUT_ELF" <<'CHECK_SCANOUT'
import hashlib,json,sys
path=sys.argv[1];p=json.load(open(path))
assert p['app_pid']==int(sys.argv[2]) and p['left_guest_frame']==1 and p['display_flips']==2,p
assert (p['first_display_id'],p['display_id'],p['display_pitch'])==(2,5,128) and p['public_gcm'] and p['scanout_valid'],p
assert p['queue_drains']==p['indices_fetched']==0,p
p['original_elf_sha256']=hashlib.sha256(open(sys.argv[3],'rb').read()).hexdigest()
with open(path,'w') as f:json.dump(p,f)
print('Actual guest local scanout proof:',p)
CHECK_SCANOUT
    printf '%s\n' 'Verified two public flips and changed pixels from a third, independently linked original guest.' >> "$out/render-result.txt"
fi
