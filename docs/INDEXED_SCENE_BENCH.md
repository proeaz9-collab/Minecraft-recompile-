# Measure the original indexed Cell Valley scene

This benchmark times the CPU path from an original generated PowerPC ELF
through AOT execution, guest imports, RSX queue drain and indexed geometry
decode. It runs 256 untimed warm-up frames, the requested number of timed
frames, and another 128 untimed frames for a deterministic geometry digest.
It alternates left/right canonical pad values and checks all 207 indexed
vertices per frame. Neither the timer nor this workload includes UIKit,
Metal, presentation, audio, signing, or a commercial game.

## Linux x86-64 or Linux ARM64

Build in separate baseline and candidate checkouts. The harness is
source-compatible with the baseline; copy the two bench files there without
copying runtime changes. The compile uses the host's `-O2` release setting.

```sh
bash examples/bench_indexed_scene.sh /tmp/hb-candidate 35000
# For a local clang/gcc wrapper targeting Linux ARM64, with user-mode QEMU:
CC=/absolute/path/to/arm64-cc HB_BENCH_RUNNER=/absolute/path/to/qemu-aarch64 \
  bash examples/bench_indexed_scene.sh /tmp/hb-candidate-arm64 6000
```

Run the produced executables repeatedly on the same host/core, alternating the
baseline and candidate order. Use the same frame count and report the median
paired percentage change; keep QEMU results separate from native results.
Run baseline and candidate serially. Prefer a quiet CPU and do not mix
profiling builds with timed results. For function/call counts, build separately
with `HB_BENCH_GPROF=1` and inspect `gmon.out` with `gprof` on Linux x86-64.

For byte-level output equivalence, set `HB_BENCH_DUMP` to a distinct absolute
path per build and invoke each binary with the same frame count. Compare the
files using `cmp`. The dump records every clear and all float bits, colors and
depth state from the verified 128 guest frames in canonical byte order. The
output does not include device pixels or identify the Apple renderer.

## Physical iPhone follow-up

Neither Linux result measures iPhone 14 frame time. Compare the same
original `HB_SCENE_DEMO=1` source fixtures on the same physical device and
iOS build, with normal project signing, using Instruments (Time Profiler and
a separate Metal frame trace) on a Mac with Xcode and access to the test
device. Record the exact build commits, thermal conditions, and output.
Inspect `ppu_read` under both guest execution and `hb_rsx_arrays` separately
from renderer time; do not infer GPU FPS from the CPU microbenchmark. The
portable benchmark and its identical frame data are not a device test.

## Opt-in iPhone timing report

The ordinary app is unchanged. Build the separate **Homebrew Timing** app
from this source on a Mac with Xcode and the Metal toolchain:

```sh
HB_SCENE_DEMO=1 HB_FRAME_TIMING=1 HB_TARGET=device \
  bash ios/build-ipa.sh build/iphone-timing
```

This produces an unsigned device IPA; alternatively download
`HomebrewTiming-unsigned.ipa` from the separate
`HomebrewTiming-iOS-arm64-unsigned` Actions artifact. Neither can be
installed until it is signed and provisioned through an authorized method.
Keep a record of the exact checkout
and iOS version. On an iPhone 14, leave this app active and untouched until
it says **Timing saved**. Copy the new `FrameTiming-*.json` via Files →
Browse → On My iPhone → Homebrew Timing, or via
[Finder File Sharing](https://support.apple.com/en-gb/119585).
Only the timing profile enables both
[Files app access keys](https://developer.apple.com/documentation/fileprovider)
for its Documents directory.
For a repeatable comparison, use the same phone and iOS version, matching
fixture digests, orientation and thermal conditions, and repeat each build.
The JSON fingerprints the original ELF, mesh and scalar runtime source.
Do not compare a Simulator measurement with a device one.

The diagnostic build alternates two fixed camera positions and requests the
usual 30 callbacks per second. After 60 warm-up callbacks it records 128
callback intervals, plus elapsed wall time around the guest bridge and from
draw entry to Metal submission, for frames actually submitted. It includes
p50/p95/max, the requested callback rate and any missing submissions. A
background transition discards an incomplete capture. Collecting uses
bounded arrays; report sorting and file writing happen once after sampling.
Callback intervals are **not** actual presentation FPS; the report does not
time GPU execution, physical controller input or Minecraft. A recording
with zero submitted frames is not a renderer benchmark.

Linux can verify the collector math with `bash ios/test-frame-timing.sh`.
Add `HB_FRAME_TIMING_PREPARE_ONLY=1` to the build command to check the
unchanged original guest, generated C and manifest without an Apple binary.

The separate `ios-frame-timing` Actions job and
`bash ios/test-frame-timing-simulator.sh` check the default indexed build
with the timing switches unset (no collector symbols, extra manifest or
file sharing), then build and launch the opt-in app in a disposable
iPhone Simulator. The smoke check ties the JSON to the actual app PID and
fixture identity, checks the count and ordering of measurements, and
does not enforce a performance threshold. After passing that smoke check,
the job builds the unsigned iPhoneOS ARM64 timing IPA and checks its
separate bundle ID, both Files access keys, absence of a signature, and original scene identity
against the Simulator app. The artifact carries the audit and checkout
provenance; the ordinary IPA job and artifact stay separate. Neither
the Simulator test nor a package audit establishes any timing on
physical hardware.
