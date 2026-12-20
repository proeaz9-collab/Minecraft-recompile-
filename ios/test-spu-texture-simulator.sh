#!/usr/bin/env bash
# Requires macOS on Apple silicon, Xcode + iPhone Simulator, Python 3 + Pillow.
set -euo pipefail
cd "$(dirname "$0")/.."
fixture="${HB_SPU_TEXTURE_INPUT_DIR:?set the absolute original fixture directory}"
out="${1:-build/spu-texture-simulator}"
renderer="${HB_SPU_TEXTURE_RENDERER:-Metal}"
verify="${HB_VERIFY_PYTHON:-python3}"
args=(--hb-spu-texture-test)
flags=()
case "${HB_SPU_TEXTURE_CASE:-indexed}" in
    indexed) ;;
    mailbox) flags=(--mailbox) ;;
    *) echo 'HB_SPU_TEXTURE_CASE must be indexed or mailbox.' >&2;exit 2 ;;
esac
case "$renderer" in
  Metal) ;;
  UIKit) args+=(--hb-smoke-software) ;;
  *) echo 'HB_SPU_TEXTURE_RENDERER must be Metal or UIKit' >&2;exit 2 ;;
esac
[[ "$(uname -s)" == Darwin && "$(uname -m)" == arm64 ]] || {
    echo 'Requires a real Apple-silicon macOS host with Xcode; not run.' >&2;exit 2;
}
"$verify" -c 'import PIL'
mkdir -p "$out"
out="$(cd "$out" && pwd)"
HB_SPU_TEXTURE_PREPARE_ONLY=0 HB_TARGET=simulator bash ios/build-ipa.sh "$out"
xcrun simctl list -j devices available > "$out/available-simulators.json"
read -r device state <<< "$(python3 - "$out/available-simulators.json" "${HB_SIMULATOR_UDID:-}" <<'PY'
import json,sys
with open(sys.argv[1]) as f:
    devices=json.load(f)['devices']
requested=sys.argv[2]
for runtime,entries in reversed(list(devices.items())):
    if '.iOS-' in runtime:
        for e in entries:
            if e.get('isAvailable') and e['name'].startswith('iPhone') and (not requested or e['udid']==requested):
                print(e['udid'],e['state']);sys.exit(0)
sys.exit('No matching available iPhone Simulator')
PY
)"
bundle=dev.homebrew.ppuaot.sputexture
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
xcrun simctl install "$device" "$out/HomebrewAOT.app"
data="$(xcrun simctl get_app_container "$device" "$bundle" data)"
app="$(xcrun simctl get_app_container "$device" "$bundle" app)"
"$verify" -B ios/spu_texture_assets.py ${flags[@]+"${flags[@]}"} verify "$fixture/spu_texture.elf" "$app"
cp "$app/spu-texture-manifest.json" "$out/"
mkdir -p "$data/tmp"
for step in 1 2 3 4;do rm -f "$data/tmp/hb-spu-texture-step-$step" "$data/tmp/hb-spu-texture-proof-$step.json";done
launch="$(xcrun simctl launch "$device" "$bundle" "${args[@]}")"
pid="${launch##*: }"
[[ "$pid" =~ ^[0-9]+$ ]]
for step in 1 2 3 4; do
    if ((step>1));then touch "$data/tmp/hb-spu-texture-step-$step";fi
    ok=false
    proof="$data/tmp/hb-spu-texture-proof-$step.json"
    log="$out/proof-check-$step.txt"
    for ((tries=0;tries<20;tries++));do
        sleep .5
        if [[ ! -f "$proof" ]] || ! "$verify" -B ios/verify_spu_texture_screenshot.py ${flags[@]+"${flags[@]}"} proof "$proof" "$step" "$pid" "$renderer" >"$log" 2>&1;then continue;fi
        if ((step<4));then
            img="$out/spu-texture-$step.png"
            if ! xcrun simctl io "$device" screenshot "$img" ||
               ! "$verify" -B ios/verify_spu_texture_screenshot.py ${flags[@]+"${flags[@]}"} pixels "$img" "$step" >"$log" 2>&1;then continue;fi
        fi
        cp "$proof" "$out/"
        ok=true;break
    done
    if [[ "$ok" != true ]];then
        printf 'No verified frame/exit proof at step %s (%s), see %s\n' "$step" "$renderer" "$out" >&2
        if [[ -f "$log" ]];then cat "$log" >&2;fi
        exit 1
    fi
done
printf 'Original SPU DMA texture (%s): three iPhone Simulator frames (%s), 1728 screenshot samples, exit 42.\n' \
    "${HB_SPU_TEXTURE_CASE:-indexed}" "$renderer" | tee "$out/render-result.txt"
