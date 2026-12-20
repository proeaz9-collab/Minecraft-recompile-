# Compatibility tracker

State is based on observed tests, not planned support. The target title is **not playable, tested or demonstrated**.

| Area | Implemented in this checkpoint | Open work |
|---|---|---|
| PPU AOT | ELF64 BE PPC64 static direct entry, ELFv1 descriptor, ELFv2 global entry or explicit compact OPD32 descriptor; offline C11 lowering; scalar arithmetic with XER CA/OV/SO, shifts/sign extension, word and doubleword rotate/mask, comparisons/CR fields, direct and LR/CTR branches, XER/LR/CTR moves, immediate/indexed/update scalar memory and an sc callback | Broader compiler-generated instruction coverage and indirect target discovery (currently requires declared executable addresses or function symbols), multithreaded memory ordering, full FPU/VMX, complete ABI, dynamic TLS and PRX/imports |
| Scalar PPU floating point | Binary64 arithmetic, unordered compare and CR fields, sign/bit moves, binary32 and 64-bit guest memory, limited conversion, including 32-bit truncation via stfiwx | FPSCR, guest rounding/traps/record forms, scalar single-precision arithmetic, SIMD and PS3 exception fidelity |
| Cooperative PPU atomics | 32/64-bit LR/SC with matching reservations, same-line store/SPU PUT invalidation and serial fences | Multi-PPE scheduling, async ordering, exception delivery and SPU reservation commands |
| Guest memory | Sparse 32-bit PT_LOAD address space with permission checks and BSS; stack; default-container LV2 page allocation/free/query; big-endian 1/2/4/8-byte accesses and bounded instruction execution | Container-specific allocation, shared mappings, physical aliases, end-to-end MMIO, alignment/exception model |
| SPU | Standalone interpreter, 21 operations, 128 vector registers, 256 KiB local store, SPU ELF32-BE loader and bounded CLI, mailboxes, execution budget, permission-checked synchronous MFC GET/PUT and tag queries | SPU loading and scheduling from PPU, async/full MFC, full ISA |
| LV2 / Cell | PPU syscall adapter for 3 synthetic process/timebase queries and stock-numbered user memory calls 348/349/352 and bounded read-only file calls 801/802/804; four offline sys_io pad imports and seven bounded CellAudio PCM imports | General module/PRX imports, threads, synchronization, general filesystem; diagnostic homebrew calls are not stock guest APIs |
| RSX to Metal | Validated guest clear packets, private diagnostic triangles, a bounded stock-method immediate triangle subset and three bounded GCM setup/control plus four display/config imports, and a guest RAM PUT/GET queue with main-memory F32x2/U8x4 arrays with bounded U16/U32 indexing; guest transforms camera positions before real Metal rendering via precompiled shaders | Full GCM setup/MMIO, async FIFO, game shaders, textures, GPU synchronization |
| Visible homebrew menu | Guest chooses an active row; portable framebuffer displays menu, successful run and audio request; actual PNG captures verified on Linux | Verify iOS display on device; unrelated to Minecraft menu |
| Audio / touch / gamepad | Original scene reads normal pad input via imported sys_io functions; legacy diagnostics can request a beep; compiled homebrew can submit one stereo CellAudio PCM block per host tick | Continuous CellAudio ring and events, additional pad modes and physical device verification |
| Native iOS / IPA | Compiles generated C offline, links native iOS arm64 app; macOS unsigned packaging script and GitHub Actions recipe | Normal signing for physical devices, physical iPhone execution; inspect Actions for actual build results |
| Retail Minecraft compatibility | Not verified; no retail files used | No game compatibility claim. All bring-up uses original homebrew and synthetic tests. |

## Checks

1. `python3 -B -m unittest discover -s tests -v`: 33 PPU regression cases plus 4 import-table and 2 provenance tests cover native host execution, LR/CTR control flow, signed CR conditions, big endian data and BSS, syscall hooks, limits, permissions and malformed inputs.
2. Execute the README example and check `status=0 r3=42`. This is an observable result from translated code, not a canned success value.
3. iPhone installation and real device execution require separate testing and normal Apple signing. No unsigned archive can establish device behavior by itself.

4. Thirteen Cell/SPU/LV2/DMA/report test groups and SPU ELF loader/CLI tests: `sh runtime/cell/test.sh`.
5. Portable RSX/input/framebuffer/audio suite, including guest-generated output: `bash ios/test-host.sh`.
6. Native PPU → sc → LV2 dispatch cross-module regression is included with the PPU suite.
7. Verified 20 PPU cases using Zig 0.15.2 to cross-compile AArch64 Linux executables and QEMU user mode to execute them on an x86-64 host. The synthetic demo produced `status=0 r3=42`. Native Linux ARM64 workflow and unsigned iOS device-package workflow are separate checks.
8. A separate acceptance script compiles original C to both PowerPC64 ELF ABIs, statically translates a real indirect function call, and checks return value 42 and a fault for undeclared targets.
9. `bash ios/capture-menu.sh` runs the translated PPC menu guest and records the actual initial, activated-probe and audio-request framebuffers.
10. Hosted Simulator job boots, installs and launches an iPhone Simulator build and checks startup and probe-result screenshot pixels. It publishes captures and exact-commit provenance. Check the individual run for a verified result (separate from physical iPhone execution).
11. `bash examples/test_fpu_guest.sh` compares a real compiler-generated floating-point C guest to QEMU PowerPC64. Both independently return 42.
12. `bash examples/test_ppu_reference.sh atomics` checks compiler-generated 32/64-bit atomic fetch-add and compare-exchange success/failure against QEMU PowerPC64.
13. `bash ios/test-scene.sh` tests the translated scene guest, motion and malformed-packet rollback. The separate Metal CI job attempts real iPhone Simulator captures and verifies original guest geometry and camera response.

14. The Cell Valley guest allocates its triangle stream with LV2 call 348, transforms and submits it from the returned mapping, then frees it with call 349. The portable scene probe exercises this guest through the same bridge as the iOS host. The Cell suite separately checks budget queries, 64 KiB/1 MiB alignment, zeroing on reuse, atomic output-pointer failures and reservation invalidation. A preceding [Simulator run](https://github.com/proeaz9-collab/Minecraft-recompile-/actions/runs/50479242034) verified both camera positions before the allocation change.

15. The generated runtime offers bounded open/step/close sessions: registers,
reservations, heap and PC survive budget slices and completed cooperative yield
calls. Normal return and faults latch. The iOS host runs the streaming version
of Cell Valley with one guest heap; a frame counter in that heap and a left →
right → left camera test detect restarts or accumulated pan. The simulator CI
now aims to capture both inputs in **one** app process, checks actual pixels
and stores a guest-counter/PID proof. See the exact commit's run before
claiming that a new simulator test passed.

16. The iOS scene now loads its original mesh from a separate bundle file,
not from its ELF. The translated guest opens the file, reads its bytes into
guest heap, checks the byte count and closes it before drawing. An end-to-end
probe supplies the same ELF with missing, truncated, correct, and altered
assets. Only the complete assets render, and changing a source color changes
the decoded vertex. The filesystem suite also exercises offset isolation,
bounded short reads, EOF and permission faults. No host path is exposed.

17. The bundled streaming guest constructs big-endian NV4097 immediate draw
method words in its heap and submits them to the Metal bridge. A separate
literal FIFO test checks component order, non-incrementing writes and rejection
of incomplete/oversized batches. These are stock draw methods, **not** stock
FIFO transport, programmable shaders or complete RSX emulation.

Branch handoff: `homebrew/lv2-user-memory`. Working sequence: allocate a guest
page → read the separate original mesh via LV2 → assemble method words in PPU
code → decode and submit triangles to Metal → present and resume the very same
PPU session. Run `bash ios/test-scene.sh` for native probes, then check the
exact Actions revision for simulator/IPA status. [Allocator milestone CI](https://github.com/proeaz9-collab/Minecraft-recompile-/actions/runs/50480811140)
passed all five jobs. Later revisions require their own evidence. Next substantial
graphics gaps are vertex arrays/indexed drawing, normal RSX command-buffer
transport and programmable transforms. No retail executable or assets were used.

18. Original assembled compact-descriptor ELF: implicit code-vs-data guessing
is not used. Explicitly loading a descriptor in RX memory and a separate
indirect descriptor with its own TOC yields 42 in both native AOT and an
independent QEMU PowerPC64 run. Omitting the indirect root yields BAD_PC;
truncation, misalignment, non-code targets and incompatible ELFv2 entry
semantics are rejected. The streaming iOS scene now uses an original compact
entry too. [Persistent-session CI](https://github.com/proeaz9-collab/Minecraft-recompile-/actions/runs/50481078150)
passed all five jobs; its same-process heap counter advanced between two
independently verified simulator screenshots.

**Generic work still needed:** module imports/PRX relocation, real process and
thread services, more PPU/SPU instructions and coupling, full GCM/MMIO
transport, vertex arrays/textures/shaders, and actual hardware tests. **Separate
title-test prerequisite:** no authorized ordinary readable Minecraft source or
ELF and matching usable data were provided; no title boot, menu or frame has
been shown. Homebrew tests and images establish only their named profiles.

[Bundled asset CI](https://github.com/proeaz9-collab/Minecraft-recompile-/actions/runs/50481325477)
and [immediate FIFO CI](https://github.com/proeaz9-collab/Minecraft-recompile-/actions/runs/50481543088)
also passed all five jobs. On the FIFO revision, the downloaded simulator
artifact matched 12,274 geometry samples per frame at two camera positions;
the persistent guest counter went from 2 to 334 in one simulator process.
These captures show only Cell Valley, never Minecraft or physical hardware.

19. Explicit static binding for the three ordinary sys_fs open/read/close
function imports in a sectioned, readable, homebrew PowerPC ELF. An original
GNU-as fixture calls through bound descriptors (contains no direct sc), reads
twice via a persistent descriptor, and returns a value determined by mounted
bytes; other asset contents, a short file and no file are distinguished.
The iOS scene now uses the same metadata/descriptor route to its bundled mesh.
Malformed metadata and unknown NIDs/modules reject at translation time. This
does not load full PRX modules, perform general relocations or establish title
compatibility. A practical next step is expanding tested single-module HLE
or replacing the private GPU submission with a bounded mapped command queue.

20. Static resolution is keyed by **module and NID**. One original GNU-as
ELF orders sys_io before sys_fs and permutes all six slots; its return word
contains an actual mounted file byte, Cross bit, and X/Y read from a normal
guest-memory pad report. Another original guest, the streaming scene, puts
sys_fs first and pans using imported PadInit/GetData instead of a private
input call. The virtual pad's state belongs to its guest session; short or
read-only buffers cannot consume a changed report, and unchanged input
returns zero length without clobbering button words. Scope: one virtual pad,
normal report only, using the existing host touch/controller snapshot. No
multi-controller enumeration, rumble, pressure/sensors or hardware verification.

[OPD32 Actions run](https://github.com/proeaz9-collab/Minecraft-recompile-/actions/runs/50482058203)
passed all five jobs. Its downloaded simulator frames matched all 12,274 sampled
geometry pixels each, at guest frames 2 and 208 in one process. These were
original Cell Valley captures, not a game/title run. The two-module checkpoint
initially required variable-shift substitutions in its independent test;
the original slwi instructions are restored in checkpoint 21. See the distinct
title-input prerequisite above.

21. PPU word rotates: rlwinm, rlwimi, rlwnm (including record forms and
compiler aliases such as slwi). A freestanding C packing/rotate program built
with real Clang returns 42 in native translation and QEMU PowerPC64.
Independently assembled coverage compares **144 full 64-bit destination
registers and 144 complete CR snapshots byte-for-byte** with QEMU. It includes
wrapping masks that can retain upper GPR bits in 64-bit mode, preserved
destination bits on insert, zero and boundary rotations, aliased registers and
SO/CR behavior. The original two-module test now runs its ordinary slwi
instructions as written. Reproduce with `bash examples/test_word_rotate.sh`,
`bash examples/test_ppu_reference.sh rotword`, and `bash examples/test_imports.sh`.

[Three-function sys_fs CI](https://github.com/proeaz9-collab/Minecraft-recompile-/actions/runs/50482491841)
passed all five jobs. Both downloaded simulator captures matched all 12,274
geometry points per frame; its guest frame count advanced 2→698, PID 5160.
This is original homebrew, not verified physical hardware or retail code.
General GPU transport/vertex arrays, broader module coverage and the separate
authorized title-input prerequisite remain open.

22. Guest-owned RSX PUT/GET prototype. Cell Valley registers one bounded guest
RAM ring, then builds clear + draw packets in it and publishes PUT using an
ordinary PPU store. It checks the previous consumer GET before reusing space
and inserts an explicit old jump when wrapping. No per-frame address/length
draw or clear calls. The synchronous consumer recognizes NOP, one validated
jump back to this ring's IO base, the existing color clear and one immediate
triangle draw per drain. It acknowledges GET and publishes the frame only
after the entire transaction validates. The iOS proof now records successful
consumer drains, wraps and GET next to its guest-frame sequence; inspect the
exact revision's CI for the result.

Independent tests cover 3 produced frames and a wrap, a malformed guest
END after a valid clear, partial packets, misaligned/outside PUT, altered GET,
overlapping/truncated/read-only bindings, repeated/foreign jumps, no-op
work and both sides of the 1,024-word cap. Physical MMIO, libgcm initialization,
DMA address translation beyond this one window, async execution, call/return,
persistent draw state, vertex arrays and arbitrary shaders remain unsupported.
See `bash ios/test-scene.sh`. A practical next general rendering step is a
bounded guest-memory array draw with documented formats, instead of only
immediate coordinates. No change to the missing authorized title input.

[Two-module pad Actions](https://github.com/proeaz9-collab/Minecraft-recompile-/actions/runs/50482831700)
passed all five jobs. Downloaded exact-commit Cell Valley artifact verified all
12,274 sampled geometry pixels per frame; guest frame 2→688 in one PID 4455.

23. Bounded guest vertex arrays: the original streaming guest converts its
mesh into 207 interleaved F32x2/U8x4 vertices in guest IO memory, including
the camera transform, and publishes an **84-byte** clear + attributes + draw
batch. Its x/y/color values for all 207 vertices match the separate source
asset. The consumer handles main-memory offsets, independent strides, nonzero
start indices and fractional XY without rounding and never reads outside its
one IO aperture. Unsupported formats, locations, frequency, excessive count,
late NaN/infinity or out-of-range coordinates and nonopaque colors reject
before GET/scene/counters commit. A second independent queue submission of
the same packet reflects modified vertex bytes. Both legacy immediate and
array rendering remain under test. The simulator proof now also requires
one successful array frame and 207 actual vertex fetches per guest frame.

[Word-rotate CI](https://github.com/proeaz9-collab/Minecraft-recompile-/actions/runs/50483096514)
passed all five jobs; its downloaded Cell Valley artifact matched all 12,274
geometry samples per frame, count 2→557 (one PID 4522). Future generic work
includes indexed drawing, broader attribute/state formats, shader and texture
support and real GCM initialization. No title input, title frame, physical
device or general compatibility claim.

24. Original indexed mesh using NV4097 index buffer offset, type/location and
indexed batch methods. The separate resource really contains **137 distinct
vertices and 207 U16 indices** (2,072 bytes). The PPU validates its header,
counts, tail and every index before submission, transforms each unique vertex,
and issues a 96-byte clear/bind/draw packet. The consumer expands guest
indices in order using the mapped IO aperture; the fixed Metal backend still
issues a normal triangle draw, **not a native Metal indexed draw**. Both the
previous immediate and non-indexed profiles remain covered.

Original local checks reconstruct all 207 rendered positions/colors from the
separate asset, vary the camera and change an actual shared vertex. Independent
U16 and U32 cases have a nonzero start, repeated/reordered indices and a change
to index bytes alone. Invalid type/location, index alignment, a buffer cut off
at the last entry, a high U32 index, and an attribute reference outside the
aperture reject without advancing GET, counters or frame. The translated guest
also rejects a corrupted disk index and faults cleanly on a deliberately
truncated GPU index buffer. The exact simulator job must measure 207 index
reads per real rendered guest frame. This is not a retail frame or device test.

Limits: zero base-vertex, at most 240 drawn elements and indices 0–239;
no primitive restart, strips, local video memory, programmable shaders or
textures. General graphics and process/runtime work, and the separate
authorized title-input prerequisite, remain open.

[PUT/GET Actions proof](https://github.com/proeaz9-collab/Minecraft-recompile-/actions/runs/50483485206)
passed all five jobs on 4b7ea829. Downloaded iPhone Simulator artifact
17308715270 matched all 12,274 geometry samples per frame; it reported 529
queue drains, 264 explicit wraps, GET 68,876 and guest frame 2→529, PID 4812.
These results are for that exact original immediate-mode queue build.

25. Bounded 3D visibility: guest array position can be F32x3 with normalized,
finite Z; pre-draw depth-test, depth-write and LESS state are consumed.
The iOS host forwards interpolated Z to Metal and uses a Depth32Float render
attachment cleared to 1. A *separate original guest* submits two overlapping
triangles with identical XY, fixed colors and the same draw order every frame.
The red triangle slopes from Z=.125 to .875; the second cyan triangle stays
at .5. Only the guest depth-enable method changes with host input. The CPU
probe confirms all geometry and colors stay identical. Unsupported depth
function/flags and nonfinite Z reject the entire queued frame. The simulator
test must see cyan across both halves when disabled, and red only on the left
when enabled: whole-triangle sorting cannot satisfy this. Check the exact
revision's Actions result before claiming those pixels have been observed.

This is a fixed guest depth profile, not general surface allocation/clears,
arbitrary comparisons, stencil, projection, shader translation or a title
frame. The existing indexed Cell Valley pair is captured first and labeled
separately. `bash ios/test-scene.sh` runs the portable checks.
[Non-indexed vertex-array simulator job](https://github.com/proeaz9-collab/Minecraft-recompile-/actions/runs/50483811333)
produced a verified artifact with 479 array frames, 99,153 actual vertex
fetches, 239 wraps, frame 2→479 and complete geometry/camera pixel checks.

26. **Real linker interoperability, not just a handcrafted ELF.** Original
freestanding C is compiled to PPC64 ELFv1 and linked using byte-for-byte
upstream PSL1GHT crt0, process metadata, full sys_fs stub assembly and
lv2.ld. The unmodified upstream ELF-only postlinker fixes the three surviving
imports after GNU ld section GC. Before the loader change, the exact program
failed with `invalid size, address, or permissions on PT_LOAD`: the linker
sets high CELL address-space flags for an RO data region and a writable BSS
region. It also emits an empty graphics region with no usable alignment, and
an empty TLS header. The explicit OPD32/CELL-OSABI homebrew profile now maps
only the observed RO and RW flag combinations with their original access
bits and ignores only the two exact inert placeholders. No TLS allocation,
nonempty special GPU mapping, unknown flags or W+X permissions were enabled.

The complete test runs from the upstream entry descriptor, through real CRT,
Clang C, real call stubs and HLE into our immutable mounted file: results
42, 0x12345678, short-read sentinel, missing-file error. It checks actual .lib.stub
record count and the postlinked input's unchanged digest after translation.
Reproduce: `bash examples/test_psl1ght.sh` (Linux; Clang, GNU PPC64 binutils,
libelf-dev, GCC/cpp and Python). Inputs are fetched by exact digest; no
upstream source or binary is vendored. This is a focused ELF and import
interoperability profile, not full startup/libc, proprietary libraries,
arbitrary PRX support or a title boot.

[Indexed CI](https://github.com/proeaz9-collab/Minecraft-recompile-/actions/runs/50484127031)
passed all five jobs. Exact artifact 17308860043 had 607 indexed frames,
125,649 element reads and 303 wraps. [Crossing-plane artifact run](https://github.com/proeaz9-collab/Minecraft-recompile-/actions/runs/50484401339)
produced artifact 17309020395: both indexed camera captures passed, and the
separate original depth probe matched all 320 samples per view off and on,
with opposite winners on either side only when depth was enabled (PID 5977,
guest frames 2→153). These are iPhone Simulator results only.

27. **Public GCM bootstrap, control and address mapping.** The portable test
builds an original C input against real unmodified PSL1GHT cellGcmSys and
sys_fs stubs and runs it from the upstream entry. It reads a mounted color,
initializes a single aligned 1 MiB guest IO aperture, uses the returned
BE context/current and control registers to submit an array draw, and checks
GET==PUT through a public getter. Vertex data is placed outside the command
fragment. Two differently colored mounts produce different three-vertex
output; the separate packaged indexed guest uses these public functions too
and still has a private cooperative present boundary. The C guest needs no
private call. Reproduce both via `bash examples/test_psl1ght.sh` and
`bash ios/test-scene.sh`. Direct tests cover alignment, endpoints, malformed
sizes, output-pointer aliasing and permissions, reserved-state collision,
repeat-init rollback and state isolation. Inputs are ten digest-pinned public
source files. [Upstream module exports](https://github.com/ps3dev/PSL1GHT/blob/bc995bd131c0979335786cde7d0d91036bf44b61/ppu/sprx/libgcm_sys/exports.h).

Only the first command fragment is modeled: 4 KiB reserved prefix, end at
32 KiB−4, null callback; synchronous drains at explicit safe points, up to
one clear/draw per tick. No automatic refill, general VM/IO remaps, display
buffers/flip scheduling, shaders or ordinary full SDK app compatibility.
Actual retail-frame and physical-iPhone prerequisites are unchanged.

28. **First display-buffer scanout from real public stubs.** The same CRT,
linker, and libgcm_sys stubs build a third original C guest. It discovers
a bounded separate local VRAM region using gcmGetConfiguration, converts two
pointers to offsets, writes two distinct 16×9 buffers, registers IDs 2 and 5
at pitches 64 and 128, and flips to each. After each resume the guest queries
the current display ID. The second pitch's padding is magenta and must not
appear in the scanout. Linux verifies all 144 guest texels on both frames and
the final guest return 42. Simulator CI hands off the exact Linux-tested ELF
with its ordinary startup and imports; tests record ELF digest, app PID, flips,
IDs, pitch and 576 pixel samples per capture. Check exact Actions status
before claiming its screenshots. Earlier tests and packaged indexed demo
are unaffected. Public signatures: [PSL1GHT gcm_sys.h](https://github.com/ps3dev/PSL1GHT/blob/bc995bd131c0979335786cde7d0d91036bf44b61/ppu/include/rsx/gcm_sys.h).

This program also exposed an actual Clang-generated mfocrf field read.
The translator accepts a single-field mask only; eight selected fields and
the unchanged CR are compared with QEMU independently, together with the
previous 144 rotate/mask cases. Invalid/reserved encodings reject offline.

Bounds: 64 KiB guest-local RAM, eight slots, one linear 16×9 32-bit pixel
format, and synchronous public-call HLE (not hardware FIFO flip records).
Abort on pending commands; no vblank, callbacks, tiles, timed scanout, or
GPU drawing into the registered local surfaces. The two registered buffers
are guest CPU-written. Nothing was tested on a physical phone or with retail
code. The same ELF contains no private presentation trap and no retail input.
Next meaningful graphics dependency: connect a bounded GPU render-target write
to this scanout path. Separately, no authorized readable Minecraft inputs.

29. **Local-only continuation: NV4097 software raster writes into local color0
before public flip.** Based on the hosted display-buffer checkpoint, scoped
local clear/writeback (including 18 unregistered-surface endpoint cases) was
reconstructed and retested. The original pinned-toolchain C guest builds a
real command stream, flips IDs 2 and 5, clears exactly 50 pixels in the
pitched ID 5 surface and flips again. It then submits original main-memory
vertex/color arrays for two opposite-winding triangles, clipped to its
scissor rectangle. It reads altered pixels, the neighboring old color, and
untouched pitch padding back with ordinary PPU loads **before** the fourth
public flip. Final success is computed by the guest (42).

`bash examples/test_psl1ght.sh` checks all 576 visible texels over four
flips. Optional `HB_SCANOUT_PPM=/tmp/target.ppm` records the final 16×9
snapshot through the same native bridge tested on Linux. `bash
ios/test-scene.sh` separately checks indexed seam ownership (16 covered
samples, no doubling), 12 malformed clear and 7 late-draw rollback cases
across every word of the 64 KiB region, and all previous queue/depth cases.
The entire clear + draw transaction remains invisible until fully validated.
The local target returns no Metal triangle overlay; its only output is
guest VRAM. It uses deterministic CPU software raster, sample centers,
half-open edges, opaque flat triangles with whole-pixel pretransformed
XY, Z=0, and a single linear A8R8G8B8 target of size 16×9. Not a programmable
pipeline, not general render-to-texture, not hardware GPU rasterization,
not a retail title. These new writes were **not** published or run on iOS.
[Hosted scanout CI](https://github.com/proeaz9-collab/Minecraft-recompile-/actions/runs/50486033664)
is for earlier revision 567a1676 only: five jobs passed, and its two
CPU-written homebrew snapshots matched all 576 screenshot samples each.

30. **Local-only: TEX0 and UV affect actual guest scanout pixels.** The
same original C guest with pinned upstream CRT and stubs writes a pitched
4×4 texture into guest main RAM and submits bounded slot-0 NV4097 texture
setup and F32x2 UVs (attribute 8). Two opposite-winding triangles use
mirrored affine U and an independent V gradient. A bounded software sampler
writes the pitched local color0 surface before the PPU verifies the new
pixels and calls a public flip. Between its last two flips the guest changes
exactly one source texel; only its two corresponding target pixels change.
All 864 visible texels across six flips and final guest return 42 are checked
independently by `bash examples/test_psl1ght.sh`. Set `HB_SCANOUT_PPM` to an
output path to dump the last frame.

`bash ios/test-scene.sh` separately checks indexed UV, a 3×2 texture, a
16×2 texture ending at the final byte of main IO, the exact U=V=1 endpoint,
and rollback for 16 malformed texture/UV submissions, including a staged
clear. It checks all 64 KiB of local memory in each case.

Only slot 0, one opaque linear A8R8G8B8 level in main RAM (1–16 texels per
dimension), identity channel order, nearest sampling, normalized Q8 UV and
white tint are supported. No shaders, swizzled/compressed formats, mipmaps,
perspective interpolation, blending, hardware raster, physical iPhone or
retail-game verification. This change was not published or run in Simulator.
[Public SDK method setup](https://github.com/ps3dev/PSL1GHT/blob/bc995bd131c0979335786cde7d0d91036bf44b61/ppu/librsx/commands_impl.h#L993-L1090).

31. **Local-only: run a real nonempty static TLS ELF.** An original
freestanding C guest using _Thread_local produced a nonempty PT_TLS when
linked by the pinned, unmodified PSL1GHT CRT and lv2.ld. Without opt-in the
translation still rejects that layout. With explicit --static-tls and OPD32,
an independent 64 KiB-bounded private block is copied for each PPU session:
the exact file-backed initializer, zero-filled .tbss and padding, and
PPC64 r13 at block+0x7000. A second ordinary ELF uses only .tbss (no file
template) and boots too. The host reads canaries, alternates two open
sessions, observes different copies after guest stores, and reopens one
session to prove reset. The independent Linux QEMU adapter executes the
same compiler object and compares four full 64-bit results across both
cases. Both input ELFs are byte-identical before and after translation.

`bash examples/test_psl1ght_tls.sh` reproduces both real linker profiles,
and rejects 32 malformed/profile-mismatch cases in total: duplicate or
non-readonly TLS, non-file-backed/executable initializer, bad alignment,
overflow, conflicting mapping, wrong ABI, and dynamic/interpreter headers.
Both x86-64 Linux and AArch64 Linux under QEMU ran the translated probes;
their 16-byte outputs in both profiles matched the independent PPC64 oracle
byte for byte. The actual iOS package script accepted both authored OPD32
ELFs with `HB_STATIC_TLS=1` through the translation stage and rejected
them without it. The next step requires Xcode; no Apple SDK object, IPA,
simulator, or device execution was verified for this local change.
This does not support a general TLS runtime or TCB, additional
PPU threads, dynamic relocations, TLS imports/PRX, arbitrary newlib startup,
nor Minecraft.

32. **Local-only: use a completed local color surface as a source texture.**
Two original PPU-drawn surfaces have independent pitches and offsets in the
64 KiB local aperture. The guest renders B, reads B as a texture in the next
drain and writes a patch of A, then flips A through the public GCM import.
A one-pixel scissored clear on B changes exactly one visible destination
texel on the next pass. No CPU copy or image injected by the host.
The exact same-state source/destination feedback case is deliberately
rejected; disjoint active rows sharing pitch gaps work.

`bash examples/test_psl1ght.sh` checks all 1,152 texels across eight
flips of the independently built PowerPC ELF and the guest's final result
(42). `bash ios/test-scene.sh` additionally checks 22 rejected batches
including source/destination aliasing and out-of-range source spans,
with unchanged guest memory and counters on failure. Local x86-64 Linux
verification only; no CI or iOS launch for this change. The previous
fixed-function and dimensional restrictions remain. Neither the guest
nor any of these frames is Minecraft.

The same unmodified eight-flip ELF was translated twice using the actual
scanout bridge, once for x86-64 Linux and once for statically linked
AArch64 Linux under QEMU user-mode. Both ran the complete guest and
checked all eight flips, and their final PPM files matched byte-for-byte.
Reproduce with `HB_SCANOUT_OUTPUT=/absolute/path/scanout.elf bash
examples/test_psl1ght.sh` and then `CC=<target-compiler-wrapper>
HB_RUNNER=<runner> HB_SCANOUT_PPM=<final.ppm> bash
examples/test_scanout_target.sh /absolute/path/scanout.elf`.
Omit HB_RUNNER to run natively. This test does not require an Apple SDK
and is not an iOS Simulator, device, IPA, or Metal execution.

33. **Local-only: verify the complete eight-flip sequence, not just its last
buffer.** Set `HB_SCANOUT_FRAMES` to a pre-existing output directory when
running `examples/test_scanout_target.sh` to save every guest-produced PPM
and its actual queue counters. The revised iOS Simulator harness holds the
current guest buffer until the next numbered marker. It checks 576 interior
samples per screenshot and per-flip PID, display and queue counters from
one run, including the very small change between the last two flips.

On x86-64 Linux and emulated AArch64 Linux, all eight independently
captured PPMs matched between hosts. `python3 -B
examples/check_scanout_capture.py /path/to/frames` verified every raw texel,
4,608 sampled pixels in **synthetic screenshot layouts**, real queue counters
and rejection of stale frames, stale counters and wrong execution-environment
labels. The raw last frame differs from the previous one at (7,3) only.
The iOS harness is prepared and its shell syntax was checked; these are
not actual screenshots of an iPhone Simulator, which needs macOS/Xcode.

34. **Local: integer count-leading-zero instructions.** The translator now
supports cntlzw/cntlzd, with and without the record bit, in portable C11.
It checks the chosen width even when all its bits are zero, handles source
and destination aliasing, preserves XER, and rejects a nonzero reserved
operand field. A real original C function compiled by Clang selected both
mnemonics and returned 42 natively translated and in QEMU PowerPC64.
`bash examples/test_word_rotate.sh clz` compares 272 exact (GPR, CR, XER)
triples to QEMU, including every possible leading-bit position, recordings,
nonrecording forms, high-word-only inputs, flagged and zero results. Both
the x86-64 Linux target and the AArch64 Linux target under QEMU matched
all cases. No broader special-register or retail compatibility is implied.

35. **Local: word/doubleword arithmetic right shifts.** Support sraw, srawi,
srad and sradi plus record forms: portable sign extension, CA and CR0.
The translator matched QEMU's 970 CPU for 672 exact GPR/CR/XER cases on
each of two Linux targets. Clang emitted all four forms in an original
C fixture. The commit predates the condition-register work below.

36. **Local: run condition-register-dependent branches in original
homebrew.** Implement eight one-bit CR logical operations, whole-field
mcrf and single-field mtocrf. Input bits are read before updating the
destination, so operands may alias. Reserved encodings still fail.
See [IBM PowerPC instruction reference](https://www.ibm.com/docs/vi/aix/7.1.0?topic=reference-appendix-f-powerpc-instructions).

An original C decision routine uses two comparisons, condition logic,
a field move and a branch; Clang generates a real mtocrf when restoring
its nonvolatile CR field. Two allowed cases and two rejected cases must
all route correctly to return 42. The same program works both with
ordinary ELFv2 entry and the pinned PSL1GHT CRT/linker (OPD32) with no
game inputs or private hooks. The exact latter ELF passes on x86-64
Linux and emulated AArch64 Linux. Run examples/test_ppu_reference.sh cr,
examples/test_word_rotate.sh cr and examples/test_psl1ght.sh. The
differential suite matched 408 exact whole-CR/branch/XER triples against
the QEMU PowerPC64 CPU on each target, and 43 unit tests passed.
No iOS build, device execution or retail frame is claimed.

37. **Local: ordinary homebrew reads a mixed-endian binary header.**
Implement the PowerPC indexed instructions lhbrx, lwbrx, sthbrx and
stwbrx. They use the same guest-memory bounds and write permissions as
existing loads/stores, take the low operand bits on stores, and do not
modify CR. The scope is 16 and 32 bits only.

Clang selects all four instructions from a normal C parser using byte
swaps. The original ELF with public PSL1GHT CRT and sys_fs stubs opens
a mounted test file, validates big-endian magic and little-endian fields
and edits two decoded fields in guest RAM without changing the file.
Correct and malformed byte order, short read, missing file, and reopening
the original all pass on x86-64 Linux and AArch64 Linux under QEMU.
The independent PPC64 QEMU reference matched 72 cases per architecture,
checking original loads, written neighboring bytes, a reload and full CR.
Additional tests cover permission failures, out-of-range spans and
reserved encodings. All 44 unit tests passed. Reproduce with
examples/test_ppu_reference.sh endian, examples/test_word_rotate.sh endian
and examples/test_psl1ght.sh. No commercial input or iOS run was used.

38. **Local: mounted palette, pad input and scanout from one original ELF.**
An unmodified public PSL1GHT CRT/linker/stub build joins sys_fs, sys_io and
cellGcmSys. The guest opens a little-endian palette, polls the native
bridge's pad report, draws a 2×2 marker via a queued local color clear and
flips the display buffer. Stick motion changes the position, Cross changes
the color and a repeated report retains both. Clang selected mulli for
coordinate math; it now handles a signed immediate and an ordinary r0
source with modulo-64-bit results.

Two interleaved sessions with different palettes and input timelines both
returned 42 and released all resources. Verified 1,728 exact visible
pixels in twelve public flips, queue counters, pitch guards, plus absent,
short and invalid asset behavior on x86-64 Linux and emulated ARM64 Linux.
Both ELF copies and the corresponding twelve raw PPMs matched between
the Linux hosts. All 45 unit tests plus host and graphics checks passed.
Run examples/test_psl1ght.sh with optional HB_MARKER_FRAMES (existing output
directory) and HB_MARKER_OUTPUT (original ELF). No physical touch, Apple
Metal rendering, iOS build, or Minecraft frame was verified.

39. **Local iOS preparation: use the same original marker ELF in the
application and Simulator harness.** A dedicated optional bundle mounts
the exact read-only palette. Metal and UIKit now share the portable
conversion of guest scanout into a BGRA drawable. The Simulator probe is
opt-in; it steps through six hard-coded samples from the same host input
helper as the Linux probe. It checks a screenshot on every yielded frame,
compares 576 interior samples per screenshot, requires same-process
queue/guest evidence and matching bundle provenance, and then verifies
guest exit 42. Default verification requires Metal; HB_MARKER_RENDERER=UIKit
selects the software canvas intentionally.

Verified without Apple tooling: repeated runs of the preparation entry
point produced identical translated C and palette. That exact C plus
the shared host-surface code ran on x86-64 and emulated ARM64 Linux;
the 12 raw guest frames match each other and the prior checkpoint, and
the Linux probe checks all expanded BGRA output byte by byte. The
screenshot checker accepted actual guest pixels in synthetic screen
layouts and rejected a stale release frame and mismatched proof data.
Host tests and 45 unit tests passed. No Apple binary, unsigned device IPA,
Simulator launch, physical touch, Metal draw, or Minecraft frame was
verified for this change.

40. **Local: observable completion of a homebrew software frame.**
Bind the public gcmResetFlipStatus and gcmGetFlipStatus imports. Follow
the public PSL1GHT rsxtest sample usage: resetting arms a nonzero pending
latch and a successfully published frame clears it. Querying does not
acknowledge or change the latch. A rejected slot, pending FIFO or unreadable
frame cannot acknowledge anything. The state belongs to one guest; resetting
does not invalidate its last active display buffer.
[Public PSL1GHT sample](https://github.com/ps3dev/PSL1GHT/blob/bc995bd131c0979335786cde7d0d91036bf44b61/samples/graphics/rsxtest/source/rsxutil.cpp#L174-L193)

The same input/color marker guest now proves twelve pending→completed
transitions across two interleaved sessions. The guest checks pending
before each flip and completed upon resume, while the native host checks
the number of resets and reads at every visible frame. All 1,728 pixels
matched on x86-64 Linux and emulated ARM64 Linux, including the old frame
checkpoints. Rejected and unreadable flip cases, sticky reads, graphics
regressions and 45 module tests passed. The optional iOS test consumes the
new proof counters and its source/palette preparation was verified locally.
No VBlank, physical scanout fence, completed Metal present, Apple binary,
iOS Simulator execution or Minecraft run is claimed. Hardware FIFO
wait-flip commands and timing are not in this bounded profile.

41. **Local: original PPU → SPU → PPU → color pipeline.**
An opt-in build of the native host runs a tiny authored PPC64 guest
containing an authored readable SPU ELF. It sends an aligned sixteen-byte
effective address to the SPU's mailbox. The SPU does one MFC GET,
transforms four words and does one MFC PUT. The PPU checks every returned
word and uses the first one as an actual clear color. No test substitutes
a host-provided result for the SPU interpreter.

The opt-in diagnostic adapter stages its one bounded GET/PUT pair, then
commits to guest RAM only after the expected STOP and mailbox reply. Bad
ELF, size, alignment or permissions, overlap, invalid or repeated DMA,
missing PUT, wrong reply/stop, late instruction fault, stall and budget
exhaustion cannot commit staged data. At most one diagnostic job per host
tick, with a fixed 256-instruction SPU budget. The default host does not
expose the operation. This is not LV2 SPU thread/group support, an SDK
libspurs implementation or a public guest ABI.

Examples/test_spu_job.sh verified 14 modes with four runs each on x86-64
Linux and AArch64 Linux under QEMU. Both original ELFs were identical
between hosts; default-host rejection, 45 unit tests and existing host and
SPU runtime tests passed. The optional iOS source-preparation path builds
the exact same fixtures without Apple tooling. Actual Apple build,
Simulator/device run and Minecraft remain unverified.

42. **Local public SPU group metadata lifecycle.**
Handle the published PSL1GHT syscall numbers 169/170/171/179/180
(initialize, create/destroy, set/get priority). This bounded process
profile reserves up to four normal group records, with at most six SPUs
per group and no raw SPUs. It validates the compact normal-group attributes,
optional bounded names and exact writable output, and never overwrites a
caller result or consumes a group slot when validation fails. Handles do
not alias destroyed records within a session; a second PPU session does
not see the other one's groups. Priority changes have no scheduling effect
because only metadata is implemented. [Public header](https://github.com/ps3dev/PSL1GHT/blob/bc995bd131c0979335786cde7d0d91036bf44b61/ppu/include/sys/spu.h#L724-L856).

Examples/test_spu_groups.sh compiles an original freestanding C program
using real SC instructions, the upstream PSL1GHT startup and OPD32 linker
layout. It verifies initialization, named/unnamed groups, priority,
invalid paths, capacity, stale handle rejection, and clean new sessions,
returning 42. The same ELF passes on x86-64 Linux and AArch64 Linux under
QEMU. The prior private PPU–SPU data fixture, host/SPU runtime tests and
45 module tests still pass. Thread creation, image import, group start/join,
SPURS, Apple execution and Minecraft remain outside this checkpoint.

43. **Local: public SPU image open and thread preparation.**
The PS3 LV2 image-open, info, and close requests (156, 155 and 158)
handle the dedicated read-only mount for plain original static SPU ELF.
The loader and image-preflight now share the same ELF inspector. A kernel
image descriptor carries a per-process opaque handle. The image owns a
bounded byte snapshot, reports aligned entry and COPY/BSS segment count,
and rejects foreign, truncated, absent or unsupported files. No host path
lookup, encryption, SELF or protected container support is involved.

The public thread-initialize call (172) validates a kernel image, normal
group/stable unused slot, bounded ordinary thread attributes, and four
64-bit arguments. It retains the private image bytes even if the caller
closes the image handle. Group destruction and PPU close release their
own references. User-mode segment tables, image import from memory,
thread start/join and general scheduling are not implemented here.
[Public PSL1GHT sysSpuImageOpen/sysSpuThreadInitialize declarations](https://github.com/ps3dev/PSL1GHT/blob/bc995bd131c0979335786cde7d0d91036bf44b61/ppu/include/sys/spu.h#L464-L512).

Run HB_GROUP_CASE=image bash examples/test_spu_groups.sh with the pinned
SDK fixture cache. The same authentic original PPU ELF passed on x86-64
Linux and emulated ARM64 Linux. Two coexisting contexts own independent
image bytes; one survives closing the other and a change to the source
bytes. The ordinary public-group test, previous private PPU/SPU execution,
SPU loader/CLI, host regression suite and 45 module tests also passed.
This checkpoint prepares a real original thread but does not execute it
through the public API. No Apple or Minecraft test was run.

44. **Local: standard SPU start, join, and thread exit status.**
The normal LV2 dispatcher now links the existing interpreter. Syscalls
173, 178 and 165 start fully prepared ordinary groups, collect the
all-threads-exited cause and group status, and read each thread's own
one-shot exit status. The bounded implementation runs members serially
with a fresh local store, the four ABI arguments in r3–r6, and at most
1024 SPU instructions per member. STOP 0x102 and a mailbox word are
required for thread exit. Group results publish only when every member
completes; an invalid instruction, a missing exit word or budget exhaustion
does not expose the other members' results. It does not attach guest DMA,
simulate concurrent execution or implement SPURS and group exit events.
[Public PSL1GHT SPU thread exit](https://github.com/ps3dev/PSL1GHT/blob/bc995bd131c0979335786cde7d0d91036bf44b61/spu/libsputhread/spu_thread_exit.c).

Run HB_GROUP_CASE=run bash examples/test_spu_groups.sh with the pinned SDK
cache. The same original PPC64 ELF opened ordinary SPU ELFs from its
mounted test assets; two real SPU threads summed independent argument
words, included a freshly zero-filled local-storage value and returned
42 and -11, with group cause 2 and status 0. Close-before-start, restart,
one-shot status, bad pointers, incomplete setup, timeout, invalid instruction,
missing mailbox and transactional failure tests passed on x86-64 Linux and
emulated ARM64 Linux. The earlier group/image diagnostics, private DMA
fixture, host/graphics and 45 module tests passed. Source is wired into
the iOS build graph, but no Apple build, Simulator/device launch or
Minecraft run was attempted.

45. **Local: standard SPU group launch now exchanges real guest bytes.**
The cooperative public group runner attaches MFC GET/PUT to a bounded
per-group staging window over ordinary guest RAM. Reads see earlier
staged writes in order, including overlapping replacements; executable
pages, missing ranges and read-only destinations are refused. A valid
group publishes prepared stores in order only when every member returns
an ordinary exit word. Failed groups publish no bytes, exit words or
reservation invalidations. This is an intentionally synchronous,
serial profile (16 KiB per transfer, 64 KiB staged PUTs, 128 KiB total,
32 staged writes), not asynchronous hardware DMA or SPURS.

Run HB_GROUP_CASE=dma bash examples/test_spu_groups.sh with the pinned
SDK cache. Two original SPU programs use only the public open/prepare/
start/join/status path. A 16-byte update followed by a 4-byte overlapping
update proves the second thread reads the first's staged result. The PPU
checks every output word, surrounding guards, both exit words and the
effect on its existing load reservation. A second success case GETs
from read-only data. Late error after PUT, bad destination, unmapped
source, misalignment, and excess staged writes all roll back the first
member's work and preserve the PPU reservation. The same original
PPC64 ELF passes on x86-64 Linux and AArch64 Linux under QEMU. Previous
start/image/diagnostic jobs, the host/SPU checks and 45 unit tests passed.
No Apple execution or Minecraft frame is claimed.

46. **Local: public SPU + DMA changes actual public GCM output.**
One original PPC64 ELF loads a mounted four-color asset, prepares two SPU
threads via the standard image/group syscalls, and submits the textured
triangles and display flip through public GCM imports. Run one SPU thread
per row: both write back into a pitched main-IO texture, adding different
color deltas. After initial palette loading the PPU reads back for checks
only; it never copies either encounter's SPU output into the texture.
The existing RSX software sampler reads the new bytes directly and the
guest publicly flips the resulting local framebuffer.

Checked the exact 432 visible pixels across three 16×9 frames (before,
after first run, after second run). Each transition changes all and only
the 32 intended pixels; pitch guards, public imports, SPU/RSX counters and
cleanup agree. Missing/short palette and missing/truncated worker produce
no frame. Both original ELFs and all native and emulated ARM64 Linux PPM
outputs match byte for byte. The earlier public DMA checks and 45 unit
tests also passed. Use examples/test_psl1ght.sh and optional
HB_SPU_TEXTURE_OUTPUT / HB_SPU_TEXTURE_FRAMES. This is genuine original
guest output through the Linux software-renderer bridge, not a Metal or
iPhone screenshot and not Minecraft.

47. **Local handoff for three SPU texture frames on iOS.**
`HB_SPU_TEXTURE_INPUT_DIR` adds a dedicated bundle for the original
two-ELF fixture from #46. Preparation checks the known original file sizes
and digests, statically translates the PPU guest, and bundles only its
four-color palette and SPU worker. The same bounded mount and frame-step
functions are used by the C probe and Apple host. The iOS simulator
runner expects three screenshots from one live app PID, with color
changes over exactly 32 guest texels per pass, and a fourth guest step
returning 42. It refuses to run on Linux. The independent local verifier
reads real PPM/BGRA outputs and additionally checks genuine guest output
on artificial phone canvases (not Simulator screenshots). See ios/README.md
for exact entry points and remaining Apple/device requirements.

48. **Local: SPU call and return instructions for ordinary homebrew.**
The bounded SPU runtime accepts `brsl`, `brasl` and the standard
no-interrupt forms of `bi` and `bisl`. Links hold the following PC in the
preferred word and zero the other words. Indirect branch addresses are
aligned and masked to local store. Aliased source/link registers read the
old target before writing the new link. Interrupt-changing forms remain
unsupported and leave the instruction and registers unchanged on rejection.
Encoding and behavior follow the [SPU ISA 1.2, pp. 176–181](https://arcb.csc.ncsu.edu/~mueller/cluster/ps3/SDK3.0/docs/arch/SPU_ISA_v1.2_27Jan2007_pub.pdf#page=176).

`runtime/cell/test.sh` checks boundary and rejection cases, then runs an
original SPU ELF through the standalone runner. The ELF returns across
three nested relative, absolute and indirect calls, reporting 42 and all
three expected return addresses. A short instruction budget must still
stop it before exit. This does not implement SPU interrupts or firmware.

49. **Local: byte masks and bit selection in the SPU interpreter.**
The `fsmbi` instruction expands each immediate bit into an all-zero or
all-one byte, in guest byte order. The four-register `selb` instruction
chooses each bit from RA (clear mask bit) or RB (set mask bit), even when
RT aliases a source. See [IBM SPU ISA 1.2](https://moss.csc.ncsu.edu/~mueller/cluster/ps3/SDK3.0/docs/arch/SPU_ISA_v1.2_27Jan2007_pub.pdf),
pp. 55 and 115.

`runtime/cell/test.sh` covers all 16 one-hot byte masks across the four
words, every destination alias, a partial-byte mask, and an original ELF
which emits two exact mailbox words before STOP. A short budget still
prevents STOP. No Apple or Minecraft execution is claimed.

50. **Local: four-register SPU byte shuffle.**
`shufb` takes each output byte from the concatenated RA/RB inputs or
inserts a constant (0x00, 0xff or 0x80), following the control byte in
RC and the [IBM SPU ISA 1.2, p. 116](https://moss.csc.ncsu.edu/~mueller/cluster/ps3/SDK3.0/docs/arch/SPU_ISA_v1.2_27Jan2007_pub.pdf).
The implementation commits the result after all reads, including when
the destination aliases an input. The Cell suite checks every control
byte in each of the 16 positions under all three destination aliases
and a separate destination. It also runs an original SPU ELF with two
successive shuffles and checks two mailbox words and budget exhaustion.
This checkpoint does not establish Apple or Minecraft execution.

51. **Local: generate controls for ordinary SPU scalar stores.**
The eight displacement/indexed insertion instructions generate shufb
controls for a byte, halfword, word or doubleword in a local quadword.
They align the position within the 16-byte container and do not access
memory themselves. See [IBM SPU ISA 1.2, pp. 40–47 and Appendix B](https://moss.csc.ncsu.edu/~mueller/cluster/ps3/SDK3.0/docs/arch/SPU_ISA_v1.2_27Jan2007_pub.pdf).
An original SPU ELF exercises read/modify/write sequences, including an
unaligned indexed operand and a negative displacement. The runner checks
all eight resulting mailbox words, including the unchanged neighboring
bytes. The Cell suite also tests each form across every encoded offset,
with address wrap and register aliasing. Apple and Minecraft execution
remain unverified.

52. **Local integration: a compiled PPU guest drives SPU scalar insertion.**
The original C PPU guest compiled and linked with the pinned public
PSL1GHT fixture now runs two ordinary SPU ELF workers via LV2. The first
worker updates a guest quadword through DMA. The second reads the staged
quadword, replaces a byte, halfword and word through insertion controls
and `shufb`, then writes the full quadword back. The PPU checks each
result word, its surrounding guards, the original thread's modeled
exit result and the second thread's result. A late SPU fault after staging
the inserted bytes must leave guest memory and its reservation unchanged.
Run `HB_GROUP_CASE=dma bash examples/test_spu_groups.sh` with the pinned
SDK cache. This change does not verify iOS or retail game execution.

53. **Local: ordinary SPU DMA ordering commands in the cooperative queue.**
Plain transfers and GETB/GETF/PUTB/PUTF use the same checked memory path.
Barrier, mfceieio and mfcsync are accepted with a valid tag, without data
access, early staging publication or a tag-status reply. The queue is
synchronous, not a proxy/SPU concurrency model. The compiled PPU test
runs barrier GET, fenced PUT, all three ordering commands and verifies
the resulting tag snapshot. Its fault case still unwinds the entire
group. The Cell suite covers the remaining GET/PUT variants, rejected
addresses and tags, and snapshots unaffected by ordering commands.
See [IBM's MFC commands guide](https://arcm.csc.ncsu.edu/~mueller/cluster/ps3/SDK3.0/docs/accessibility/sdkpt/cbet_3mfccomms.html).

54. **Local: SPU GET list DMA with all-or-nothing local writes.**
The synchronous runtime supports non-stalling GETL/GETLB/GETLF starting
at a quadword-aligned local destination. It checks descriptor sizes and
alignment, refuses self-overlap and maintains offsets for short items.
Every input is copied before the next span is resolved, so reuse of the
host read scratch is safe. A rejected later read leaves the local store
unchanged; the public LV2 group continues to roll back its staged PPU
writes. See [Cell Broadband Engine Architecture 1.02, §§7.4–7.5](https://www.cresco.enea.it/LA1/cresco_sp14_ylichron/CBE-docs/CBEA_v1.02_11Oct2007_pub.pdf).
The compiled PPU fixture runs an original SPU gather from staged guest
data and a separate guarded word, then checks the short result's offset
and the final transaction. An unmapped second span is tested separately.
PUT lists, stall events and asynchronous timing remain unimplemented.

55. **Local: synchronous SPU PUT lists with checked destinations.**
PUTL/PUTLB/PUTLF use the same descriptor and alignment checks as GET
lists. They require an all-or-nothing host write callback rather than
resolving and publishing one destination at a time. The immediate PPU
adapter validates all guest mappings before copying. The public LV2 group
adapter additionally bounds the write count and total bytes before staging
the ordered writes; publication still occurs only on group success.
The Cell suite and original compiled PPU fixture test overlapping writes,
short local offsets, preservation of unrelated data and existing
reservations after a denied late destination or a fault after staging a
valid list. See [Cell Broadband Engine
Architecture 1.02, §§7.4 and 7.6](https://www.cresco.enea.it/LA1/cresco_sp14_ylichron/CBE-docs/CBEA_v1.02_11Oct2007_pub.pdf).
The private fixed-window job still has no PUT-list callback. Stall events
and asynchronous timing are not implemented; Apple and game execution
remain unverified.

56. **Local: SPU absolute, PC-relative and indexed quadword access.**
The portable interpreter accepts `lqa/stqa`, `lqr/stqr` and `lqx/stqx`,
sharing the existing displacement-form byte-order and local-store bounds
behavior. Relative forms use the current instruction address; indexes
are read before an aliased destination changes. The Cell suite tests
alignment, negative relative offsets, wraparound, register aliases and
untouched neighboring bytes. An original ELF combines all six commands,
and the compiled LV2 DMA fixture's SPU image loads a PC-relative vector
constant and stores it at an absolute address before its scatter list.
See [IBM SPU ISA 1.2, pp. 33–39](https://arcb.csc.ncsu.edu/~mueller/cluster/ps3/SDK3.0/docs/arch/SPU_ISA_v1.2_27Jan2007_pub.pdf).
List-stall handling still needs a resumable command/event queue; the
current group model does not publish a partial transaction at a stall.

57. **Local: basic SPU event channels for mailbox and DMA tag status.**
The interpreter latches pending bits even while masked and implements a
separate single-entry event status count. A read against a clear count
blocks cooperatively without advancing the PC. Read and acknowledge
remain distinct; firmware interrupts and DMA list-stall events do not
run. The original SPU fixture observes mailbox and tag events and the
compiled PPU DMA test waits on a tag event before reading the tag reply.
The Cell suite covers masked arrival, re-arming, acknowledgement of
multiple events and absence of a new edge while the source stays ready.

58. **Local: cooperative pause and acknowledgement of one SPU GET list.**
The public LV2 worker opts into one validated, snapshotted GET list at a
time. A non-final stall-marked element becomes visible in local store
before the list reports its event and tag status. Acknowledgement resumes
only the stalled tag. The tag is outstanding while paused, and a STOP
with an unfinished command or a later read fault discards the worker and
the whole staged PPU transaction. The Cell suite checks repeated pauses,
incorrect acknowledgements, a pending tag query, and an ignored final
stall. The compiled PPU test covers valid pause/resume and both group
rollback paths. Parallel queues and PUT list pauses remain unimplemented.

59. **Local: transactional SPU PUT list pause and editable unread descriptors.**
The bounded public LV2 group runner now stages a PUT segment before
reporting its stall. Neither direction prefetches past that boundary:
guest edits and zero-size skips in later descriptors take effect on
acknowledgment. A denied resumed segment stages no additional bytes.
The Cell suite verifies all three PUT variants, ordered overlaps,
continued tag exclusion and unchanged live PPU bytes and reservations
until commit. The compiled PPU fixture updates the second PUT descriptor
while paused and checks rollback for a bad destination or an early STOP.
The immediate PPU adapter still rejects PUT pauses. Parallel commands and
hardware visibility are not modeled.

60. **Local: a stalled PUT list changes the right half of a rendered texture.**
The original public-GCM texture fixture now updates its first color before
the stall, checks the stall event and incomplete tag, then enables the
second color write before acknowledging the tag. The complete group
transaction feeds a real 16×9 software-GCM scanout. Both columns change
(32 pixels in each update); the no-edit control keeps the right column
unchanged (16 pixels). Native Linux and ARM64/QEMU checks compare all three
frames and the original ELFs byte for byte. The iOS preparation profile
pins the replacement SPU worker and runs the same BGRA conversion locally;
Apple execution and Minecraft remain untested.

61. **Local: seek within a mounted read-only homebrew asset.**
The standard `sysFsLseek` import now binds to LV2 call 818. Each open
handle has an independent signed-range cursor. Guests can seek relative
to the start, current position or end, and can read EOF after a seek
beyond the asset. Failures do not update the cursor or result slot.
An original compiled PSL1GHT guest seeks to an indexed word in two
different mounted assets; the Cell tests also check negative and overflowing
seeks, closed handles and a result crossing a mapped boundary. No host
filesystem access is added.

62. **Local: query standard file metadata without changing the read cursor.**
The public `sysFsFstat` import binds to LV2 call 809 and returns a
packed 52-byte big-endian record describing one immutable mounted asset.
The original compiled PSL1GHT fixture checks the length against seek-to-end
and reads a word from the same cursor after fstat. The Cell tests also check
exact field offsets and surrounding bytes, closed handles, atomic failure
for read-only or short result buffers, and preserved reservations on denial.
The size comes from the mounted buffer; other fields are synthetic and no
host metadata is read.

63. **Local: read metadata by path before opening a homebrew resource.**
The public `sysFsStat` import binds to LV2 call 808. It resolves exact
mounted paths and shares the checked 52-byte serializer with fstat,
without allocating a handle. The compiled original guest compares stat
before open with fstat and seek-to-end after open, then reads the expected
word at its unchanged cursor. The Cell suite checks empty assets, full
handle tables, missing or malformed paths, and unchanged output and
reservation after denied lookups. No host filesystem is involved.

64. **Local: discover mounted resources by listing the virtual root.**
The upstream PSL1GHT directory imports use LV2 805–807 and enumerate
only the flat `/app_home` mount. The dispatcher produces real CellFsDirent
records in mount order, shares the bounded handle table, and keeps
per-directory cursors independent. Both destination buffers and the cursor
stay unchanged if a call fails. The original compiled guest enumerates
the mounted files and distinguishes a missing asset; Cell tests cover
independent cursors, EOF, denied paths, bad output spans and closed
handles. No host enumeration or unverified positioned-read ABI is added.

65. **Local: load indexed resources from virtual mounted subdirectories.**
Canonical mounted paths now imply directories. Stat and opendir agree on
which directories exist; readdir emits each immediate child once, including
typed subdirectories, without host filesystem access. Tests cover shared
prefixes, file/directory conflicts, nonexistent directories, duplicate
slashes, traversal spellings and refusal to traverse a plain file.
The compiled resource loader scopes its listing to `/app_home/packs/ui`
and reads the payload offset from a mounted index. Two distinct offsets,
a short payload, an invalid index and a missing file are tested.

66. **Local: an indexed resource pack selects visible homebrew textures.**
The original PPU texture guest reads a two-record table from a mounted
pack and seeks to two separated palettes. Across three real GCM software
scanouts it shows the first palette, updates it through the stalled SPU
PUT list, then switches to the second palette and runs the same update.
Swapping the offsets alone reverses the palettes. Bad headers, out-of-bounds
or overlapping records, truncation and invalid colors fail before scanout.
The tested iOS preparation profile pins the guest, worker and pack and
produces the same BGRA frames locally; neither Xcode nor an Apple device
was used.

67. **Local: textured alpha cutouts in the shared software GCM scanout.**
The bounded local TEX0 path accepts one explicit NV4097 alpha enable,
comparison and reference per draw. Rejected texels do not modify the
render target; accepted texels preserve the source ARGB value. Samples
and writes are counted separately. The original public-PSL1GHT guest
checks the eight comparisons and disabled state using alpha values
0, 127, 128 and 255. A negative fixture is rejected before the flip.
This is not blending, and neither iOS execution nor retail graphics were
tested.

68. **Local: prepare the nine-frame alpha probe for native iOS verification.**
The dedicated profile pins the original alpha ELF and uses the production
AOT builder. A shared step controller holds each of nine public scanouts
and verifies guest completion. It exports exact ARGB and presents an
opaque RGB preview so display composition cannot falsely reproduce alpha
cutouts. Portable x86‑64/ARM64-QEMU verification is separate from the
Simulator script and the physical-iPhone evidence workflow. Only the
portable path was run here; native build, signing and Apple execution
still need the appropriate hardware and tools.

69. **Local: public PPU mailbox resumes a staged two-SPU DMA chain.**
An original PPC64 guest starts a normal group, sends an effective address
and release word via LV2 190, and queues four words for the second worker.
The second SPU reads the first worker's staged PUT, performs its own update,
and publishes both writes only after valid exits. The baseline stops at
the previously unhandled syscall; the new fixture checks all output lanes
and guard words, FIFO saturation, rollback after the second PUT, the PPU
reservation, and the unchanged aggregate instruction budget across waits.
The single-owner profile does not model interrupt-driven scheduling or
concurrent groups. No Apple or game executable was used for this change.

70. **Local: mailbox rollback and commit feed the native iOS texture profile.**
The original graphics guest sends both row addresses and release commands
through public LV2 mailbox calls. It draws its original palette, exercises
a late rejected release without changing a single visible pixel, then
submits a good release that changes all 32 textured pixels. Both hosts
run the exact C staged by the iOS packager. An independent reference
checks all 432 visible pixels and the BGRA conversion, with explicit
rejection of wrong-profile and altered assets. The prepared Apple
Simulator script checks installed identity and capture evidence; no new
Simulator run, physical iPhone or commercial game was tested.

71. **Local: an original PPU program submits actual CellAudio stereo PCM.**
Seven stock library imports bind from the pinned public PSL1GHT stub
table. A bounded stereo port mixes guest big-endian float samples into one
256-frame host block. The portable host checks each interleaved input and
both planar output channels, volume and clipping. Invalid buffers change
nothing, and a late guest fault publishes no PCM. Both local architectures
produce identical captures. The iOS route uses a separate AVAudioEngine
player and keeps the legacy cue; playback has not been verified in Xcode,
Simulator or on hardware. Shared ring buffers and continuous scheduling
are not modeled.

72. **Local: real sys_io pad metadata and connection-aware guest input.**
Bind the public PadInfo2 import in an original compiled PPC64 homebrew.
On Linux x86-64 and ARM64/QEMU, the same ELF returned nine exact guest
states for an absent port, connect, press, hold, release, another press,
unplug while held, a quiet unplugged frame and reconnect. The output
includes both normalized sticks and the one-shot assignment flag.
Invalid output cannot consume the flag; a reconnect invalidates the
old held report even without a poll in between. The iOS host has a
separate GameController route, but no Apple or physical input test ran.

73. **Local: one guest combines pad-driven stereo cues with actual GCM scanout.**
The same original PPC64 ELF polls public pad state, synthesizes either
of two unequal-channel short cues and draws a live input marker. A public
flip publishes the guest framebuffer and any PCM together. A hold does
not repeat a cue. Unplug while held removes the marker and publishes no
PCM, and reconnecting while still held requires a release before a new
press. x86-64 and ARM64/QEMU deliver identical 10 frames and three stereo
blocks. The independent oracle rejects altered pixels, an extra held cue
and reversed channels. This checkpoint does not claim Apple playback.

74. **Local: two independent Apple Simulator proofs are wired after compiler tests.**
The Linux producer uses pinned Debian clang and PowerPC binutils, verifies
the original mailbox and pad A/V inputs through the real preparation
path, and uploads them separately on a future approved run. The two
Apple jobs download their own input, verify installed identity and retain
separate screenshot and process evidence. The pad A/V job also verifies
native app-generated PCM and distinguishes scheduling from audible output.
Only the Linux producer and offline checks ran here; no Apple, GitHub
Actions or physical device was used for this checkpoint.

75. **Local: save/relaunch in one original homebrew slot.**
- Original public `sys_fs` fixture writes a bounded record with a seek-created
  zero gap; independently launched hosts restore counts 1 and 2 from the same
  private host file. ARM64/QEMU and x86-64 recover the identical 16 bytes.
- A staged write held across a frame followed by a guest fault preserves the
  previous file. Redirection through a host symbolic link is refused.
- The dedicated Apple profile uses app-private Application Support. Linux
  verifies preparation and persistence, not Apple installation, phone
  gameplay, the PS3 savedata library or Minecraft world saves.

76. **Local integration: lock scene input ownership and schedule save relaunch.**
The scene probe now takes exclusive ownership of synthetic camera input from
the bootstrap frame through both expected public pad axes (13 and 242).
The screenshot reference and tolerance are unchanged. A separate Apple job
builds the original Linux-checked save ELF and requires real process
termination and restore over five launches (0, 1, 1, 2, 2), with distinct
PIDs and byte verification in one installed container. This checkpoint
prepares the two Apple proofs; they still require a real Simulator run.
