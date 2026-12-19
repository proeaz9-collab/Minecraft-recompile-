#!/usr/bin/env bash
# Requires Apple silicon, Xcode, an iPhone Simulator runtime and Pillow.
set -euo pipefail
cd "$(dirname "$0")/.."
[[ "$(uname -s)" == Darwin && "$(uname -m)" == arm64 ]] || {
    echo 'Requires an Apple-silicon Mac with Xcode. iPhone Simulator was not run.' >&2;exit 2;
}
xcrun --find simctl >/dev/null
export HB_ALPHA_INPUT_ELF="${HB_ALPHA_INPUT_ELF:?set to the original alpha.elf from examples/test_psl1ght.sh}"
out="${1:-build/alpha-simulator}"
renderer="${HB_ALPHA_RENDERER:-Metal}"
verify="${HB_VERIFY_PYTHON:-python3}"
args=(--hb-alpha-test)
case "$renderer" in
  Metal) ;;
  UIKit) args+=(--hb-smoke-software) ;;
  *) echo 'HB_ALPHA_RENDERER must be Metal or UIKit' >&2;exit 2 ;;
esac
"$verify" -c 'import PIL'
mkdir -p "$out"
out="$(cd "$out" && pwd)"
HB_ALPHA_PREPARE_ONLY=0 HB_TARGET=simulator bash ios/build-ipa.sh "$out"
app="$out/HomebrewAOT.app"
[[ "$(xcrun lipo -archs "$app/HomebrewAOT")" == arm64 && ! -e "$app/alpha.elf" ]]
codesign --verify --strict "$app"
xcrun simctl list -j devices available > "$out/available-simulators.json"
read -r device state <<< "$("$verify" - "$out/available-simulators.json" "${HB_SIMULATOR_UDID:-}" <<'PY'
import json, sys
from pathlib import Path
devices = json.loads(Path(sys.argv[1]).read_text())["devices"]
requested = sys.argv[2]
for runtime, entries in reversed(list(devices.items())):
    if ".iOS-" in runtime:
        for item in entries:
            if item.get("isAvailable") and item["name"].startswith("iPhone") and (
                not requested or item["udid"] == requested
            ):
                print(item["udid"], item["state"])
                sys.exit(0)
sys.exit("No matching available iPhone Simulator")
PY
)"
bundle=dev.homebrew.ppuaot.alpha
booted_here=0
cleanup() {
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
data="$(xcrun simctl get_app_container "$device" "$bundle" data)/tmp"
installed="$(xcrun simctl get_app_container "$device" "$bundle" app)"
"$verify" -B ios/alpha_assets.py verify-manifest "$installed/alpha-manifest.json"
mkdir -p "$data"
cp "$installed/alpha-manifest.json" "$out/"
for ((step=1;step<=10;step++));do
    rm -f "$data/hb-alpha-step-$step" "$data/hb-alpha-proof-$step.json" "$data/hb-alpha-frame-$step.argb"
done
launch="$(xcrun simctl launch "$device" "$bundle" "${args[@]}")"
pid="${launch##*: }"
[[ "$pid" =~ ^[0-9]+$ ]]
for ((step=1;step<=10;step++));do
    if ((step>1));then touch "$data/hb-alpha-step-$step";fi
    ok=false
    log="$out/alpha-check-$step.txt"
    proof="$data/hb-alpha-proof-$step.json"
    for ((tries=0;tries<20;tries++));do
        sleep .5
        [[ -f "$proof" ]] || continue
        if ((step<10));then xcrun simctl io "$device" screenshot "$out/alpha-step-$step.png" || continue;fi
        if "$verify" -B ios/verify_alpha_evidence.py sim-step "$data" "$out" "$step" "$pid" "$renderer" >"$log" 2>&1;then
            cp "$proof" "$out/"
            if ((step<10));then cp "$data/hb-alpha-frame-$step.argb" "$out/";fi
            ok=true
            break
        fi
    done
    if [[ "$ok" != true ]];then
        printf 'No verified iPhone Simulator evidence for step %s (%s)\n' "$step" "$renderer" >&2
        if [[ -f "$log" ]];then cat "$log" >&2;fi
        exit 1
    fi
done
printf 'iPhone Simulator (%s): 9 raw ARGB and screenshot pairs, exit 42, PID %s. Not a physical iPhone run.\n' \
    "$renderer" "$pid" | tee "$out/render-result.txt"
