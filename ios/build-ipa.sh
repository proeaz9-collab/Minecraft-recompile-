#!/usr/bin/env bash
# macOS + Xcode; no signing identity, provisioning profile or retail files.
set -euo pipefail
root="$(cd "$(dirname "$0")/.." && pwd)"
cd "$root"
out="${1:-build/ios}"
mkdir -p "$out"
out="$(cd "$out" && pwd)"
tmp="$(mktemp -d)"
trap 'rm -rf "$tmp"' EXIT
app="$tmp/Payload/HomebrewAOT.app"
mkdir -p "$app"
if [[ -n "${HB_BUILD_INFO:-}" ]]; then
    install -m 644 "$HB_BUILD_INFO" "$app/build-info.json"
fi
elf="${HB_ELF:-$tmp/demo.elf}"
entry_format="${HB_ENTRY_FORMAT:-auto}"
bind_sysfs="${HB_BIND_SYSFS:-0}"
bind_homebrew="${HB_BIND_HOMEBREW:-0}"
spu_demo="${HB_SPU_DEMO:-0}"
spu_prepare="${HB_SPU_PREPARE_ONLY:-0}"
texture_source="${HB_SPU_TEXTURE_INPUT_DIR:-}"
texture_prepare="${HB_SPU_TEXTURE_PREPARE_ONLY:-0}"
texture_flags=()
pad_av_source="${HB_PAD_AV_INPUT_ELF:-}"
pad_av_prepare="${HB_PAD_AV_PREPARE_ONLY:-0}"
if [[ "$pad_av_prepare" == 1 && -z "$pad_av_source" ]];then
    echo 'HB_PAD_AV_PREPARE_ONLY requires HB_PAD_AV_INPUT_ELF' >&2;exit 2
fi
if [[ -n "$pad_av_source" && "$pad_av_prepare" != 1 && "${HB_TARGET:-device}" != simulator ]];then
    echo 'The injected pad A/V profile is Simulator-only.' >&2;exit 2
fi
case "${HB_SPU_TEXTURE_CASE:-indexed}" in
    indexed) ;;
    mailbox)
        if [[ -z "$texture_source" ]];then
            echo 'Mailbox scanout needs HB_SPU_TEXTURE_INPUT_DIR.' >&2;exit 2
        fi
        texture_flags=(--mailbox)
        ;;
    *) echo 'HB_SPU_TEXTURE_CASE must be indexed or mailbox.' >&2;exit 2 ;;
esac
alpha_source="${HB_ALPHA_INPUT_ELF:-}"
alpha_prepare="${HB_ALPHA_PREPARE_ONLY:-0}"
scanout_source="${HB_SCANOUT_INPUT_ELF:-}"
scanout_prepare="${HB_SCANOUT_PREPARE_ONLY:-0}"
vmx_source="${HB_VMX_FRAME_INPUT_DIR:-}"
vmx_prepare="${HB_VMX_FRAME_PREPARE_ONLY:-0}"
if [[ -n "$pad_av_source" ]];then
    if [[ -n "${HB_ELF:-}${HB_OPD32_ROOTS:-}${HB_ENTRY_FORMAT:-}$texture_source$alpha_source$scanout_source$vmx_source" ||
          "$spu_demo" == 1 || "$spu_prepare" == 1 || "$texture_prepare" == 1 || "$alpha_prepare" == 1 ||
          "$scanout_prepare" == 1 || "$vmx_prepare" == 1 || "${HB_SCENE_DEMO:-0}" == 1 ||
          "${HB_MARKER_DEMO:-0}" == 1 || "${HB_MARKER_PREPARE_ONLY:-0}" == 1 ||
          "${HB_STATIC_TLS:-0}" == 1 || "$bind_sysfs" == 1 ]];then
        echo 'Pad A/V needs its own original ELF and no other profile.' >&2;exit 2
    fi
    elf="$tmp/pad_av.elf"; entry_format=opd32; bind_homebrew=1
    python3 -B ios/pad_av_assets.py prepare "$pad_av_source" "$tmp" "$app"
fi
if [[ "$vmx_prepare" == 1 && -z "$vmx_source" ]];then
    echo 'HB_VMX_FRAME_PREPARE_ONLY requires HB_VMX_FRAME_INPUT_DIR' >&2;exit 2
fi
if [[ -n "$vmx_source" ]];then
    if [[ -n "${HB_ELF:-}${HB_OPD32_ROOTS:-}${HB_ENTRY_FORMAT:-}$texture_source$alpha_source$scanout_source" ||
          "$spu_demo" == 1 || "$spu_prepare" == 1 || "$texture_prepare" == 1 || "$alpha_prepare" == 1 ||
          "$scanout_prepare" == 1 || "${HB_SCENE_DEMO:-0}" == 1 || "${HB_MARKER_DEMO:-0}" == 1 ||
          "${HB_MARKER_PREPARE_ONLY:-0}" == 1 || "${HB_STATIC_TLS:-0}" == 1 || "$bind_sysfs" == 1 ]];then
        echo 'VMX frame requires its own original ELF and strip resource.' >&2;exit 2
    fi
    elf="$tmp/vmx-frame.elf"; entry_format=opd32; bind_homebrew=1
    python3 -B ios/vmx_frame_assets.py prepare "$vmx_source" "$tmp" "$app"
fi
if [[ "$scanout_prepare" == 1 && -z "$scanout_source" ]];then
    echo 'HB_SCANOUT_PREPARE_ONLY requires HB_SCANOUT_INPUT_ELF' >&2;exit 2
fi
if [[ -n "$scanout_source" ]];then
    if [[ -n "${HB_ELF:-}${HB_OPD32_ROOTS:-}${HB_ENTRY_FORMAT:-}$texture_source$alpha_source" ||
          "$spu_demo" == 1 || "$spu_prepare" == 1 || "$texture_prepare" == 1 || "$alpha_prepare" == 1 ||
          "${HB_SCENE_DEMO:-0}" == 1 || "${HB_MARKER_DEMO:-0}" == 1 || "${HB_MARKER_PREPARE_ONLY:-0}" == 1 ||
          "${HB_STATIC_TLS:-0}" == 1 || "$bind_sysfs" == 1 ]];then
        echo 'Scanout profile requires its own original ELF, not another input profile.' >&2;exit 2
    fi
    elf="$tmp/scanout.elf"; entry_format=opd32; bind_homebrew=1
    python3 -B ios/scanout_assets.py prepare "$scanout_source" "$tmp" "$app"
fi
if [[ "$alpha_prepare" == 1 && -z "$alpha_source" ]];then
    echo 'HB_ALPHA_PREPARE_ONLY requires HB_ALPHA_INPUT_ELF' >&2;exit 2
fi
if [[ -n "$alpha_source" ]];then
    if [[ -n "${HB_ELF:-}${HB_OPD32_ROOTS:-}$texture_source" || "$texture_prepare" == 1 ||
          "$spu_demo" == 1 || "$spu_prepare" == 1 || "${HB_SCENE_DEMO:-0}" == 1 ||
          "${HB_MARKER_DEMO:-0}" == 1 || "${HB_MARKER_PREPARE_ONLY:-0}" == 1 ||
          "${HB_STATIC_TLS:-0}" == 1 || "$bind_sysfs" == 1 ]];then
        echo 'Alpha probe is a dedicated original fixture, not an external ELF profile.' >&2;exit 2
    fi
    elf="$tmp/alpha.elf"; entry_format=opd32; bind_homebrew=1
    python3 -B ios/alpha_assets.py prepare "$alpha_source" "$tmp" "$app"
fi
if [[ "$texture_prepare" == 1 && -z "$texture_source" ]];then
    echo 'HB_SPU_TEXTURE_PREPARE_ONLY requires HB_SPU_TEXTURE_INPUT_DIR' >&2;exit 2
fi
if [[ -n "$texture_source" ]];then
    if [[ -n "${HB_ELF:-}${HB_OPD32_ROOTS:-}" || "$spu_demo" == 1 ||
          "${HB_SCENE_DEMO:-0}" == 1 || "${HB_MARKER_DEMO:-0}" == 1 ||
          "${HB_STATIC_TLS:-0}" == 1 || "$bind_sysfs" == 1 ]];then
        echo 'SPU texture profile is restricted to its original fixture ELFs and indexed pack.' >&2;exit 2
    fi
    elf="$tmp/spu_texture.elf"; entry_format=opd32; bind_homebrew=1
    python3 -B ios/spu_texture_assets.py ${texture_flags[@]+"${texture_flags[@]}"} prepare "$texture_source" "$tmp" "$app"
fi
if [[ "$spu_prepare" == 1 && "$spu_demo" != 1 ]];then
    echo 'HB_SPU_PREPARE_ONLY requires HB_SPU_DEMO=1' >&2;exit 2
fi
if [[ "$spu_demo" == 1 ]];then
    if [[ -n "${HB_ELF:-}${HB_OPD32_ROOTS:-}" || "${HB_SCENE_DEMO:-0}" == 1 ||
          "${HB_MARKER_DEMO:-0}" == 1 || "${HB_STATIC_TLS:-0}" == 1 ]];then
        echo 'SPU probe is a dedicated original fixture, not a profile for external ELFs.' >&2;exit 2
    fi
    entry_format=auto;bind_sysfs=0;bind_homebrew=0
    python3 -B ios/make_spu_job_demo.py "$elf" --spu-elf "$tmp/spu.elf"
fi
marker_demo="${HB_MARKER_DEMO:-0}"
marker_prepare="${HB_MARKER_PREPARE_ONLY:-0}"
if [[ "$marker_prepare" == 1 && "$marker_demo" != 1 ]];then
    echo 'HB_MARKER_PREPARE_ONLY requires HB_MARKER_DEMO=1' >&2;exit 2
fi
if [[ "$marker_demo" == 1 ]];then
    if [[ -z "${HB_ELF:-}" || "${HB_SCENE_DEMO:-0}" == 1 || "${HB_STATIC_TLS:-0}" == 1 ]];then
        echo 'Marker demo needs the original marker ELF; scene/TLS profiles are separate.' >&2;exit 2
    fi
    entry_format=opd32;bind_homebrew=1
    python3 -B ios/marker_assets.py "$elf" "$app"
fi
frame_timing="${HB_FRAME_TIMING:-0}"
frame_timing_prepare="${HB_FRAME_TIMING_PREPARE_ONLY:-0}"
if [[ "$frame_timing" == 1 ]];then
    if [[ "${HB_SCENE_DEMO:-0}" != 1 || -n "${HB_ELF:-}$texture_source$alpha_source$scanout_source$vmx_source$pad_av_source${HB_OPD32_ROOTS:-}" ||
          "$spu_demo" == 1 || "$marker_demo" == 1 || "${HB_STATIC_TLS:-0}" == 1 || "${HB_SAVE_PROBE:-0}" == 1 || "$bind_sysfs" == 1 ]];then
        echo 'Frame timing requires the standalone original indexed scene.' >&2;exit 2
    fi
elif [[ "$frame_timing" != 0 || "$frame_timing_prepare" == 1 ]];then
    echo 'Frame timing preparation requires HB_FRAME_TIMING=1.' >&2;exit 2
fi
if [[ -z "${HB_ELF:-}$texture_source$alpha_source$scanout_source$vmx_source$pad_av_source" && "$spu_demo" != 1 ]]; then
  if [[ "${HB_SCENE_DEMO:-0}" == 1 ]]; then
    python3 -B ios/make_scene_demo.py "$elf" --public-gcm --indexed --arrays --queue --pad-imports --imports --opd32 --fifo --streaming --asset "$app/cell-valley.mesh"
    entry_format=opd32; bind_homebrew=1
  else python3 -B ios/make_bridge_demo.py "$elf" --mode menu; fi
fi
save_probe="${HB_SAVE_PROBE:-0}"
save_prepare="${HB_SAVE_PREPARE_ONLY:-0}"
if [[ "$save_prepare" == 1 && "$save_probe" != 1 ]];then
    echo 'HB_SAVE_PREPARE_ONLY requires HB_SAVE_PROBE=1.' >&2;exit 2
fi
if [[ "$save_probe" == 1 ]];then
    if [[ -z "${HB_ELF:-}" || -n "$texture_source$alpha_source$scanout_source$vmx_source$pad_av_source${HB_OPD32_ROOTS:-}" ||
          "$spu_demo" == 1 || "$marker_demo" == 1 || "${HB_SCENE_DEMO:-0}" == 1 ||
          "${HB_STATIC_TLS:-0}" == 1 || "$bind_homebrew" == 1 ]];then
        echo 'Save probe needs a separate original readable ELF.' >&2;exit 2
    fi
    entry_format=opd32;bind_sysfs=1
    python3 -B - "$elf" "$app/save-probe-identity.json" <<'SAVE_IDENTITY'
import hashlib
import json
import sys
from pathlib import Path
source, output = map(Path, sys.argv[1:])
output.write_text(json.dumps({"profile":"homebrew-save-relaunch",
                              "elf_sha256":hashlib.sha256(source.read_bytes()).hexdigest()})+"\n")
SAVE_IDENTITY
elif [[ "$save_probe" != 0 ]];then
    echo 'HB_SAVE_PROBE must be 0 or 1.' >&2;exit 2
fi
translate_options=(--entry-format "$entry_format")
if [[ "${HB_STATIC_TLS:-0}" == 1 ]]; then translate_options+=(--static-tls); fi
if [[ "$bind_homebrew" == 1 ]]; then translate_options+=(--bind-homebrew); fi
if [[ "$bind_sysfs" == 1 ]]; then translate_options+=(--bind-sysfs); fi
# Space-separated known numeric descriptor addresses; no command evaluation.
if [[ -n "${HB_OPD32_ROOTS:-}" ]]; then
    read -r -a roots <<< "$HB_OPD32_ROOTS"
    for root_addr in "${roots[@]}"; do translate_options+=(--opd32-root "$root_addr"); done
fi
python3 tools/ppu_aot.py "$elf" "${translate_options[@]}" -o "$tmp/guest.c"
if [[ "$frame_timing" == 1 ]];then
    python3 -B - "$elf" "$app/cell-valley.mesh" "$app/frame-timing-identity.json" <<'FRAME_IDENTITY'
import hashlib
import json
import sys
from pathlib import Path
elf, mesh, out = map(Path, sys.argv[1:])
out.write_text(json.dumps({"profile":"original-indexed-cell-valley-timing-v1",
                 "elf_sha256":hashlib.sha256(elf.read_bytes()).hexdigest(),
                 "mesh_sha256":hashlib.sha256(mesh.read_bytes()).hexdigest(),
                 "scalar_runtime_sha256":hashlib.sha256(Path("runtime/ppu.c").read_bytes()).hexdigest()},
                 sort_keys=True)+"\n")
FRAME_IDENTITY
    if [[ "$frame_timing_prepare" == 1 ]];then
        mkdir "$out/frame-timing-prepared"
        install -m 644 "$tmp/guest.c" "$elf" "$app/cell-valley.mesh" "$app/frame-timing-identity.json" "$out/frame-timing-prepared"
        printf '%s\n' 'Prepared original frame-timing source and identity only: no Apple binary or IPA.'
        exit 0
    fi
fi
if [[ "$save_prepare" == 1 ]];then
    mkdir "$out/save-prepared"
    install -m 644 "$tmp/guest.c" "$elf" "$app/save-probe-identity.json" "$out/save-prepared"
    printf '%s\n' 'Prepared save probe C and original ELF only: no Apple binary or IPA.'
    exit 0
fi
if [[ "$pad_av_prepare" == 1 ]];then
    mkdir "$out/pad-av-prepared"
    install -m 644 "$tmp/guest.c" "$app/pad-av-manifest.json" "$out/pad-av-prepared"
    printf '%s\n' 'Prepared original pad A/V C and build identity: no Apple binary or IPA.'
    exit 0
fi
if [[ "$vmx_prepare" == 1 ]];then
    mkdir "$out/vmx-frame-prepared"
    install -m 644 "$tmp/guest.c" "$app/vmx-frame.rgba" "$app/vmx-frame-manifest.json" "$out/vmx-frame-prepared"
    printf '%s\n' 'Prepared VMX frame C and resource identity only: no Apple binary or IPA.'
    exit 0
fi
if [[ "$scanout_prepare" == 1 ]];then
    mkdir "$out/scanout-prepared"
    install -m 644 "$tmp/guest.c" "$app/scanout-manifest.json" "$out/scanout-prepared"
    printf '%s\n' 'Prepared the scanout C and build identity only: no Apple binary or IPA.'
    exit 0
fi
if [[ "$alpha_prepare" == 1 ]];then
    mkdir "$out/alpha-prepared"
    install -m 644 "$tmp/guest.c" "$elf" "$app/alpha-manifest.json" "$out/alpha-prepared"
    printf '%s\n' 'Prepared alpha-cutout inputs and translated C only: no Apple binary or IPA.'
    exit 0
fi
if [[ "$texture_prepare" == 1 ]];then
    mkdir "$out/spu-texture-prepared"
    install -m 644 "$tmp/guest.c" "$elf" "$app/texture.hbpack" "$app/texture_worker.elf" \
        "$app/spu-texture-manifest.json" "$out/spu-texture-prepared"
    printf '%s\n' 'Prepared SPU texture inputs and translated C only: no Apple binary or IPA.'
    exit 0
fi
if [[ "$spu_prepare" == 1 ]];then
    mkdir "$out/spu-prepared"
    install -m 644 "$tmp/guest.c" "$elf" "$tmp/spu.elf" "$out/spu-prepared"
    printf '%s\n' 'Prepared original PPU/SPU inputs and translated C only: no Apple binary or IPA.'
    exit 0
fi
if [[ "$marker_prepare" == 1 ]];then
    mkdir "$out/marker-prepared"
    install -m 644 "$tmp/guest.c" "$app/marker.rgb" "$app/marker-manifest.json" "$out/marker-prepared"
    printf '%s\n' 'Prepared marker sources and palette only: no Apple binary or IPA.'
    exit 0
fi
case "${HB_TARGET:-device}" in
    device) platform=iphoneos; target=arm64-apple-ios15.0 ;;
    simulator) platform=iphonesimulator; target=arm64-apple-ios15.0-simulator ;;
    *) echo "Unknown HB_TARGET" >&2; exit 2 ;;
esac
if [[ -n "$vmx_source" && ("$(uname -s)" != Darwin || ! -x /usr/bin/xcrun) ]];then
    echo 'Native VMX frame build needs macOS with Xcode. Linux can only prepare and verify it.' >&2;exit 2
fi
if [[ -n "$scanout_source" && ("$(uname -s)" != Darwin || ! -x /usr/bin/xcrun) ]];then
    echo 'Native scanout build needs macOS with Xcode. Linux can only prepare and verify it.' >&2;exit 2
fi
if [[ -n "$alpha_source" && ("$(uname -s)" != Darwin || ! -x /usr/bin/xcrun) ]];then
    echo 'Native alpha build needs macOS with Xcode. Linux can only prepare and verify the fixture.' >&2;exit 2
fi
if [[ -n "$texture_source" && ("$(uname -s)" != Darwin || ! -x /usr/bin/xcrun) ]];then
    echo 'Native SPU texture build requires macOS with Xcode; only preparation is available here.' >&2;exit 2
fi
if [[ -n "$pad_av_source" && ("$(uname -s)" != Darwin || ! -x /usr/bin/xcrun) ]];then
    echo 'Native pad A/V needs Apple-silicon macOS with Xcode; not run.' >&2;exit 2
fi
if [[ "$save_probe" == 1 && ("$(uname -s)" != Darwin || ! -x /usr/bin/xcrun) ]];then
    echo 'Native save-probe builds require macOS with Xcode; only preparation is available here.' >&2;exit 2
fi
if [[ "$frame_timing" == 1 && ("$(uname -s)" != Darwin || ! -x /usr/bin/xcrun) ]];then
    echo 'Native frame-timing builds require macOS with Xcode; only preparation is available here.' >&2;exit 2
fi
sdk="$(xcrun --sdk "$platform" --show-sdk-path)"
cc="$(xcrun --sdk "$platform" --find clang)"
args=(-target "$target" -isysroot "$sdk" -O2 -I runtime -I runtime/cell -I ios)
"$cc" "${args[@]}" -std=c11 -c "$tmp/guest.c" -o "$tmp/guest.o"
"$cc" "${args[@]}" -std=c11 -c runtime/ppu.c -o "$tmp/ppu.o"
"$cc" "${args[@]}" -std=c11 -c ios/HostSurface.c -o "$tmp/surface.o"
"$cc" "${args[@]}" -std=c11 -c ios/SPUTextureHost.c -o "$tmp/texture-host.o"
"$cc" "${args[@]}" -std=c11 -c ios/AlphaHost.c -o "$tmp/alpha-host.o"
"$cc" "${args[@]}" -std=c11 -c ios/RSXClear.c -o "$tmp/rsx.o"
"$cc" "${args[@]}" -std=c11 -c runtime/cell/lv2.c -o "$tmp/lv2.o"
"$cc" "${args[@]}" -std=c11 -c runtime/cell/rofs.c -o "$tmp/fs.o"
"$cc" "${args[@]}" -std=c11 -c runtime/cell/ppu_lv2.c -o "$tmp/dispatch.o"
"$cc" "${args[@]}" -std=c11 -c runtime/cell/spu.c -o "$tmp/spu.o"
"$cc" "${args[@]}" -std=c11 -c runtime/cell/spu_elf.c -o "$tmp/spu_elf.o"
"$cc" "${args[@]}" -std=c11 -c runtime/cell/pad.c -o "$tmp/pad.o"
"$cc" "${args[@]}" -std=c11 -c runtime/cell/ppu_pad.c -o "$tmp/ppu-pad.o"
"$cc" "${args[@]}" -std=c11 -c ios/RSXArrays.c -o "$tmp/arrays.o"
"$cc" "${args[@]}" -std=c11 -c ios/RSXQueue.c -o "$tmp/queue.o"
extra_objects=();bridge_flags=()
if [[ "$frame_timing" == 1 ]];then
    "$cc" "${args[@]}" -std=c11 -c ios/FrameTiming.c -o "$tmp/frame-timing.o"
    extra_objects+=("$tmp/frame-timing.o")
fi
if [[ "$save_probe" == 1 ]];then
    "$cc" "${args[@]}" -std=c11 -c ios/GuestSave.c -o "$tmp/save.o"
    extra_objects+=("$tmp/save.o")
fi
if [[ "$spu_demo" == 1 ]];then
    bridge_flags=(-DHB_TEST_SPU)
    for unit in hb_spu_job;do
        "$cc" "${args[@]}" -std=c11 -c "runtime/cell/$unit.c" -o "$tmp/$unit.o"
        extra_objects+=("$tmp/$unit.o")
    done
fi
"$cc" "${args[@]}" ${bridge_flags[@]+"${bridge_flags[@]}"} -std=c11 -c ios/GuestBridge.c -o "$tmp/bridge.o"
"$cc" "${args[@]}" -std=c11 -c ios/RSXScene.c -o "$tmp/scene.o"
"$cc" "${args[@]}" -std=c11 -c ios/HomebrewMenu.c -o "$tmp/menu.o"
"$cc" "${args[@]}" -DHB_SAVE_PROBE="$save_probe" -DHB_FRAME_TIMING="$frame_timing" -fobjc-arc -fblocks -c ios/Main.m -o "$tmp/app.o"
"$cc" "${args[@]}" ${extra_objects[@]+"${extra_objects[@]}"} "$tmp/guest.o" "$tmp/ppu.o" "$tmp/lv2.o" "$tmp/dispatch.o" "$tmp/spu.o" "$tmp/spu_elf.o" "$tmp/fs.o" "$tmp/pad.o" "$tmp/ppu-pad.o" "$tmp/surface.o" "$tmp/texture-host.o" "$tmp/alpha-host.o" "$tmp/rsx.o" "$tmp/bridge.o" "$tmp/queue.o" "$tmp/arrays.o" "$tmp/menu.o" "$tmp/scene.o" "$tmp/app.o" \
    -framework Foundation -framework UIKit -framework CoreGraphics -framework GameController \
    -framework QuartzCore -framework Metal -framework MetalKit -framework AVFoundation -o "$app/HomebrewAOT"
if [[ "${HB_SCENE_DEMO:-0}" == 1 ]]; then
    xcrun --sdk "$platform" metal -c ios/RSXScene.metal -o "$tmp/scene.air"
    xcrun --sdk "$platform" metallib "$tmp/scene.air" -o "$app/RSXScene.metallib"
fi
plutil -convert binary1 -o "$app/Info.plist" ios/Info.plist
if [[ "$frame_timing" == 1 ]];then
    plutil -replace CFBundleIdentifier -string dev.homebrew.ppuaot.timing "$app/Info.plist"
    plutil -replace CFBundleDisplayName -string 'Homebrew Timing' "$app/Info.plist"
    plutil -insert UIFileSharingEnabled -bool YES "$app/Info.plist"
    plutil -insert LSSupportsOpeningDocumentsInPlace -bool YES "$app/Info.plist"
elif [[ "$save_probe" == 1 ]];then
    plutil -replace CFBundleIdentifier -string dev.homebrew.ppuaot.saveprobe "$app/Info.plist"
    plutil -replace CFBundleDisplayName -string 'Homebrew Save Probe' "$app/Info.plist"
elif [[ -n "$pad_av_source" ]];then
    plutil -replace CFBundleIdentifier -string dev.homebrew.ppuaot.padav "$app/Info.plist"
    plutil -replace CFBundleDisplayName -string 'Homebrew Pad A/V' "$app/Info.plist"
elif [[ -n "$alpha_source" ]];then
    plutil -replace CFBundleIdentifier -string dev.homebrew.ppuaot.alpha "$app/Info.plist"
    plutil -replace CFBundleDisplayName -string 'Homebrew Alpha' "$app/Info.plist"
    plutil -insert UIFileSharingEnabled -bool YES "$app/Info.plist"
elif [[ -n "$vmx_source" ]];then
    plutil -replace CFBundleIdentifier -string dev.homebrew.ppuaot.vmxframe "$app/Info.plist"
    plutil -replace CFBundleDisplayName -string 'Homebrew VMX Frame' "$app/Info.plist"
elif [[ -n "$texture_source" ]];then
    plutil -replace CFBundleIdentifier -string dev.homebrew.ppuaot.sputexture "$app/Info.plist"
elif [[ "$marker_demo" == 1 ]];then
    plutil -replace CFBundleIdentifier -string dev.homebrew.ppuaot.marker "$app/Info.plist"
elif [[ "$spu_demo" == 1 ]];then
    plutil -replace CFBundleIdentifier -string dev.homebrew.ppuaot.spu "$app/Info.plist"
fi
if [[ "$platform" == iphonesimulator ]]; then
    plutil -replace CFBundleSupportedPlatforms.0 -string iPhoneSimulator "$app/Info.plist"
    plutil -remove UIRequiredDeviceCapabilities "$app/Info.plist"
    plutil -lint "$app/Info.plist"
    # Ad-hoc signature is only for this local Simulator app, never the device IPA.
    codesign --force --sign - "$app"
    [[ ! -e "$out/HomebrewAOT.app" ]]
    mv "$app" "$out/HomebrewAOT.app"
    echo "iOS Simulator bundle: $out/HomebrewAOT.app"
    exit 0
fi
plutil -lint "$app/Info.plist"
# Apple Silicon linkers may insert an ad-hoc signature; artifact must be unsigned.
if codesign -d "$app/HomebrewAOT" >/dev/null 2>&1; then codesign --remove-signature "$app/HomebrewAOT"; fi
if codesign -d "$app/HomebrewAOT" >/dev/null 2>&1; then echo 'Unexpected signature' >&2; exit 1; fi
[[ "$(xcrun lipo -archs "$app/HomebrewAOT")" == arm64 ]]
(cd "$tmp" && /usr/bin/zip -qr HomebrewAOT-unsigned.ipa Payload)
if [[ -n "$scanout_source" ]];then
    python3 -B ios/verify_unsigned_ipa.py "$tmp/HomebrewAOT-unsigned.ipa" --scanout-elf "$elf"
elif [[ "$frame_timing" == 1 ]];then
    xcrun nm -gj "$app/HomebrewAOT" > "$tmp/timing.symbols"
    grep -Fx _hb_frame_timing_add "$tmp/timing.symbols"
    grep -Fx _hb_frame_timing_summary "$tmp/timing.symbols"
    python3 -B ios/verify_unsigned_ipa.py "$tmp/HomebrewAOT-unsigned.ipa" \
        --timing-identity "$app/frame-timing-identity.json"
else
    python3 -B ios/verify_unsigned_ipa.py "$tmp/HomebrewAOT-unsigned.ipa"
fi
mv "$tmp/HomebrewAOT-unsigned.ipa" "$out/HomebrewAOT-unsigned.ipa"
echo "Unsigned iOS device artifact: $out/HomebrewAOT-unsigned.ipa"
