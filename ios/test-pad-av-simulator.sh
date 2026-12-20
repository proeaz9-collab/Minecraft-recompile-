#!/usr/bin/env bash
# Requires a real Apple-silicon Xcode and iPhone Simulator. Input is scripted;
# PCM packets prove native app output, not physical controller/audio hardware.
set -euo pipefail
cd "$(dirname "$0")/.."
[[ "$(uname -s)" == Darwin && "$(uname -m)" == arm64 ]] || {
    echo 'Pad A/V requires real Apple-silicon macOS and Xcode; not run.' >&2;exit 2;
}
fixture="${HB_PAD_AV_INPUT_DIR:?set the absolute Linux pad A/V fixture directory}"
out="${1:-build/pad-av-simulator}"
verify="${HB_VERIFY_PYTHON:-python3}"
"$verify" -c 'import PIL'
xcrun --find simctl >/dev/null
mkdir -p "$out"
out="$(cd "$out" && pwd)"
HB_PAD_AV_INPUT_ELF="$fixture/pad_av.elf" HB_PAD_AV_PREPARE_ONLY=0 HB_TARGET=simulator \
    bash ios/build-ipa.sh "$out"
localapp="$out/HomebrewAOT.app"
[[ "$(xcrun lipo -archs "$localapp/HomebrewAOT")" == arm64 ]]
codesign --verify --strict "$localapp"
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
bundle=dev.homebrew.ppuaot.padav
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
xcrun simctl install "$device" "$localapp"
installed="$(xcrun simctl get_app_container "$device" "$bundle" app)"
data="$(xcrun simctl get_app_container "$device" "$bundle" data)/tmp"
"$verify" -B ios/pad_av_assets.py verify "$fixture/pad_av.elf" "$installed/pad-av-manifest.json"
cp "$installed/pad-av-manifest.json" "$out/"
mkdir -p "$data"
for ((step=1;step<=11;step++));do
    rm -f "$data/hb-pad-av-step-$step" "$data/hb-pad-av-proof-$step.json" "$data/hb-pad-av-frame-$step.bin"
done
launch="$(xcrun simctl launch "$device" "$bundle" --hb-pad-av-test)"
pid="${launch##*: }"
[[ "$pid" =~ ^[0-9]+$ ]]
: > "$out/simulator.av"
for ((step=1;step<=11;step++));do
    if ((step>1));then touch "$data/hb-pad-av-step-$step";fi
    proof="$data/hb-pad-av-proof-$step.json"
    packet="$data/hb-pad-av-frame-$step.bin"
    png="$out/pad-av-$step.png"
    check="$out/step-$step.log";ok=false
    flags=()
    if ((step<11));then flags=(--packet "$packet");fi
    for ((tries=0;tries<22;tries++));do
        sleep .5
        if [[ ! -f "$proof" ]] ||
           ! "$verify" -B ios/verify_pad_av_simulator.py step "$proof" "$step" "$pid" ${flags[@]+"${flags[@]}"} >"$check" 2>&1;then
            continue
        fi
        if ((step<11));then
            if ! xcrun simctl io "$device" screenshot "$png" ||
               ! "$verify" -B ios/verify_pad_av_simulator.py pixels "$png" "$step" >>"$check" 2>&1;then continue;fi
            cp "$packet" "$out/"
            cat "$packet" >> "$out/simulator.av"
        else
            [[ ! -e "$packet" ]]
        fi
        cp "$proof" "$out/"
        ok=true;break
    done
    if [[ "$ok" != true ]];then
        printf 'No verified pad A/V evidence at step %s, see %s\n' "$step" "$out" >&2
        if [[ -f "$check" ]];then cat "$check" >&2;fi
        exit 1
    fi
done
"$verify" -B examples/check_pad_av.py "$out/simulator.av"
if [[ -f "$fixture/observed.av" ]];then
    cmp "$fixture/observed.av" "$out/simulator.av"
fi
"$verify" - "$out" <<'PY' | tee "$out/render-result.txt"
import json,sys
from pathlib import Path
out=Path(sys.argv[1])
scheduled=sum(json.loads((out/f"hb-pad-av-proof-{i}.json").read_text())["audio_scheduled"] for i in range(1,12))
print(f"10 Metal iPhone Simulator screenshots and three byte-exact stereo PCM blocks; guest exit 42.")
print(f"AVAudioEngine scheduled {scheduled}/3 blocks. Injected input; no physical pad or audible playback verified.")
PY
