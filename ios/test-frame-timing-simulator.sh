#!/usr/bin/env bash
# Separate original homebrew app. Prove the ordinary build contains no collector,
# then launch the opt-in app and verify evidence from that exact process.
set -euo pipefail
cd "$(dirname "$0")/.."
[[ "$(uname -s)" == Darwin && "$(uname -m)" == arm64 ]] || {
    echo 'Frame timing smoke requires Apple-silicon macOS and Xcode; not run.' >&2;exit 2;
}
out="${1:-build/frame-timing-simulator}"
mkdir -p "$out"
out="$(cd "$out" && pwd)"
xcrun --find simctl >/dev/null
bash ios/test-frame-timing.sh
(
    unset HB_FRAME_TIMING HB_FRAME_TIMING_PREPARE_ONLY
    HB_SCENE_DEMO=1 HB_TARGET=simulator bash ios/build-ipa.sh "$out/normal"
)
HB_SCENE_DEMO=1 HB_FRAME_TIMING=1 HB_FRAME_TIMING_PREPARE_ONLY=0 HB_TARGET=simulator \
    bash ios/build-ipa.sh "$out/profile"
normal="$out/normal/HomebrewAOT.app"
app="$out/profile/HomebrewAOT.app"
[[ "$(xcrun lipo -archs "$app/HomebrewAOT")" == arm64 ]]
codesign --verify --strict "$app"
cmp "$normal/cell-valley.mesh" "$app/cell-valley.mesh"
xcrun nm -gj "$normal/HomebrewAOT" > "$out/normal.symbols"
xcrun nm -gj "$app/HomebrewAOT" > "$out/timing.symbols"
if grep -Eq '^_hb_frame_timing_(add|summary)$' "$out/normal.symbols";then
    echo 'Ordinary app unexpectedly contains the collector.' >&2;exit 1
fi
grep -Fx _hb_frame_timing_add "$out/timing.symbols"
grep -Fx _hb_frame_timing_summary "$out/timing.symbols"
python3 -B - "$normal" "$app" <<'PY'
from pathlib import Path
import plistlib,sys
from ios.verify_frame_timing_report import TIMING_DOCUMENT_KEYS, check_timing_plist
normal,app=map(Path,sys.argv[1:])
def plist(path):return plistlib.loads((path/"Info.plist").read_bytes())
a,b=plist(normal),plist(app)
assert a["CFBundleIdentifier"]=="dev.homebrew.ppuaot" and not any(key in a for key in TIMING_DOCUMENT_KEYS)
check_timing_plist(b)
assert not (normal/"frame-timing-identity.json").exists() and (app/"frame-timing-identity.json").is_file()
print("Ordinary app has no timing identity or file sharing; opt-in app has both Files access keys.")
PY
xcrun simctl list -j devices available > "$out/available-simulators.json"
read -r type runtime <<< "$(python3 - "$out/available-simulators.json" <<'PY'
import json
import sys
from pathlib import Path
devices=json.loads(Path(sys.argv[1]).read_text())["devices"]
for runtime, listings in reversed(list(devices.items())):
    if ".iOS-" not in runtime:continue
    for device in listings:
        if device.get("isAvailable") and device["name"].startswith("iPhone") and device.get("deviceTypeIdentifier"):
            print(device["deviceTypeIdentifier"],runtime)
            sys.exit()
sys.exit("No available iPhone type/runtime")
PY
)"
[[ -n "$type" && -n "$runtime" ]]
device="$(xcrun simctl create "Homebrew Timing Smoke $$" "$type" "$runtime")"
[[ "$device" =~ ^[0-9A-Fa-f-]{36}$ ]]
cleanup(){
    xcrun simctl shutdown "$device" >/dev/null 2>&1 || true
    xcrun simctl delete "$device" >/dev/null 2>&1 || true
}
trap cleanup EXIT
xcrun simctl boot "$device"
xcrun simctl bootstatus "$device" -b
bundle=dev.homebrew.ppuaot.timing
xcrun simctl install "$device" "$app"
installed="$(xcrun simctl get_app_container "$device" "$bundle" app)"
data="$(xcrun simctl get_app_container "$device" "$bundle" data)"
cmp "$installed/frame-timing-identity.json" "$app/frame-timing-identity.json"
cp "$installed/frame-timing-identity.json" "$out/"
shopt -s nullglob
reports=("$data/Documents/FrameTiming-"*.json)
[[ "${#reports[@]}" == 0 ]]
launch="$(xcrun simctl launch "$device" "$bundle")"
pid="${launch##*: }"
[[ "$pid" =~ ^[1-9][0-9]*$ ]]
for attempt in {1..60};do
    reports=("$data/Documents/FrameTiming-"*.json)
    [[ "${#reports[@]}" != 0 ]] && break
    sleep 1
done
[[ "${#reports[@]}" == 1 ]] || { echo "Expected one timing report, saw ${#reports[@]}" >&2;exit 1; }
cp "${reports[0]}" "$out/frame-timing-report.json"
python3 -B ios/verify_frame_timing_report.py "$out/frame-timing-report.json" "$out/frame-timing-identity.json" "$pid" \
    | tee "$out/timing-result.txt"
