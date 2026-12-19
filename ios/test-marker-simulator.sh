#!/usr/bin/env bash
# Real Simulator stage; do not use on Linux. Uses the known original Linux-tested ELF.
set -euo pipefail
cd "$(dirname "$0")/.."
elf="${HB_MARKER_ELF:?set HB_MARKER_ELF to the original examples/test_psl1ght.sh output}"
out="${1:-build/marker-simulator}"
mkdir -p "$out"
out="$(cd "$out" && pwd)"
elf="$(cd "$(dirname "$elf")" && pwd)/$(basename "$elf")"
renderer="${HB_MARKER_RENDERER:-Metal}"
verify="${HB_VERIFY_PYTHON:-python3}"
args=(--hb-marker-test)
case "$renderer" in
  Metal) ;;
  UIKit) args+=(--hb-smoke-software) ;;
  *) echo 'HB_MARKER_RENDERER must be Metal or UIKit' >&2;exit 2 ;;
esac
xcrun simctl list -j devices available > "$out/available-simulators.json"
read -r device status <<< "$(python3 - "$out/available-simulators.json" <<'PY'
import json,sys
d=json.load(open(sys.argv[1]))['devices']
for k,entries in reversed(list(d.items())):
    if '.iOS-' in k:
        for e in entries:
            if e.get('isAvailable') and e['name'].startswith('iPhone'):
                print(e['udid'],e['state']);sys.exit()
sys.exit('No available iPhone Simulator')
PY
)"
HB_MARKER_DEMO=1 HB_MARKER_PREPARE_ONLY=0 HB_ELF="$elf" HB_TARGET=simulator bash ios/build-ipa.sh "$out"
if [[ "$status" != Booted ]];then
    xcrun simctl boot "$device"
    trap 'xcrun simctl shutdown "$device" >/dev/null 2>&1 || true' EXIT
fi
xcrun simctl bootstatus "$device" -b
bundle=dev.homebrew.ppuaot.marker
xcrun simctl terminate "$device" "$bundle" >/dev/null 2>&1 || true
xcrun simctl install "$device" "$out/HomebrewAOT.app"
data="$(xcrun simctl get_app_container "$device" "$bundle" data)"
app="$(xcrun simctl get_app_container "$device" "$bundle" app)"
"$verify" ios/verify_marker_screenshot.py manifest "$app/marker-manifest.json" "$elf" "$app/marker.rgb"
cp "$app/marker-manifest.json" "$out/"
# Only known local smoke files for this dedicated bundle; preserve unrelated files.
for step in 1 2 3 4 5 6 7;do rm -f "$data/tmp/hb-marker-step-$step" "$data/tmp/hb-marker-proof-$step.json";done
launch="$(xcrun simctl launch "$device" "$bundle" "${args[@]}")"
pid="${launch##*: }"
[[ "$pid" =~ ^[0-9]+$ ]]
for step in 1 2 3 4 5 6 7; do
    if ((step>1));then touch "$data/tmp/hb-marker-step-$step";fi
    ok=false
    for attempt in 1 2 3 4 5;do
        sleep 2
        proof="$data/tmp/hb-marker-proof-$step.json"
        if [[ ! -f "$proof" ]] || ! "$verify" ios/verify_marker_screenshot.py proof "$proof" "$step" "$pid" "$renderer";then continue;fi
        if ((step<7));then
            xcrun simctl io "$device" screenshot "$out/marker-$step.png"
            if ! "$verify" ios/verify_marker_screenshot.py pixels "$out/marker-$step.png" "$step";then continue;fi
        fi
        cp "$proof" "$out/"
        ok=true;break
    done
    "$ok"
done
printf 'Original homebrew 6-frame marker sequence completed on iPhone Simulator (%s); exact input and guest exit 42 verified.\n' "$renderer" | tee "$out/render-result.txt"
