# Native homebrew host (iOS 15+, arm64)

At build time, an original synthetic big-endian PPU ELF is translated to C
and compiled into the app's native Mach-O executable. At launch that guest
runs with a 10,000-instruction budget and the three-query homebrew LV2 callback. The app shows its return value (42
for the reference ELF) or a failure code. It has no runtime compiler, JIT,
console firmware, keys, game assets, runtime ELF picker or game compatibility
claim.

The test display is **host-driven**. A synthetic subchannel-0 RSX method
packet sets a packed A8R8G8B8 clear color and requests a full RGBA clear on a
fixed 256×144 surface. Its decoder accepts only increasing SET_COLOR_CLEAR_VALUE
(0x1d90) and CLEAR_SURFACE (0x1d94, mask 0xf0). An actual Metal render pass
performs the clear; a blit overlays the tile containing the diagnostic marker.
No other RSX draw, shader, synchronization, GPU memory, scissor, partial
channel masks or guest command submission is implemented. Register reference:
[PSL1GHT nv40](https://github.com/ps3dev/PSL1GHT/blob/master/ppu/include/rsx/nv40.h).

Touch the view or use an extended gamepad's left stick. Tapping or pressing
A plays a 100-ms PCM tone using AVAudioEngine. These are native host
diagnostics, not claims to implement guest CellPad or CellAudio imports.
The ambient audio session honors the device silent switch.

On macOS with Xcode and an iPhoneOS SDK selected:

    bash ios/test-host.sh
    bash ios/build-ipa.sh

To build with your own readable, supported homebrew ELF instead, use
`HB_ELF=/absolute/path/to/program.elf bash ios/build-ipa.sh`. The rest of the
app remains a diagnostic host and unsupported guest operations are errors.
The script stages in a fresh directory, checks the ARM64 slice and lack of
signature, verifies ZIP integrity, and outputs
`build/ios/HomebrewAOT-unsigned.ipa`. The GitHub Actions workflow runs on
push, pull request or manual dispatch. The IPA is **unsigned**; it is not
ready for installation on a stock device. A successful macOS CI build
verifies compilation and packaging, not execution on a physical iPhone.
