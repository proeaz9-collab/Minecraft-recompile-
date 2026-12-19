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
if [[ -z "${HB_ELF:-}" ]]; then python3 -B ios/make_bridge_demo.py "$elf" --mode menu; fi
python3 tools/ppu_aot.py "$elf" -o "$tmp/guest.c"
sdk="$(xcrun --sdk iphoneos --show-sdk-path)"
cc="$(xcrun --sdk iphoneos --find clang)"
args=(-target arm64-apple-ios15.0 -isysroot "$sdk" -O2 -I runtime -I runtime/cell -I ios)
"$cc" "${args[@]}" -std=c11 -c "$tmp/guest.c" -o "$tmp/guest.o"
"$cc" "${args[@]}" -std=c11 -c runtime/ppu.c -o "$tmp/ppu.o"
"$cc" "${args[@]}" -std=c11 -c ios/HostSurface.c -o "$tmp/surface.o"
"$cc" "${args[@]}" -std=c11 -c ios/RSXClear.c -o "$tmp/rsx.o"
"$cc" "${args[@]}" -std=c11 -c runtime/cell/lv2.c -o "$tmp/lv2.o"
"$cc" "${args[@]}" -std=c11 -c runtime/cell/ppu_lv2.c -o "$tmp/dispatch.o"
"$cc" "${args[@]}" -std=c11 -c ios/GuestBridge.c -o "$tmp/bridge.o"
"$cc" "${args[@]}" -std=c11 -c ios/HomebrewMenu.c -o "$tmp/menu.o"
"$cc" "${args[@]}" -fobjc-arc -fblocks -c ios/Main.m -o "$tmp/app.o"
"$cc" "${args[@]}" "$tmp/guest.o" "$tmp/ppu.o" "$tmp/lv2.o" "$tmp/dispatch.o" "$tmp/surface.o" "$tmp/rsx.o" "$tmp/bridge.o" "$tmp/menu.o" "$tmp/app.o" \
    -framework Foundation -framework UIKit -framework CoreGraphics -framework GameController \
    -framework QuartzCore -framework Metal -framework MetalKit -framework AVFoundation -o "$app/HomebrewAOT"
plutil -convert binary1 -o "$app/Info.plist" ios/Info.plist
plutil -lint "$app/Info.plist"
# Apple Silicon linkers may insert an ad-hoc signature; artifact must be unsigned.
if codesign -d "$app/HomebrewAOT" >/dev/null 2>&1; then codesign --remove-signature "$app/HomebrewAOT"; fi
if codesign -d "$app/HomebrewAOT" >/dev/null 2>&1; then echo 'Unexpected signature' >&2; exit 1; fi
[[ "$(xcrun lipo -archs "$app/HomebrewAOT")" == arm64 ]]
(cd "$tmp" && /usr/bin/zip -qr HomebrewAOT-unsigned.ipa Payload)
unzip -tq "$tmp/HomebrewAOT-unsigned.ipa"
mv "$tmp/HomebrewAOT-unsigned.ipa" "$out/HomebrewAOT-unsigned.ipa"
echo "Unsigned iOS device artifact: $out/HomebrewAOT-unsigned.ipa"
