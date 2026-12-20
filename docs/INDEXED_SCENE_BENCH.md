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
