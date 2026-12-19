# Homebrew PS3 PPU static recompiler

An **experimental homebrew tool**, not a playable port of Minecraft. Its long-term compatibility target is Minecraft: PlayStation 3 Edition. No retail code, data, disc images, platform keys, or system software are included or required for development. This tool accepts plain ELF only and never decrypts or removes protection.

## Run the first translated program

Requires Python 3.9+ and a C11 compiler. Run from the repository root:

```sh
mkdir -p build
python3 examples/make_demo.py build/sum.elf
python3 tools/ppu_aot.py build/sum.elf -o build/guest.c
cc -std=c11 -O2 -Iruntime runtime/ppu.c build/guest.c examples/run.c -o build/homebrew
./build/homebrew
python3 -B -m unittest discover -s tests -v
```

Expected output: `status=0 r3=42`. The guest runs a real integer loop, writes and reads big-endian memory and returns via LR. Substitute your own **readable, static ELF64 big-endian PPC64 executable** for `build/sum.elf` at build time. Unsupported instructions fail translation with a PC and instruction number; there is no JIT or silent fallback. See [the tracker](TRACKER.md) before expecting an arbitrary homebrew application to run.

## How it works

The translator discovers direct control flow from the entry, decodes the guest instructions at build time and emits C operations for each reachable PC. A C compiler turns that translation into native code for the chosen host (Apple clang for iOS arm64). A PC switch dispatches between **already translated** operations, not guest opcodes. Changing the ELF requires a rebuild. Programs using indirect branch destinations can declare known additional executable addresses at build time (e.g. `--code-entry 0x10034`), or get an explicit PC fault when jumping to code not already translated. The host can set a finite execution budget and attach an explicit syscall callback with `ppu_guest_run`. The convenience entry `ppu_demo_run` uses no guest services.

Freestanding direct entries, three-word ELFv1 entry descriptors and static ELFv2 global entry points are accepted. The loader maps sparse PT_LOAD ranges, checks permissions, zero-fills BSS, initializes a one-MiB stack, and refuses dynamic/TLS inputs, overlapping ranges and writable executable segments. Limits: 8 MiB source file, 64 MiB mapped PT_LOAD data, 63 loadable segments, 131072 reachable instructions. A minimal host model, not a complete PS3 process ABI.

## iOS app, SPU and system library tests

- [iOS build and controls](ios/README.md): On macOS with Xcode, run `bash ios/build-ipa.sh`. Set `HB_ELF=/path/to/program.elf` to compile a different supported homebrew. The unsigned device IPA needs normal signing to install. The workflow builds the same app on macOS; see the repository Actions tab for actual run status.
- [Cell runtime](runtime/cell/README.md): `sh runtime/cell/test.sh` exercises the SPU interpreter, three LV2 process/time queries, bounded LV2 user-memory calls and a CellPad report encoder. The iOS PPU host binds these queries and the allocate/free/user-memory-size syscalls (348, 349, 352). The original Cell Valley guest constructs its draw packet in an allocated guest page before submitting it to Metal. SPU can move blocks through a permission-checked PPU memory adapter, and the separate portable CLI can run supported readable SPU ELF32-BE files. The diagnostic guest can read input and request a bounded RSX clear or tone through a private ABI; stock PS3 audio and controller APIs and a general RSX FIFO are still unimplemented.
- `bash ios/test-host.sh` exercises the portable clear-command decoder, framebuffer, input and audio generation. Metal, touch, controller and speakers require Apple hardware for end-to-end tests.

### Build provenance

GitHub Actions runs a compiler and tests, not an AI model. The job summary,
the artifact's `build-info.json` sidecar, and the same JSON inside the unsigned
app record the exact checked-out commit, ref, branch and workflow run, plus
the requested model and effort when declared. A manual dispatch can label
that checkout via optional inputs. Otherwise read only terminal
`AI-Requested-Model` and `AI-Requested-Effort` trailers on HEAD (including
the actual merge commit for pull-request builds), never its ancestors.
Missing attribution is unknown. These labels are declarations, not proof
of model runtime identity or attribution for every change in the repository.
The contributor can add a first-person note via an `AI-Builder-Note` trailer.
It appears in the Job Summary under **Builder’s note (from the exact commit)**
and in the artifact JSON. Notes are not copied to successors or other authors’
commits.

### ARM64 verification

The Actions workflow schedules portable tests on an ARM64 Linux runner before
or alongside any iOS build. For a local Linux x86-64 cross-check with Zig and
QEMU user-mode installed:
```sh
CC='zig cc -target aarch64-linux-musl -static' PPU_TEST_RUNNER=qemu-aarch64   python3 -B -m unittest discover -s tests -p test_ppu.py
```
This checks the generated AArch64 machine code under CPU emulation. It does
not test the iPhone SDK build, Metal rendering, signing, or a physical device.
The recompiler and the app still do not use JIT.

### Compiler-generated PowerPC ELF integration test

With Clang and GNU PowerPC64 binutils installed, run
`bash examples/test_compiled_guest.sh`. It compiles the original
[freestanding C example](examples/compiled_guest.c) into both readable
big-endian ELFv1 and ELFv2, translates them, and verifies native results.
The example makes a real indirect C function call as well as a loop through
an array. The `--code-symbol hb_reduce` option resolves the static function
symbol (including an ELFv1 descriptor) at build time. Without the declaration,
the call faults rather than interpreting or generating code at runtime.
Stripped inputs can use `--code-entry` instead when the entry is known.


### Visible homebrew menu

[Startup framebuffer](docs/homebrew-menu.png) · [Run Probe result](docs/homebrew-run-probe.png)
are real captures of the translated guest driving the portable framebuffer on
Linux. Reproduce them with `bash ios/capture-menu.sh`. The default iOS app uses
the same menu and guest. These images are not captures from iPhone or Minecraft.

### Scalar floating-point acceptance

The homebrew profile supports scalar binary64 add, subtract, multiply and
divide; comparisons (`fcmpu`); bit-preserving copies and signs; binary32
and binary64 memory transfers and single-precision rounding; signed
integer-word truncation and signed 64-bit integer-to-double conversion.
It assumes the host’s normal IEEE rounding and does not model guest FPSCR
updates, traps, other rounding modes, floating record forms, vector floating-point,
or NaN payload propagation. Do not compile the host with fast-math.

With Clang, GNU PowerPC64 binutils and QEMU user-mode, run
`bash examples/test_fpu_guest.sh`. The ordinary C fixture is compiled to
a genuine big-endian PowerPC64 ELF. The translated run and the original
instructions run through the independent PowerPC64 CPU both return 42.

### Fused double-precision PPE arithmetic

`fmadd`, `fmsub`, `fnmadd` and `fnmsub` use one binary64 rounding in the
ordinary nearest-even profile. Negated forms negate the rounded numeric
result. This does not add FPSCR controls, floating record forms or
guarantees for NaN payloads. Link generated C using
these instructions with the host math library (`-lm` on Linux). Run
`bash examples/test_ppu_reference.sh fused` for the independent PowerPC
comparison, including a cancellation result that is lost by separate
multiply and add. See [IBM's floating multiply-add reference](https://www.ibm.com/docs/en/aix/7.3.0?topic=set-fmadd-fma-floating-multiply-add-instruction).

### Single-precision PPE arithmetic

The non-record binary32 add, subtract, multiply, divide and fused forms
round to binary32 before widening the result into an FPR. Finite operands
must already be representable as binary32; an out-of-profile operand stops
with `PPU_FP_FORMAT` rather than silently rounding an input. Use the guest
`frsp` instruction for an explicit narrowing conversion. This implements
the default numeric mode, not FPSCR flags, alternate rounding or traps.
Linux hosts using fused operations link with `-lm`.

`bash examples/test_ppu_reference.sh single-float` independently checks
a compiler-produced PPC64 ELF for ties, subnormal products and fusion.
See [Power ISA v2.03, section 4.3.5.1](https://powerpc.dev/general/PowerISA_203_Final_Public.pdf#page=119).

### Signed 64-bit timestamp conversion and cue lookup

`fctidz` truncates to a signed 64-bit integer; `fctid` uses nearest-even in
the existing default floating-point profile. Both write the integer bits
to an FPR, saturate out-of-range values and return the signed minimum for
NaN. Guest FPSCR status and other rounding modes remain outside the profile.
Linux hosts using the rounded form link with `-lm`.

`bash examples/test_ppu_reference.sh timeline` independently checks large
positive/negative epochs, ties and saturation. `bash examples/test_psl1ght.sh`
also compiles the original read-only timeline reader with public PSL1GHT
stubs and verifies that the resulting integer actually selects the correct
cue through open/read/seek/close, including short and missing resources.
See [Power ISA, floating-point conversion](https://powerpc.dev/general/PowerISA_203_Final_Public.pdf#page=143).

### Bounded VMX unsigned-byte strip filter

The PPE can load/store 16-byte vector registers in big-endian lane order,
combine byte masks with logical ops or `vsel`, clamp unsigned
additions/subtractions, and take rounded
unsigned byte averages. Indexed vector accesses round the effective address
down to a 16-byte boundary and still require a complete readable or writable
guest region. Saturation sticks until cleared by `mtvscr`; `mfvscr` exposes
the SAT and NJ bits. No vector floating-point, VSX, or general VMX/AltiVec
coverage is claimed.

`bash examples/test_ppu_reference.sh vmx-strip` builds an original RGBA
filter and compares it against independent PowerPC execution. The real
PSL1GHT build in `examples/test_psl1ght.sh` also reads two strip pairs through
the public filesystem stubs and verifies changed source bytes, untouched
neighboring memory and descriptor cleanup. See the [AltiVec Programming
Environments Manual](https://www.nxp.com/docs/en/reference-manual/ALTIVECPOWERISAPEM.pdf).

### Cooperative PPU atomics

Readable homebrew can use 32- and 64-bit load-reserve/store-conditional
operations, including compiler-produced fetch-add and compare-exchange loops.
Regular stores and SPU DMA PUTs touching the same 128-byte reservation line
invalidate it. The model is deliberately single-PPE and cooperative; it is not
a concurrent guest scheduler or cross-thread memory model. Storage barriers
preserve the already-serial guest execution order in this profile.
`bash examples/test_ppu_reference.sh atomics` verifies compiler-generated
success and failure cases against an independent QEMU PowerPC64 execution.

### Original guest-driven Metal scene

`HB_SCENE_DEMO=1 bash ios/build-ipa.sh build/scene-ios` builds Cell Valley,
an original visual guest. Its translated PowerPC code moves and submits
colored terrain triangles; Metal renders them with a precompiled shader.
The portable scene tests and real Simulator screenshot checks are described
in [the iOS notes](ios/README.md#cell-valley-real-guest-produced-metal-geometry).
This is not a retail game frame.

### Explicit compact PPU function descriptors

For an **ordinary readable, static** PPU ELF whose entry is a pair of
big-endian 32-bit fields (code address, TOC), pass
`--entry-format opd32`. Supply an additional *known* descriptor address using
`--opd32-root ADDRESS` to make its function reachable during translation;
the guest performs its own indirect call and TOC switch. No descriptor
scanning, symbol guessing, dynamic linking or container processing is done.
The default direct/ELFv1/ELFv2 behavior is unchanged. The compact format is
declared in [PSL1GHT's PPU types](https://github.com/ps3dev/PSL1GHT/blob/master/ppu/include/ppu-types.h).

`bash examples/test_opd32.sh` assembles a source guest, links the entry
descriptor into RX memory and a second one into read-only data, compiles the
translation and compares the result with an independent PowerPC64 QEMU
execution. GNU PowerPC64 binutils and qemu-ppc64 are required.
To package a custom static readable ELF on macOS with Xcode, use:
`HB_ELF=your.elf HB_ENTRY_FORMAT=opd32 HB_OPD32_ROOTS="0x20000" bash ios/build-ipa.sh`.
The addresses in that variable must be known descriptors for **your** input;
omit it when there are none. This loads an entry ABI, not a complete PS3
process environment.

### Original homebrew sys_fs import profile

With `--bind-sysfs`, the offline translator reads the ELF's named
`.lib.stub` section (44-byte function-import records) and resolves a
bounded set of public `sys_fs` NIDs: open, read, close, seek, stat, fstat and
open/read/close directory. Known writable
four-byte import slots in the loader's private image receive compact
descriptors pointing at tiny statically translated PPC adapters. The input
file is never rewritten. Open's five-argument library call is adapted to
the six-argument read-only LV2 service; the other calls share their argument
layouts. The backend only sees the machine's explicitly mounted immutable
buffers. There is no host path resolution, arbitrary module loading or runtime
code generation. Granting access to the filesystem of the computer is **not**
part of this ABI.

Run `bash examples/test_imports.sh` to assemble an original program whose
only file operations go through its sectioned import table and compare five
observable asset cases, including a short read at either read call. Build a custom supported ELF with
`HB_BIND_SYSFS=1` in addition to the appropriate entry options. The shipped
scene uses this path to read its own bundle mesh. Valid dynamic PRXs, variable
and TLS imports, stripped import-table discovery, other library versions and
other NIDs are outside this profile. Unknown modules and operations fail
offline rather than silently succeeding. Format references:
[PSL1GHT's stub record](https://github.com/ps3dev/PSL1GHT/blob/master/ppu/sprx/common/libexport.c),
[public sys_fs identifiers](https://github.com/ps3dev/PSL1GHT/blob/master/ppu/sprx/libsysfs/exports.h),
and [library signatures](https://github.com/ps3dev/PSL1GHT/blob/master/ppu/include/lv2/sysfs.h).

### Static import profile: read-only files, normal pad input and GCM bootstrap

Use `--bind-homebrew` (or `HB_BIND_HOMEBREW=1` with the iOS build) to
allow thirteen known function imports across **sys_fs**, **sys_io** and **cellGcmSys**. The older
`--bind-sysfs` switch remains filesystem-only. The pad functions are
ioPadInit, ioPadGetData and ioPadEnd; the offline PPC thunks call private
host adapters, **not** purported stock LV2 pad syscall numbers. The iOS scene
uses a guest-owned normal `padData` buffer, and reads the left-stick horizontal
halfword to pan. The existing touch/controller activation maps to Cross, the
normalized host X/Y to the left stick, and the right stick stays centered.
There is one always-present virtual controller; pressure/sensor modes,
enumeration, USB/Bluetooth device fidelity and haptics are not implemented.

`bash examples/test_imports.sh` additionally links and runs an independently
assembled ELF with the *opposite module order* to the packaged scene. The final
word combines one real mounted byte and three guest-visible input fields.
`sh runtime/cell/test.sh` checks error returns, changed/unchanged reports,
failed output writes, isolation and disconnect. Public ABI references:
[PSL1GHT sys_io module](https://github.com/ps3dev/PSL1GHT/blob/master/ppu/sprx/libio/config.h),
[function IDs](https://github.com/ps3dev/PSL1GHT/blob/master/ppu/sprx/libio/exports.h),
[pad data layout](https://github.com/ps3dev/PSL1GHT/blob/master/ppu/include/io/pad.h).

### Word rotate and mask

The PPU AOT supports the word mask, insert and register-count forms
(`rlwinm`, `rlwimi`, `rlwnm`) and their record forms. This covers common compiler
output such as `slwi`. In 64-bit mode a wrapping word mask is not equivalent to
truncating the result to 32 bits. `bash examples/test_word_rotate.sh` compares
the full register and condition register in 144 independent assembled cases
against QEMU. `bash examples/test_ppu_reference.sh rotword` compiles original
C and compares its translated output with independent
PowerPC execution under QEMU, not physical hardware.

### PPE integer division

The AOT translator accepts `divw`, `divwu`, `divd` and `divdu`, including
overflow-enable and record forms. It preserves carry and sticky summary
overflow and never performs an invalid signed host division. Where the
PPE leaves a result undefined, this profile uses a zero quotient; the
upper word of 32-bit quotients is zero, and a word record compares the
low word as signed. Those choices are not a hardware guarantee. Run
`bash examples/test_ppu_reference.sh divide` to compare the original C
guest against independent PPC64 execution under QEMU. References:
[PowerPC User ISA, integer divide](https://powerpc.dev/general/PPC_Vers202_Book1_public.pdf#page=68),
[IBM divd](https://www.ibm.com/docs/en/aix/7.1.0?topic=set-divd-divide-double-word-instruction).

### PPE cache-block zero

`dcbz` zeros the containing **128-byte** cache block in this Cell PPE
profile, with normal guest write permissions. A full block must fit in one
writable mapped region; a failed write does not change the region. This
models ordinary cacheable RAM, not MMIO, cache-inhibit modes or physical
cache timing. `bash examples/test_ppu_reference.sh cache-zero` compiles an
original C guest and compares its two zeroed blocks and untouched neighbors
with a QEMU POWER8 reference using the same 128-byte block size. See the [IBM CBE Programming Handbook,
section 6.1.6.4](https://arcb.csc.ncsu.edu/~mueller/cluster/ps3/SDK3.0/docs/programming/CBE_Handbook_v1.1_24APR2007_pub.pdf#page=147).

### Bounded RSX PUT/GET queue (original homebrew)

Cell Valley no longer sends individual clear or draw ranges to the host.
The current build obtains its guest-RAM control record and command region
through the three public GCM imports; the original small diagnostic queue
remains available with a project-local bootstrap. It builds normal method words,
publishes a **PUT IO offset** with a PPU store, observes **GET**, and recycles
the first half of its ring with an explicit old jump. The host drains at the
existing cooperative present boundary. The queue control words and ring are
ordinary guest RAM, **not physical device MMIO**. One clear / immediate draw
per drain, an explicit wrap, 1,024 fetched words and a single command fragment
are the limits (16 KiB maximum for the separate diagnostic ring). Unmapped memory, malformed commands and unsupported jumps
never advance the acknowledged GET or publish part of a frame. This is not a
general graphics driver, GCM API, shader translator or title compatibility claim.
Run `bash ios/test-scene.sh`; its negative guest test checks that a malformed
END suppresses a preceding legitimate clear and all geometry.
Public ABI references: [control layout](https://github.com/ps3dev/PSL1GHT/blob/master/ppu/include/rsx/gcm_sys.h),
[jump flag](https://github.com/ps3dev/PSL1GHT/blob/master/ppu/librsx/rsx_internal.h)
and [jump producer](https://github.com/ps3dev/PSL1GHT/blob/master/ppu/librsx/commands_impl.h).

### Vertex arrays in guest IO memory

The non-indexed original scene profile writes an interleaved 12-byte record per vertex
(two big-endian floats and four RGBA bytes), binds attr0 and attr3, then
publishes a normal NV4097 non-indexed vertex batch in the PUT/GET queue.
The consumer reads from the mapped IO aperture, not a bundled host-side mesh.
Formats, alignment, stride, first/count, fetch windows, finite viewport
coordinates and opaque colors are checked before any result is published.
Fractional positions are preserved. The fixture deliberately uses pixel-space
XY and a fixed shader; this is not a general vertex program, texture pipeline
in that non-indexed profile. `bash ios/test-scene.sh` covers independently authored
array commands (separate buffers/strides and nonzero first), changed bytes,
late errors and the whole translated guest. The exact iOS Simulator proof
includes real per-run fetch counters and two independently checked screenshots.
Public method definitions: [PSL1GHT NV40 register constants](https://github.com/ps3dev/PSL1GHT/blob/master/ppu/include/rsx/nv40.h)
and [guest bind/draw producer](https://github.com/ps3dev/PSL1GHT/blob/master/ppu/librsx/commands_impl.h).

### Indexed triangle lists

The packaged test scene uses 137 unique vertices and 207 real U16 indices to
reconstruct the original Cell Valley triangles. Its separate asset is 2,072
bytes. The PPU validates the mesh and writes the index list in its guest IO
window; the consumer accepts ordinary offset/type/location and indexed batch
methods. Big-endian U16 and U32 are supported with a bounded 0–239 index
range, nonzero element start, and repeated/out-of-order elements. Attributes
are expanded for the fixed Metal triangle pipeline: this is **guest indexed
submission**, not a native Metal indexed command. Restart, other primitive
types, arbitrary vertex formats and broadly compatible GCM setup are not
supported. `bash ios/test-scene.sh` exercises both widths, data-only changes,
out-of-range detection and frame rollback, plus positive/negative translated
guest runs. [Public indexed-draw encoding](https://github.com/ps3dev/PSL1GHT/blob/master/ppu/librsx/commands_impl.h).

### Depth visibility, separately verified from the indexed scene

The guest can supply normalized F32 Z and set NV4097 depth comparison (LESS),
write enable and test enable before a draw. Metal uses a Depth32Float attachment
cleared to 1 and interpolates that Z at each pixel. The separate crossing-plane
fixture never changes its six vertices, colors, or draw order. Turning on the
test makes only the left half of the overlapping red triangle visible. CI
checks 160 interior pixels on each side in each mode and saves both screenshots
beside the indexed scene pair. The Linux entry-point tests verify guest state,
vertex bytes, and rollback, not physical GPU output. This is not projection,
general surface state or full RSX. [Public depth registers](https://github.com/ps3dev/PSL1GHT/blob/master/ppu/include/rsx/nv40.h).

### Upstream PSL1GHT startup and import stubs

`bash examples/test_psl1ght.sh` builds this repository's original C source
with a real upstream startup and toolchain layout: unmodified CRT assembly,
process metadata, sys_fs import assembly, linker script and ELF metadata
postlinker from [PSL1GHT revision bc995bd](https://github.com/ps3dev/PSL1GHT/tree/bc995bd131c0979335786cde7d0d91036bf44b61).
The produced ordinary ELF is fed directly to the AOT compiler. Its compiled
entry runs through those stubs to load a four-byte word from an immutable
mounted asset. The fixture never uses a game binary, SELF utility, firmware or
system libraries from a console. A first run fetches ten digest-verified
source files; `HB_PSL1GHT_CACHE` can point to an already populated directory
for an offline rerun. Use Linux with Clang, GCC/cpp, GNU powerpc64-linux-gnu
binutils, libelf-dev and Python. The narrow CELL/OPD32 profile handles
PSL1GHT's RO/RW segment flags and its empty TLS/GPU placeholders only;
other vendor flags and nonempty special segments are not interpreted.

The same script links a second original freestanding C program with the real
PSL1GHT cellGcmSys and sys_fs stubs. It initializes one aligned 1 MiB IO
aperture, obtains the context/control records, converts guest addresses to IO
offsets, writes a clear and array draw, then observes GET catch up with PUT.
Changing the mounted four-byte color changes its three output vertices. This
C guest uses no private queue or presentation call. A separate bundled
indexed guest uses the same three public GCM imports plus a project-specific
cooperative frame boundary. There is no automatic fragment refill, async
device, custom GPU shader, or commercial input.

### Public display registration and synchronous framebuffer scanout

A third independently linked original C guest registers two 16×9 A8R8G8B8
buffers in a separate, 64 KiB guest-local region returned by
`gcmGetConfiguration`. Their IDs, offsets, pitches and pixels differ. It
calls `gcmSetDisplayBuffer`, `gcmSetFlip` and
`gcmGetCurrentDisplayBufferId` through real upstream stubs, resumes after
each successful flip, validates the observed IDs, then returns 42. Linux
checks every decoded pixel against an independent expectation. The simulator
test takes that **same Linux-tested ELF artifact** rather than reconstructing
the scene, then samples both actual drawables. Its test harness pauses the
guest between two public flips so it can capture each in turn. No host-side
test pattern is used for rendering. Run `bash examples/test_psl1ght.sh` and
`bash ios/test-scene.sh`; screenshots, if the exact CI passes, are in
`scanout-2.png` and `scanout-5.png`. The regular Cell Valley GPU-draw path
remains separate. Only CPU-written pixels, linear pitch, the stated size and
synchronous flips on an empty queue are supported. This does **not** emulate
queued flip packets, vblank, GPU rendering to local memory, or a game frame.

### Static TLS for an authored CELL ELF (local prototype)

A real upstream-linker homebrew ELF can carry a nonempty PT_TLS even when
there are no shared modules. In the explicit CELL OSABI / OPD32 profile,
`--static-tls` makes one private static local-exec TLS block per PPU session.
Initialized bytes must be backed by the matching non-executable PT_LOAD;
the loader zeroes the remainder and initializes the PPC64 r13 thread pointer.
Pure .tbss is separately supported. The guest mapping is capped at 64 KiB.
Set `HB_STATIC_TLS=1` with `HB_ELF` and `HB_ENTRY_FORMAT=opd32`
for an authored custom iOS build. Both test fixtures passed its offline
translation step on Linux. Xcode was unavailable; no iOS build or launch
was verified for this change.

Reproduce with `bash examples/test_psl1ght_tls.sh` using the same Linux
dependencies as the upstream startup test plus qemu-user. This builds both
original CELL ELFs with unchanged upstream crt0/linker and compares full
results to the same compiler-produced object in a standalone Linux
PowerPC reference. Set `HB_TLS_ARTIFACT_DIR` to retain both owned ELF files
and their checked 16-byte outputs. To test a second target, set
`HB_TLS_TEST_CC` to its compiler (or compiler wrapper) and
`HB_TLS_TEST_RUNNER` to its Linux user-mode emulator; the host SDK tools
still use `CC`. The x86-64 Linux and emulated AArch64 Linux results matched
the independent PPC64 reference. No runtime TLS lookups, dynamic
relocations, pthreads, PRX or retail inputs are supported by this milestone.
