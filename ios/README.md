# Native homebrew host (iOS 15+, arm64)

At build time, an original synthetic big-endian PPU ELF is translated to C
and compiled into the app's native Mach-O executable. At launch and on input
changes the host runs a bounded entry point with fresh memory. The app shows
its return value (42 for the reference ELF) or a failure code. It has no JIT,
console firmware, keys, game assets, runtime ELF picker or game compatibility
claim.

The default ELF genuinely receives input and controls the display and tone.
Move the pointer by touch or an extended controller's left stick to change the
guest's clear color. Tapping or pressing A asks the guest for a 100-ms PCM cue.
A Metal pass applies the guest's clear; a blit overlays the host pointer marker.
AVAudioEngine plays the cue using an ambient audio session, which honors the
device silent switch. The host draws the pointer, and the two-method RSX
bridge does not model surfaces, shaders, geometry or synchronization.

## Project-local homebrew ABI

These are private diagnostic calls, **not** PS3 system calls or CellPad/CellAudio
imports. Select a call number in `r11` and execute `sc`. Existing supported
LV2 queries are forwarded to their dispatcher.

| Number | Inputs and outputs |
|---|---|
| `0x4840` | Reads the snapshot into `r3`: X in bits 0–7, Y in bits 8–15 (both unsigned, 0–255), press edge in bit 24. |
| `0x4841` | `r3` = four-byte-aligned guest address, `r4` = byte count (up to 32). On success returns 0 in `r3`. The big-endian push buffer must set packed A8R8G8B8 and then clear full RGBA on the fixed 256×144 surface. |
| `0x4842` | Requests one test tone (coalesced within the call to the guest entry point); returns 0 in `r3`. |

The GPU decoder supports a strictly bounded subchannel-0 SET_COLOR_CLEAR_VALUE
(0x1d90) and CLEAR_SURFACE (0x1d94, mask 0xf0); see the
[PSL1GHT register reference](https://github.com/ps3dev/PSL1GHT/blob/master/ppu/include/rsx/nv40.h).
Unsupported packets, inaccessible pointers, unsupported services or instruction
budget exhaustion fail without applying any pending tone or display changes.
There is no persistent guest state across ticks yet.

## Build and test

On macOS with Xcode and an iPhoneOS SDK selected:

    bash ios/test-host.sh
    bash ios/build-ipa.sh

The portable test compiles and runs generated C from the original PPC64 ELF;
it exercises the guest reading input, changing the presented color data,
requesting sound on a press only, and rolling back on a guest fault. It does
not verify Apple APIs on a physical device.

To build with your own readable, supported homebrew ELF instead, use
`HB_ELF=/absolute/path/to/program.elf bash ios/build-ipa.sh`. The app
remains a diagnostic host and unsupported guest operations are errors.
The script stages in a fresh directory, checks the ARM64 slice and lack of
signature, verifies ZIP integrity, and outputs
`build/ios/HomebrewAOT-unsigned.ipa`. The GitHub Actions workflow runs on
push, pull request or manual dispatch. The IPA is **unsigned**; it is not
ready for installation on a stock device. A successful macOS CI build
verifies compilation and packaging, not execution on a physical iPhone.


## Homebrew menu acceptance

The default iOS fixture starts in a small diagnostic **HOMEBREW AOT** menu.
The translated guest receives a touch or controller sample and chooses a
row and whether to activate it through the bounded project-local menu ABI.
**RUN PROBE** reports return value 42. **AUDIO TEST** lets the guest request
a tone; the menu reports the request, not that audio was played on a device.
The top 16 pixels of the native view come from the Metal clear pass and the
remaining 128 pixels from the portable menu rasterizer. Custom readable ELF
files that do not use the menu call retain the simpler host visualization.

`bash ios/capture-menu.sh` runs the PPC fixture through AOT compilation and
the same portable rasterizer, checks idle/run/audio states, and writes actual
256×144 PNG captures. The Linux ARM64 job publishes those files and provenance
in the **HomebrewAOT-Linux-ARM64-menu** artifact. Repository previews:
[startup](../docs/homebrew-menu.png) and [probe passed](../docs/homebrew-run-probe.png).
These are captures of Linux-rendered pixels, not iPhone screenshots. They
are neither the original Minecraft menu nor evidence that Minecraft runs.

### iPhone Simulator test

On an Apple Silicon Mac with an installed iPhone Simulator runtime and
Python Pillow, run `bash ios/test-simulator.sh`. It builds a separate,
ad-hoc-signed Simulator bundle, boots a simulator, installs and launches
the real app, and checks screen captures before and after activating
**RUN PROBE**. A Simulator-only launch argument triggers the same
guest-execution path as a tap. The screenshot check matches the rendered
menu heading and the area containing **PROBE PASSED 42**. If the default
display path is unavailable, the script can retry with its explicitly
labeled UIKit software canvas. This is separate from the unsigned,
arm64 **iPhoneOS** device IPA and is not physical hardware verification.

### Cell Valley: real guest-produced Metal geometry

The original Cell Valley homebrew is different from the diagnostic menu.
Its PowerPC code reads the camera input, changes every vertex X coordinate
with a PPC loop, and submits colored triangles in a bounded project-local
stream, plus a separate RSX clear packet. The host validates the complete
stream transactionally and converts coordinates to clip space; the
precompiled Metal shader and a real Metal draw call produce the scene.
This includes no CPU scene-rendering fallback and is not an implementation
of arbitrary game RSX packets. The scene is original and not from Minecraft.

On a Mac with the Xcode Metal toolchain and Python Pillow, run
`bash ios/test-scene-simulator.sh` for genuine iPhone Simulator captures.
The test launches the guest at two different camera inputs and verifies
thousands of expected geometry and camera-sensitive pixels against a
separate CPU reference (used in tests only). The CI scene job publishes
its actual screenshots. To build a separate scene device archive, run
`HB_SCENE_DEMO=1 bash ios/build-ipa.sh build/scene-ios`; it is unsigned.

### Streaming original guest

The Cell Valley package allocates one guest page at launch. Its PowerPC loop
reads the latest input, builds triangles in that page, increments a counter in
the page, then uses the private homebrew call 0x4845 to present. The iOS host
resumes the *same* guest at its next instruction. Legacy return-per-input
guests still get fresh memory after normal return. Each presentation has a
10,000-instruction ceiling in the app: an over-budget or faulted frame stops
the machine and publishes no partial effects. This is cooperative scheduling,
not a complete PS3 process or thread scheduler.

For standalone CPU scheduling, initialize a `PpuSession` with `{0}`, open it,
and use `ppu_session_step` with a finite instruction budget. `PPU_BUDGET`
preserves the next PC; `PPU_YIELD` consumes the yielding syscall exactly once.
End with `ppu_session_close`. Never copy a live session or step it concurrently.
`bash ios/test-scene.sh` also runs two isolated sessions and checks camera
motion, heap counters, a latched budget fault and a deliberate reset.

The scene build emits its original `cell-valley.mesh` as an app bundle
resource. Startup mounts those immutable bytes at `/app_home/cell-valley.mesh`
before running the PPU. The streaming ELF uses ordinary file syscalls to bring
its geometry into the guest heap; there is no embedded backup mesh in this
ELF. The host never looks up an on-device path supplied by a guest.

### Immediate RSX method profile

The earlier immediate-mode guest fixture emits actual NV4097 BEGIN/END (triangles) at
0x1808, 4UB on attribute 3 at 0x194c and signed 2I on attribute 0 at 0x1900.
Increasing and non-incrementing method packet headers on subchannel 0 are
checked; unsupported registers, control flow, incomplete geometry and invalid
coordinates reject the batch without publication. The fixed Metal shader
interprets attribute 0 as integer pixel coordinates in a 256×144 canvas and
attribute 3 as RGBA. This is a deliberately narrow **payload** profile: guest
submission still uses private homebrew call 0x4846, not a PS3 MMIO FIFO or a
CellGcm import, and no guest shader is being translated. Up to 240 vertices
per triangle batch. Legacy diagnostic packets remain usable.

Public wire references: [PSL1GHT register constants](https://github.com/ps3dev/PSL1GHT/blob/master/ppu/include/rsx/nv40.h)
and [immediate attribute writers](https://github.com/ps3dev/PSL1GHT/blob/master/ppu/librsx/commands_impl.h).

The filesystem-only scene fixture binds three public sys_fs library imports from its
ordinary ELF table using `--bind-sysfs`; guest calls then reach the same
read-only asset backend. Earlier explicit-syscall fixtures are still tested.

The packaged Cell Valley scene uses the three-module binder: stock sys_fs import
slots for its mesh, sys_io slots for its camera, and cellGcmSys for graphics
setup/control. The normal
big-endian report is in guest memory; the Metal bridge does not apply a camera
shift of its own. The host supplies one virtual controller, three public GCM setup/control imports and
a cooperative present boundary. The packaged guest publishes clear and draw
methods by writing a guest-memory PUT register; the host writes GET back. Set `HB_BIND_HOMEBREW=1` for custom authored ELFs
that require this narrow combined profile.

The non-indexed queued scene profile uses an 84-byte clear + attribute bind + batch
command stream for 207 vertices. Positions (two F32s) and RGBA colors
(four U8s) are read from the same mapped guest IO aperture, not the pushbuffer
command arguments. The fixed Metal shader is unchanged. The simulator's proof
JSON includes array-frame and vertex-fetch counters. Physical iPhone behavior
and the retail title have not been verified.

The packaged indexed profile instead issues a 96-byte queue submission.
It transforms 137 unique asset vertices and the consumer expands 207 U16
indices from guest memory. The simulator proof separately checks actual index
reads, vertex fetches, queue drains and wraps. The native backend submits
expanded triangles to Metal. This only verifies the original guest and the
tested fixed shader.

The scene simulator also temporarily installs a separate original depth-probe
ELF on the same booted simulator. Color triangles overlap exactly in XY;
their depth planes cross. It records `depth-0.png`, `depth-1.png` and
`depth-frame-sequence.json` for this second app process. It does not label
those pictures as Cell Valley or as a commercial game.

The packaged scene now bootstraps a single main-memory aperture using
gcmInitBodyEx, gcmGetControlRegister and gcmAddressToOffset. Commands occupy
the first fragment (initial PUT/GET=4096); the guest explicitly recycles its
own stream. A public control getter also acts as a cooperative poll point.
Its simulator metadata must include public_gcm=true, an exact end-of-command
GET and a matching full frame (see the exact run). Older diagnostic guests
may use the private setup instead; automatic refill and a display driver are
not implemented.

The scene CI also boots the exact original scanout ELF produced by the
compiler job. Public display/config imports map a small separate guest-local
memory and flip between two explicitly registered pixel ranges. The bounded
HLE snapshots 16×9 actual BE A8R8G8B8 pixels per flip; Metal blits the scaled
pixels, not a host-generated fixture. The simulator harness holds the guest
between flip calls to capture each. `scanout-{2,5}.png` and
`scanout-sequence.json` belong to this third original guest. This fixture is
a separate Simulator phase; it is not the generated Cell Valley device IPA.

On Linux, produce and reconsume the same artifact used by the Simulator job:
```bash
out="$(mktemp -d)"
HB_SCANOUT_OUTPUT="$out/scanout.elf" bash examples/test_psl1ght.sh
bash examples/test_scanout_target.sh "$out/scanout.elf"
```
To run the translated probes on another Linux target, set
`HB_ABI_TEST_CC` to a cross-compiler wrapper (including target linker/sysroot
options when needed) and `HB_ABI_TEST_RUNNER` to its runner, e.g. `qemu-aarch64`
for a static ARM64 host binary. The compiler for the original PowerPC guest and
the native PSL1GHT post-link utility are unchanged. These two variables also
apply to the other `compiler-abi` scripts named in the workflow. The portable check compiles the C staged by the same preparation path as
the native app, compares the original ELF identity and checks all eight
flips. To stop after staging without compiling for Linux or Apple:

```bash
HB_SCANOUT_INPUT_ELF="$out/scanout.elf" HB_SCANOUT_PREPARE_ONLY=1 \
  bash ios/build-ipa.sh "$out"
```

The Simulator phase checks the manifest from the installed app against
the staged ELF and requires that identity in the same process's per-flip
evidence. Only Xcode can execute the actual Simulator/Metal phase; even that
is not a physical iPhone test.

The device build verifies the actual unsigned IPA before saving it. On Linux
or macOS, the same offline check can inspect an existing HomebrewAOT package:

```bash
python3 -B ios/verify_unsigned_ipa.py build/ios/HomebrewAOT-unsigned.ipa
# If built with HB_SCANOUT_INPUT_ELF, also supply the original scanout ELF:
python3 -B ios/verify_unsigned_ipa.py build/scanout-ios/HomebrewAOT-unsigned.ipa \
  --scanout-elf "$out/scanout.elf"
```

This checks ZIP integrity, the iPhoneOS ARM64 Mach-O, unsigned status, minimum
iOS agreement and (for scanout) the exact source ELF's identity without
packaging the ELF. It does not sign, install or run the app.

**Local NV4097 target-0 experiment.** A separate narrow decoder can clear
and rasterize opaque, flat-color, pretransformed guest array triangles into
a 16×9 pitched local surface. All fragments are planned before a byte is
committed. A later public GCM flip reads those bytes. This Linux-tested
path is software writeback, distinct from drawing the older scene directly
with Metal. Follow the exact commit's evidence; images from previously
hosted runs do not establish that this new path ran in Simulator.

The local TEX0 profile adds a single nearest-sampled, linear texture with
F32x2 UV. The CPU raster uses the guest's current texture bytes and writes
guest VRAM before public flip; there is no RSX shader execution. The
original PSL1GHT-linked probe presents six frames and changes only one
source texel between its last two flips. Earlier hosted screenshots do not
establish this new path ran on iOS.

Textured local draws can optionally set the full NV4097 alpha-test state
before the draw: enable (0x304), comparison (0x308), and unsigned 8-bit
reference (0x30c). Compare the sampled texel's alpha before writing a pixel.
A rejected sample leaves the target unchanged; accepted samples copy their
original ARGB bytes. Commands without explicit alpha state retain the older
opaque-texture contract. This is a cutout, not alpha blending, shader
execution or persistent hardware state across draws. The original
`examples/psl1ght_alpha_guest.c` draws all eight comparisons and disabled
state through the public GCM scanout. The host probe checks all nine
16×9 frames and rejects an out-of-range reference before scanout.
See [PSL1GHT's alpha command writers](https://github.com/ps3dev/PSL1GHT/blob/master/ppu/librsx/commands_impl.h).

### Numeric scanout: resource-to-frame integration

`bash examples/test_psl1ght_numeric_scanout.sh` builds a separate original
PPC64 ELF with the upstream PSL1GHT startup, `sys_fs` and `cellGcmSys`
imports. It reads a mounted 32-byte synthetic resource and uses signed and
unsigned division, single- and double-precision fusion and `dcbz` in ordinary
PPE staging RAM. The resulting pixels are copied to two local GCM buffers
and flipped with different display pitches. Change only one resource field
at a time to see separately checked integer, binary32 and binary64 effects.

The portable bridge verifies both frames and zero flips for missing, short
or invalid assets. A separate Linux-only QEMU PowerPC executable exercises the
same numeric guest routine with normal CPU instructions; its output is the
reference bytes, not a substitute for the public GCM path. To run the bridge on
Linux ARM64 from x86-64, use the `HB_ABI_TEST_CC` / `HB_ABI_TEST_RUNNER`
overrides. Set `HB_NUMERIC_SCANOUT_OUTPUT` to an existing absolute directory
to retain the original ELF and raw big-endian ARGB frames. No Apple build,
Simulator screenshot, physical device or commercial game is tested here.

### Original CellPad connection and button sequence

The host accepts a separate normal-mode controller snapshot for public
`sys_io`; the existing virtual touch pad is still the default. On iOS,
once an extended GameController is seen, ordinary guests receive its
physical button levels and both sticks. Removing it reports a disconnected
port rather than leaving a held button behind. Touch can select the
virtual port again when no physical controller is present. The existing
marker demonstration retains its pointer-based control profile.

Run `bash examples/test_psl1ght_pad_lifecycle.sh` on Linux with clang and
the PowerPC cross tools. One original PPC64 guest reads the full public
PadInfo2 and PadData records, sees connect/press/hold/release, and gets a
fresh neutral report after unplug-while-held and reconnect. The portable
probe injects nine snapshots and verifies each guest-produced result;
its unrelated legacy pointer remains held throughout. This does not
exercise GameController, Bluetooth pairing or a physical iPhone.

### One original input, sound and picture fixture

`bash examples/test_psl1ght_pad_av.sh` builds one original PPC64
soundboard with the genuine `sys_io`, `cellAudio` and `cellGcmSys`
records. It writes its own 16×9 local framebuffer and uses a public
GCM flip to publish each frame along with any generated stereo block.
Cross on the left plays the high cue; Cross on the right plays a lower
cue with different channel gains. Holding never retriggers. Unplugging
clears the marker and stops new cues; a controller that reconnects
already held must be released before it can trigger again. Cross and
Square together close the guest cleanly.

The portable test injects ten input snapshots. An independent Python
oracle compares all 1,440 pixels and three 256-frame stereo blocks,
including the absent-audio frames. With `HB_PAD_AV_OUTPUT` pointing to
an existing absolute directory, the script retains the original
`pad_av.elf` and raw combined capture. Both local architectures can
run the same ELF with identical output.

On a Mac, that ELF is input to the ordinary iOS builder with
`HB_ELF=/absolute/path/pad_av.elf HB_ENTRY_FORMAT=opd32 HB_BIND_HOMEBREW=1`.
The portable run is not proof of native audio, GameController input
or a physical iPhone run.

### Reproduce both new iPhone Simulator probes

After `compiler-abi` succeeds, the workflow builds the exact original
mailbox and pad A/V fixtures in Debian trixie using pinned clang
19.1.7 and PowerPC binutils 2.44. The Linux staging step executes the
same prepared C used for the eventual iOS binaries. For a local Linux
reproduction, run:

```bash
PPC_CLANG=clang-19 bash ios/prepare-native-probe-inputs.sh build/native-probe-inputs
```

Transfer its two original fixture folders to an Apple-silicon Mac with
Xcode, an iPhone Simulator and Python with Pillow. Run:

```bash
HB_SPU_TEXTURE_CASE=mailbox HB_SPU_TEXTURE_INPUT_DIR=/absolute/path/mailbox \
  bash ios/test-spu-texture-simulator.sh build/mailbox-simulator
HB_PAD_AV_INPUT_DIR=/absolute/path/pad-av \
  bash ios/test-pad-av-simulator.sh build/pad-av-simulator
```

The workflow produces two independent evidence artifacts:
`HomebrewAOT-iOS-Simulator-SPU-Mailbox-DMA` for the three mailbox
screenshots and guest exit, and `HomebrewAOT-iOS-Simulator-Pad-Audio-Video`
for ten actual Metal screenshots, the installed fixture identity,
byte-exact PCM from the native app, and the guest exit. The latter
records whether AVAudioEngine accepted scheduling without claiming
audibility, and uses injected input, not a physical controller.

### Original CellAudio stereo submission

`--bind-homebrew` accepts seven [public PSL1GHT libaudio imports](https://github.com/ps3dev/PSL1GHT/blob/bc995bd131c0979335786cde7d0d91036bf44b61/ppu/sprx/libaudio/exports.h):
init/quit, open/start/stop/close, and `audioAddData`. The AOT stubs
call an internal bridge; these are not LV2 syscall numbers. One stereo
port accepts 256 interleaved, big-endian binary32 frames per contribution.
PPC `f1` supplies the gain. The host mixes up to four contributions into
one block per successful tick, then clips and deinterleaves to two
48 kHz AVAudioEngine float channels. Invalid samples or mappings are
atomic, and a late PPU fault cannot publish the block. The legacy mono
tone is still a separate player.

On Linux run `bash examples/test_psl1ght_audio.sh` with clang and the
PowerPC cross tools. `HB_AUDIO_TEST_OUTPUT` can name an absolute scratch
path for the 2048-byte little-endian interleaved f32 capture of the
verified output. The portable checks do not establish audio playback,
latency or timing on Apple. There is no shared ring, notify queue,
surround or continuous mixer; the app plays bounded short blocks.

### Public mailbox rollback and commit in the SPU texture app

This profile reuses the real iOS SPU texture host and its three-frame
verification path. Both original SPU workers receive their main-IO row
address and release command through the public mailbox. The first
attempt gives the second worker a wrong release word, which it reads
after staging its first list segment. Frame two must match the
baseline byte for byte. A correct release on the next attempt commits
the two rows, and frame three changes exactly 32 pixels. The PPU checks
the underlying texture bytes and exit status before flipping.

On Linux, build the pinned original inputs with clang 19.1.7 and the
PowerPC GNU binutils 2.44, then test the production staging
path and the exact BGRA output:

```bash
bash examples/build_psl1ght_spu_mailbox_texture.sh build/spu-mailbox-inputs
export HB_SPU_TEXTURE_INPUT_DIR="$PWD/build/spu-mailbox-inputs"
export HB_SPU_TEXTURE_CASE=mailbox
bash ios/test-spu-texture-preparation.sh build/spu-mailbox-portable
```

Copy those three original inputs to an Apple-silicon Mac and point
`HB_SPU_TEXTURE_INPUT_DIR` to that directory. With Xcode, an iPhone
Simulator and Pillow, run:

```bash
HB_SPU_TEXTURE_CASE=mailbox bash ios/test-spu-texture-simulator.sh build/spu-mailbox-simulator
```

The script verifies the installed fixture identity, exact profile on
every progress record, three screenshots and the final guest exit.
Portable BGRA or artificial verification canvases do not establish
Apple rendering; only a successful Simulator run can report that.
The ordinary indexed-texture profile remains the default.

### VMX strip filter to an iOS frame

This original PSL1GHT ELF reads exactly 64 original RGBA bytes through
`sys_fs`, runs the same VMX kernel as the standalone strip diagnostic,
and flips one 16×9 ARGB buffer through public GCM. The app mounts the
immutable bundled bytes and holds that first completed flip. The package
contains only native code and the selected resource, not the PPC ELF.

Build the inputs once with the Linux PowerPC toolchain:

```bash
bash examples/build_psl1ght_vmx_frame.sh build/vmx-frame-inputs
HB_VMX_FRAME_INPUT_DIR="$PWD/build/vmx-frame-inputs/day" \
  bash ios/test-vmx-frame-preparation.sh build/vmx-portable-day
HB_VMX_FRAME_INPUT_DIR="$PWD/build/vmx-frame-inputs/night" \
  bash ios/test-vmx-frame-preparation.sh build/vmx-portable-night
```

Portable verification uses the exact C and bytes staged by the iOS build,
executes the public flip and compares every pixel with a scalar oracle.
The same ELF with a changed resource must produce a different frame.
Missing and short assets must exit without a flip. Neither run builds or
runs an Apple binary.

On Apple-silicon macOS with Xcode, an iPhone Simulator runtime and Pillow,
copy one original input directory from Linux and run:

```bash
HB_VMX_FRAME_INPUT_DIR=/absolute/path/to/day \
  bash ios/test-vmx-frame-simulator.sh build/vmx-sim-day
```

Use a fresh output directory and repeat with the `night` resource to check
that the actual Simulator screenshot changes. The script checks the
installed manifest/resource and samples every expected texel in the
freshly launched app. An actual run is still required; the portable output
is not a Simulator screenshot or a physical iPhone test.

The `ios-vmx-frame` Actions job is separate from the older menu and
scene checks. After the Linux `compiler-abi` job checks the two portable
frames, it passes those exact original ELF/resource directories to an
Apple-silicon runner. The Simulator job validates the installed resource
and rendered screenshot independently for `day` and `night`, and saves
the two PNGs, manifests and pixel-check results. It does not build a
VMX device IPA or run on a physical iPhone.

### Alpha cutouts: portable check, iPhone Simulator, and physical iPhone

Build the original fixture with `examples/test_psl1ght.sh` and
`HB_ALPHA_TEST_OUTPUT` pointing to an existing absolute directory. Set
`HB_ALPHA_INPUT_ELF` to the resulting `alpha.elf`, not `bad_alpha.elf`.
The dedicated profile verifies the original bytes and translates the PPU
to C ahead of time; the iOS app contains native code and a manifest,
not the PPC ELF or a JIT. To show cutouts consistently, presentation makes
a separate opaque RGB preview. The raw ARGB export still keeps each
guest alpha byte and is checked independently of screenshots.

**Linux/QEMU only**, with Python 3 and Pillow:

    HB_ALPHA_INPUT_ELF=/absolute/path/alpha.elf \
      bash ios/test-alpha-preparation.sh build/alpha-portable

This prepares the same translated C as the native build and checks all
nine raw ARGB and BGRA preview frames on the host. For a cross check,
pass an ARM64 Linux compiler as `CC` and `qemu-aarch64` as
`HB_ALPHA_TEST_RUNNER`. It produces no Apple binary and synthetic canvas
checks are not device screenshots.

**iPhone Simulator**, on Apple-silicon macOS with Xcode and an installed
iPhone runtime:

    HB_ALPHA_INPUT_ELF=/absolute/path/alpha.elf \
      bash ios/test-alpha-simulator.sh build/alpha-simulator

This builds and installs the signed-for-Simulator ARM64 app, advances
one frame at a time and verifies the app's nine raw ARGB frames, nine
Simulator screenshots and exit 42 from the same process. It expects
Metal by default; `HB_ALPHA_RENDERER=UIKit` explicitly selects the
alternative. Use a fresh output directory. Simulator evidence does not
count as a physical phone test.

**Physical iPhone**, on macOS with Xcode:

    HB_ALPHA_INPUT_ELF=/absolute/path/alpha.elf HB_TARGET=device \
      bash ios/build-ipa.sh build/alpha-device

This creates an **unsigned** device IPA. Apply authorized development
signing and provisioning for `dev.homebrew.ppuaot.alpha` before
installing on an eligible iPhone; use Apple's supported
[Developer Mode setup](https://developer.apple.com/documentation/xcode/enabling-developer-mode-on-a-device).
Once the app is installed, capture frame 1, tap the framebuffer once
between screenshots, and capture frames 2 through 9. Tap once more and
confirm the exit-42 screen. Copy the one `AlphaEvidence-<run-id>` folder
through [Finder File Sharing](https://support.apple.com/en-gb/119585).
Save the nine physical screenshots separately as `alpha-step-1.png`
through `alpha-step-9.png` from the corresponding same app run. Verify:

    python3 ios/verify_alpha_evidence.py device /path/to/AlphaEvidence-run /path/to/screenshots

This checks the app-reported device mode, source manifest, one run ID and
PID, all raw pixels, the nine supplied screens and the exit proof. It
does not attest hardware provenance for externally supplied files.
Xcode, Simulator and device execution are **not** established by the
Linux/QEMU check.

### Original controller marker on Simulator

Run examples/test_psl1ght.sh on Linux with HB_MARKER_OUTPUT set to an
absolute path to marker.elf, then transfer only that original readable
ELF and the repository checkout to a Mac with Xcode, Simulator and Pillow.

    HB_MARKER_ELF=/absolute/path/to/marker.elf bash ios/test-marker-simulator.sh

The dedicated bundle is separate from the menu and Cell Valley. Its
six fixed samples are not a physical touch or controller test. Screenshots,
bundle manifest and guest proof go under build/marker-simulator. Set
HB_MARKER_RENDERER=UIKit to require the software canvas instead of Metal.
Use a fresh output directory as the first argument when repeating a run.

Linux preparation, without producing an Apple binary:

    HB_ELF=/absolute/path/to/marker.elf HB_MARKER_DEMO=1 HB_MARKER_PREPARE_ONLY=1 \
      bash ios/build-ipa.sh build/marker-prep

The marker-prepared subdirectory contains source and data, not an IPA.
Synthetic screen/layout checks do not substitute for a Simulator run.

### Original PPU-to-SPU diagnostic

The project-local diagnostic is disabled in all default app builds. It
uses only built-in original fixtures and refuses an external HB_ELF.

Linux source preparation:

    HB_SPU_DEMO=1 HB_SPU_PREPARE_ONLY=1 bash ios/build-ipa.sh build/spu-prep

The spu-prepared output is two original ELFs and generated C, not an
Apple executable. Run examples/test_spu_job.sh for the complete portable
integration and failure tests.

On macOS with Xcode, build the dedicated Simulator app:

    HB_SPU_DEMO=1 HB_TARGET=simulator bash ios/build-ipa.sh build/spu-simulator

The diagnostic guest should report 42 and its color clear after the
SPU sends transformed data back. This path is not a public SPU API.

### Indexed SPU list-stall textures: three frames ready for the iOS profile

This is an original two-ELF fixture plus an indexed texture pack, not the
older private SPU job demo. The PPU guest reads the two palette offsets
from the mounted pack, checks their complete non-overlapping ranges, and
uses public sysFsLseek and sysFsRead to load each palette. The first flip
shows palette 1; the second shows its SPU DMA update. The third loads
palette 2, applies the same SPU update and flips again.
The worker starts a PUT list with its second color update skipped.
At the stall it checks that the tag is still incomplete, enables the
second update and acknowledges the tag. Both columns change only after the
bounded LV2 DMA group commits. A Linux-only control skips the DMA descriptor
edit: its second frame changes 16 pixels instead of 32, but switching to
palette 2 still changes 32 pixels. Swapping just the pack's offsets reverses
the palette order; truncated, overlapping or invalid packs never flip.
Start with the verified original PPC64 `spu_texture.elf`, SPU
`texture_worker.elf` and `texture.hbpack` from `examples/test_psl1ght.sh` with
`HB_SPU_TEXTURE_OUTPUT` set to an existing output directory. The dedicated
profile pins their SHA-256 and exact lengths to the native/ARM64 Linux
baseline. A build made with a different toolchain may produce different
bytes; the profile intentionally refuses those rather than assuming that
they match. Use the current three files together. Older ELFs, altered packs
and the no-retarget control are not valid profile inputs.

On Linux or macOS, with a C compiler, Python 3 and Pillow:

    HB_SPU_TEXTURE_INPUT_DIR=/absolute/path/to/fixture \
      bash ios/test-spu-texture-preparation.sh build/spu-texture-local

This runs the actual preparation entry point, its generated C, the shipped
mounted pack/worker, and the exact scanout-to-BGRA function. The PPM/BGRA
contain original guest output. The files called `artificial-canvas-*.png` are
only test inputs for the screenshot validator, not Apple screenshots.

On Apple-silicon macOS with Xcode, an installed iPhone Simulator and
Python 3 with Pillow:

    HB_SPU_TEXTURE_INPUT_DIR=/absolute/path/to/fixture \
      bash ios/test-spu-texture-simulator.sh build/spu-texture-simulator

Optional `HB_SIMULATOR_UDID` selects an existing iPhone simulator;
`HB_SPU_TEXTURE_RENDERER=UIKit` explicitly tests the separate software
presentation path. Metal is the default and it must not silently pass as
UIKit. The test waits on three frames from one app process (initial palette,
DMA update, second indexed palette plus DMA) and checks 576 screenshot positions per frame. It verifies
the third flip before allowing the fourth step, which must exit with 42.
No prepared frame bitmaps are installed in the app. Its PPU is translated
ahead of time, and the packaged original worker executes in the bounded
SPU runtime. The Metal path presents software GCM scanout; it does not
claim native RSX hardware behavior.

For a device build, use `HB_TARGET=device` and the same
`HB_SPU_TEXTURE_INPUT_DIR` with `bash ios/build-ipa.sh <output>`. The result
is deliberately unsigned and needs valid Apple signing/provisioning to
install on an authorized device. Frame 1 appears on launch; two framebuffer
taps advance to frames 2 and 3; one more tap checks guest completion.
The Apple build, Metal presentation and physical-device signing/install
have **not** been verified by the Linux check.

A retail Minecraft frame would first need authorized, readable game code
(source or a directly usable unprotected executable) and any authorized
data it actually requires. No protected archive was inspected, so its
contents and the title's exact dependencies are not known. Current PPU
imports/instructions, serial SPU groups/DMA and the small GCM/RSX subset are
not a complete game runtime. Only a lawful input trace could identify the
missing title-specific operations. A real Apple target is independently
required to validate iOS presentation.

### Original homebrew save/relaunch probe

The opt-in save build hosts one virtual guest file:
`/dev_hdd0/home/00000001/savedata/HOMEBREWAOT/state.bin` (64 KiB max).
The host selects its own `Application Support/HomebrewAOT-SaveProbe`
directory inside the app container. Guest paths never become host paths;
`/app_home` assets remain read-only, and the default unsigned IPA does
not enable storage. This is **not** the system PS3 savedata utility,
a general writable drive or proof of Minecraft world saving.

With the pinned public PSL1GHT/PPC compiler tools and a C compiler:

    mkdir -p build/save-fixture
    HB_SAVE_OUTPUT="$PWD/build/save-fixture" bash examples/test_psl1ght_save.sh
    HB_ELF="$PWD/build/save-fixture/save.elf" HB_SAVE_PROBE=1 HB_SAVE_PREPARE_ONLY=1 \
      bash ios/build-ipa.sh build/save-prep

The first command compiles original PowerPC and runs a test of separate
processes using the iOS build's C save backend. It checks a missing slot,
sparse bytes after seek, a subsequent process restoring counts 1 and 2,
oversized/inaccessible writes, a guest fault after an open writer yielded,
and refusal to write past a wrong backing file. The resulting ELF and
fixture data are not a saved world, and the latter is not bundled.
The second command only prepares the translated app input.

On macOS with Xcode, omit `HB_SAVE_PREPARE_ONLY` to build. Set
`HB_TARGET=simulator` for the separate Simulator app, or `HB_TARGET=device`
for an **unsigned** iPhoneOS IPA. For a physical test, install the app
after authorized Apple signing and provisioning. Start with a fresh save
container: the app should show guest result **0**. Tap the framebuffer
once, check **1**, terminate the app without deleting it, then start a
new process and confirm **1** before tapping again. Repeat for **2**.
Do not count a resume from background or a Simulator run as a device run.

One open save descriptor is supported. Closing the writer makes the
staged bytes eligible for replacement on a successful frame or normal
return; a fault before that boundary preserves the previous file. The
backend syncs the temporary file before an atomic same-directory rename
and attempts to sync the directory. This proves ordinary restart behavior,
not durability after power loss. Unsupported flags and paths do not
grant any access to host files.

The separate CI job `ios-save-relaunch` uses the original Linux-proven ELF
from the fixture producer. On an Apple-silicon Mac with Xcode, the same
command is:

    HB_SAVE_ELF=/absolute/path/save.elf bash ios/test-save-relaunch-simulator.sh

It makes its own empty iPhone Simulator, installs once, and terminates the
app between five separately checked PIDs. The same container must read
0, write 1, read 1, write 2, and read 2. Each process reports its exact
original ELF identity. A separate checker verifies the save bytes and
initial/restored counts; no harness step creates or replaces the save.
The job publishes proof JSON, not a Minecraft world or a physical-device
claim. Existing scene screenshot thresholds and reference remain unchanged.
