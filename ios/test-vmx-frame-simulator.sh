#!/usr/bin/env bash
# Apple Silicon + Xcode + an iPhone Simulator + Pillow. No CI or physical device.
set -euo pipefail
cd "$(dirname "$0")/.."
if [[ "$(uname -s)" != Darwin || "$(uname -m)" != arm64 ]];then
    echo 'VMX frame Simulator verification requires Apple-silicon macOS and Xcode.' >&2;exit 2
fi
xcrun --find simctl >/dev/null
export HB_VMX_FRAME_INPUT_DIR="${HB_VMX_FRAME_INPUT_DIR:?set to one original VMX frame input directory}"
out="${1:-build/vmx-frame-simulator}"
verify="${HB_VERIFY_PYTHON:-python3}"
"$verify" -c 'import PIL'
mkdir -p "$out"; out="$(cd "$out" && pwd)"
HB_TARGET=simulator HB_VMX_FRAME_PREPARE_ONLY=0 bash ios/build-ipa.sh "$out"
app="$out/HomebrewAOT.app"
[[ "$(xcrun lipo -archs "$app/HomebrewAOT")" == arm64 ]]
codesign --verify --strict "$app"
xcrun simctl list -j devices available > "$out/available-simulators.json"
read -r device state <<< "$("$verify" - "$out/available-simulators.json" "${HB_SIMULATOR_UDID:-}" <<'PY'
import json,sys
from pathlib import Path
devices=json.loads(Path(sys.argv[1]).read_text())["devices"]
for runtime,items in reversed(list(devices.items())):
    if ".iOS-" not in runtime:
        continue
    for item in items:
        if item.get("isAvailable") and item["name"].startswith("iPhone") and (
            not sys.argv[2] or item["udid"]==sys.argv[2]
        ):
            print(item["udid"],item["state"]);sys.exit()
sys.exit("No matching available iPhone Simulator")
PY
)"
bundle=dev.homebrew.ppuaot.vmxframe
booted_here=0
cleanup(){
    xcrun simctl terminate "$device" "$bundle" >/dev/null 2>&1 || true
    if ((booted_here));then xcrun simctl shutdown "$device" >/dev/null 2>&1 || true;fi
}
trap cleanup EXIT
if [[ "$state" != Booted ]];then
    xcrun simctl boot "$device"
    booted_here=1
fi
xcrun simctl bootstatus "$device" -b
xcrun simctl terminate "$device" "$bundle" >/dev/null 2>&1 || true
xcrun simctl install "$device" "$app"
installed="$(xcrun simctl get_app_container "$device" "$bundle" app)"
"$verify" -B ios/vmx_frame_assets.py verify "$HB_VMX_FRAME_INPUT_DIR" "$installed"
cp "$installed/vmx-frame-manifest.json" "$out/"
launch="$(xcrun simctl launch "$device" "$bundle")"
pid="${launch##*: }"
[[ "$pid" =~ ^[0-9]+$ ]]
for ((tries=0;tries<20;tries++));do
    sleep .5
    xcrun simctl io "$device" screenshot "$out/vmx-frame.png"
    if "$verify" -B ios/vmx_frame_assets.py verify "$HB_VMX_FRAME_INPUT_DIR" "$installed" \
           --screenshot "$out/vmx-frame.png" >"$out/render-result.txt" 2>&1;then
        printf 'Original resource, iPhone Simulator app process %s. Not a physical iPhone test.\n' "$pid" >>"$out/render-result.txt"
        cat "$out/render-result.txt"
        exit 0
    fi
done
cat "$out/render-result.txt" >&2
exit 1
