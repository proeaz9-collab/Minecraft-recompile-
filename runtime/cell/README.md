# Minimal Cell runtime for homebrew
Run `sh runtime/cell/test.sh` from the project root. The core is standard C11, no JIT or platform dependencies. This directory is not a PS3 firmware or a complete Cell library.

## SPU
Allocate a `Spu` on the heap or in static storage. Call `spu_reset`, then `spu_load` for your own big-endian raw SPU instructions and data. Set the public `pc` to the aligned entry address if it is not zero. `spu_run(s, n)` grants at most n instructions before yielding. For a plain executable rather than raw instruction bytes, see the separate SPU ELF loader below. The standalone interpreter does not schedule threads; the PPU-side LV2 group adapter is described below.

Implemented: 128 × 128-bit registers; preferred scalar slot (word 0); 256 KiB byte-addressable local store; big-endian fetch and quadword transfers; aligned/wrapped architectural local-store addresses; explicit mailbox backpressure. Mnemonics: **stop, lnop, nop, il, ilhu, iohl, a, ai, sf, and, or, xor, ceq, lqd, stqd, brz, brnz, br, rdch, wrch, rchcnt**. No floating point, byte shuffles, interrupts, signal channels or full SPU ISA. Instructions outside the subset return an error instead of silently succeeding.

For IN mailbox channel 29, `spu_send` queues up to four host words. For OUT channel 28, `spu_receive` removes one guest word. Waiting operations leave the PC in place; resume after the host services the queue. Host and guest use a cooperative, single-threaded schedule. Register words are numeric host integers; data and instruction memory are big-endian bytes.

Event channels 0/1/2/11 implement status, write-mask, acknowledge and
read-mask for the inbound mailbox (0x10), DMA tag-status update (0x01)
and opt-in GET list stall (0x02).
Pending bits are sticky even while masked. The event count is a separate
single-entry latch, consumed by a status read; reading the underlying
mailbox or tag status does not acknowledge a pending event. An empty
event read returns `SPU_WAIT_EVENT` at the same instruction. This is not
a guest interrupt controller or an asynchronous SPU group scheduler, and
other masked sources do not signal. See [Cell Broadband Engine
Architecture 1.02, §§9.11–9.12](https://www.cresco.enea.it/LA1/cresco_sp14_ylichron/CBE-docs/CBEA_v1.02_11Oct2007_pub.pdf).

The tests include a fixed instruction-byte stream (inbound number minus one sent twice), FIFO wrap, stalled restart, 128-bit moves, lane-wise integer comparisons and overflow, PC wrap, negative branch offsets, execution budget, malformed input, and unsupported channels/opcodes.

## Run a readable SPU ELF file

Build the portable command-line host from the project root:
```sh
cc -std=c11 -O2 runtime/cell/spu.c runtime/cell/spu_elf.c runtime/cell/spu_run.c -o spu-run
./spu-run sample.elf 10000 43
```

The optional integer budget and up to four optional trailing inbound mailbox words can be decimal or `0x` hex. The runner prints outbound mailbox words and the SPU stop code. It expects a freely readable **ELF32 big-endian ET_EXEC for EM_SPU**, not a PPU ELF or packaged executable. It never allocates executable host memory and stops at unsupported guest instructions, a blocked mailbox, or a spent budget. Its CLI caps the input at 4 MiB and does not mount PPU memory.

For embedding, `spu_load_elf` checks the header, nonoverlapping PT_LOAD regions and the aligned, file-backed executable entry before replacing any SPU state. It initializes zero-fill and the minimal stack described in [SPU ABI §2.5.1](https://ps3linux.net/ps3-filez/cellsdk-docs/3.1/standards/SPU_ABI-Specification_1.9.pdf). Bind MFC memory after loading. No ELF overlay, dynamic linking, imports, relocation processing, host argv or runtime startup library. This is an interpreter for the same subset listed above, not a complete SPU execution environment.

## Synchronous MFC DMA

The SPU supports GET (0x40; effective memory to local store) and PUT (0x20; local store to effective memory), including their barrier and fence variants. Guest programs stage arguments with `wrch` to LSA/EAH/EAL/Size/TagID channels 16–20, then write the command to channel 21. It checks the complete aligned local-store and effective-address range before copying. Accepted sizes: 1, 2, 4, 8, or a positive multiple of 16 through 16 KiB. Sub-quadword transfers must also share the same low four address bits; transfers that straddle the local-store edge are not wrapped.

Bind the guest memory before running: `spu_attach_ppu(spu, &ppu)` resolves DMA against a single mapped PPU span (read for GET, write for PUT). The current PPU map covers a 32-bit address space; `spu_attach_dma` allows a trusted embedding host to provide a checked span resolver with a full 64-bit EA. The SPU never treats an EA as a host pointer. The map and resolver must stay valid for the cooperative run; no concurrent remapping. Reset clears the binding. Malformed or unmapped transfers return `SPU_BAD_DMA`; unsupported commands return `SPU_UNSUPPORTED_DMA`. Neither advances PC or writes any destination byte from the failing command or failing resumed segment.

Channels 12 and 22 read/write the tag mask. Channel 23 accepts immediate (0), any (1), or all (2) update requests. A snapshot on channel 24 contains the completed selected tags, excluding any in-flight paused list tag. With no bits selected, any waits for a nonempty mask; immediate and all publish zero. A tag-stat read consumes the snapshot or returns `SPU_WAIT_TAG` without advancing PC. Channel counts are available via `rchcnt`.

The bounded public LV2 group runner uses this engine with transactional DMA staging. Ordinary transfers are ordered and complete before the issuing instruction returns. The standalone barrier, mfceieio and mfcsync commands only validate their tag when no list is paused; they do not transfer bytes, publish group staging early or produce tag-status snapshots. No cross-device ordering beyond the cooperative profile is modeled. Zero-byte standalone transfers, command classes, asynchronous queue timing, reservation atomics, MMIO, interrupts and real processor scheduling remain unsupported. See [IBM's MFC commands guide](https://arcm.csc.ncsu.edu/~mueller/cluster/ps3/SDK3.0/docs/accessibility/sdkpt/cbet_3mfccomms.html).

GETL/GETLB/GETLF and PUTL/PUTLB/PUTLF use an 8-byte-aligned local list (8 bytes per transfer, up to 16 KiB of descriptors). The common effective high word comes from EAH. The profile requires a quadword-aligned starting local address, preserves gaps for short elements by matching their effective low address bits, and refuses overlap between the local data area and its descriptor table. Non-stalling GET lists stage every requested byte before updating local store. PUT lists require a host callback that validates all destinations before writing in list order. The immediate PPU adapter and public LV2 group staging implement that callback; the private fixed-window job does not.

The bounded LV2 group runner opts into one in-flight GET or PUT list per worker. Each segment ends after the next stall-marked element or the last element (whose stall flag is ignored). The interpreter validates and transfers the segment before raising the list-stall event (0x02); it does not inspect later descriptors until the guest writes the matching tag ID to channel 26. The guest can edit unread entries or skip one by setting its size to zero without moving the local cursor. Channel 25 consumes the stall notification separately; the tag remains incomplete until the whole list finishes.

GET segments update local store. PUT segments add ordered writes to the private LV2 group DMA overlay, not directly to PPU memory. The immediate PPU adapter does not opt into PUT stalls. A resumed fault or STOP with unfinished DMA rejects the whole group; no staged bytes, reservation invalidation or exit state reach the PPU. The interpreter does not run a second command during the pause or schedule another worker to run alongside it. This is a transactional homebrew model, not hardware visibility or full asynchronous scheduling. See [Cell Broadband Engine Architecture 1.02, §§7.4 and 9.3](https://www.cresco.enea.it/LA1/cresco_sp14_ylichron/CBE-docs/CBEA_v1.02_11Oct2007_pub.pdf).

## PPU-to-SPU mailbox for normal groups

[PSL1GHT's `sysSpuThreadWriteMb`](https://github.com/ps3dev/PSL1GHT/blob/bc995bd131c0979335786cde7d0d91036bf44b61/ppu/include/sys/spu.h)
uses LV2 syscall 190. The PPU can start a normal group, write a 32-bit
word to the enabled worker and resume its blocked `rdch` from the same
PC. A later worker has a four-word FIFO until it is scheduled. The profile
returns `EAGAIN` when that FIFO is full, rather than simulating
[hardware overrun](https://arcm.csc.ncsu.edu/~mueller/cluster/ps3/SDK3.0/docs/accessibility/sdkpt/cbet_3mailb.html).
Writes before start and to already-exited members return `ESTAT`.

Only one group can be resident per PPU, with a single SPU running at a
time. While a group is parked, start/destroy of that group, joins and
freeing LV2 heap mappings return `EBUSY` rather than blocking the sole PPE.
Normal PPU reads and writes can continue. The original instruction
budget, registers, local store and unpublished DMA writes survive the
wait. A fault or exhausted budget is reported by the callback that
resumes the worker and discards the entire group. The last successful
worker publishes staged writes and exit words together. Closing the
session discards a parked worker. Interrupts, general event waits, concurrent
groups and exact LV2 scheduling/error timing are not modeled.

Check the original compiled PPU fixture and its three clear SPU ELFs with
`HB_GROUP_CASE=mailbox bash examples/test_spu_groups.sh` and the pinned
`HB_PSL1GHT_CACHE`. The fixture verifies FIFO order, startup and error
states, chained GET/PUT, no intermediate publication, rollback and
reservation preservation, budget across two waits, and closing a resident
session. It does not run on Apple or physical Cell hardware.

## LV2 query profile
`cell_lv2_call(syscall_no, gpr)` accepts synthetic single-process homebrew queries: getpid (1, returns virtual PID 1), getppid (18, no parent), and timebase frequency (147, 79,800,000 ticks/sec). Returns 0 when handled, storing the result in guest r3; unknown syscall numbers return 1 to the host without modifying any register. The PPU AOT host can pass `ppu_lv2_dispatch` (see `ppu_lv2.h`) as its syscall callback; it reads the ID from guest r11 and reports `PPU_SYSCALL` on unknown calls. There is no live clock/process scheduler, host filesystem, PRX resolver, or retail sysmodule implementation.

Architecture references: [IBM SPU ISA](https://arcb.csc.ncsu.edu/~mueller/cluster/ps3/SDK3.0/docs/arch/SPU_ISA_v1.2_27Jan2007_pub.pdf), [GNU assembler opcode identifiers](https://gnu.googlesource.com/binutils-gdb/+/refs/heads/master/include/opcode/spu-insns.h), and [LV2 syscall numbering](https://github.com/RPCS3/rpcs3/blob/master/rpcs3/Emu/Cell/lv2/lv2.cpp). Fixtures and implementation are original.

## CellPad normal-mode report encoder

An embedding host can supply a six-byte physical or synthetic sample to `hb_cell_pad_poll` and receive a 132-byte big-endian [CellPadData](https://github.com/ps3dev/PSL1GHT/blob/master/ppu/include/io/pad.h) record. Its `len` is 8 on first connection or change, and 0 for unchanged samples. The tests verify report bytes, disconnect/reconnect, buffer bounds and change detection.
The AOT host binds public normal-mode pad imports, including
[`ioPadGetInfo2`](https://github.com/ps3dev/PSL1GHT/blob/bc995bd131c0979335786cde7d0d91036bf44b61/ppu/include/io/pad.h).
It returns 124 big-endian bytes with seven status/settings/capability/type
slots, only port zero active, and a one-shot assignment-change bit on
either connection transition. A bad write cannot consume it.
An unplug discards the cached report even if the guest does not poll.
Pressure, sensors, vibration and additional active ports are not implemented.

### User-memory ABI (default-container homebrew profile)

The PPU dispatcher accepts stock syscall numbers 348 (allocate), 349 (free) and
352 (query user memory). Allocation returns a big-endian 32-bit effective address
through r5; r3 carries the signed status. Flags 0x200 and 0x400 select 64 KiB
and 1 MiB pages; 0 defaults to 1 MiB. Query writes total and available bytes
as two consecutive big-endian 32-bit fields. The profile gives each PPU run a
32 MiB budget and uses first fit in the virtual range [0x10000000, 0x20000000).
ELF mappings are never replaced or freed. Allocated pages are non-executable.
The memory budget counts these allocations only; region table or virtual space
limits can also prevent allocation. Free requires an exact live allocation base.
Nothing persists once the guest run ends. Containers, mmapper and shared memory
are not implemented. This is not a full PS3 memory layout.

ABI references: [PSL1GHT memory wrappers](https://github.com/ps3dev/PSL1GHT/blob/master/ppu/include/sys/memory.h),
[RPCS3 syscall table](https://github.com/RPCS3/rpcs3/blob/master/rpcs3/Emu/Cell/lv2/lv2.cpp)
and [public guest error codes](https://github.com/RPCS3/rpcs3/blob/master/rpcs3/Emu/Cell/ErrorCodes.h).

### Stock-numbered read-only asset calls

A host may mount up to 16 immutable byte buffers, each at most 1 MiB, at
canonical paths under `/app_home/`. Hosts must retain names and bytes.
Directories are inferred only from those paths; no empty subdirectory is
created. Duplicate files, regular file/directory conflicts, empty path
components and dot or dot-dot components are rejected at mount.
The PPU dispatcher accepts an optional `CellFs *` as its context. Calls
801/802/804/808/809/818 implement the read-only open/read/close/stat/fstat/seek signatures visible
in the [PSL1GHT file wrappers](https://github.com/ps3dev/PSL1GHT/blob/master/ppu/include/sys/file.h).
There are eight independent file or directory handles per guest machine.
File reads return a
64-bit big-endian count, including zero at EOF; a call copies at most 64 KiB.
A transfer must fit a single writable guest region and must not overlap its
count pointer. A rejected transfer does not advance the cursor. Seek uses a
signed 64-bit displacement from the start, current cursor or end of the
asset, and returns the position through a writable big-endian 64-bit slot.
Positions beyond EOF are allowed without changing the file; subsequent reads
return zero. A negative or overflowing position, invalid origin, closed
handle or bad result slot leaves the old cursor and guest output unchanged.
Stat by exact mounted path and fstat on a live handle return the same
packed 52-byte big-endian [sysFSStat record](https://github.com/ps3dev/PSL1GHT/blob/master/ppu/include/lv2/sysfs.h).
Neither opens a descriptor or modifies its cursor; stat works even when
all handles are in use. The record describes a regular
read-only file with the mounted asset length, synthetic zero owner and
timestamps, and a virtual 4096-byte preferred block size. It does not
query host metadata or partly write a denied result. Unmounted names,
alternate spellings and relative traversal are not resolved.
Calls 805–807 enumerate `/app_home` and its inferred directories (with or
without one trailing slash). Each open cursor walks the immediate children
in mount order, without repeating a directory whose prefix appears in
several mounts. It produces one 258-byte CellFsDirent (type, name length,
NUL-terminated basename and zero padding), with a big-endian count of
258 bytes or zero at EOF. Invalid or overlapping output buffers leave both
outputs and the cursor unchanged. Stat and fstat describe these directories
as read-only, using the same lookup rules as opendir. A trailing slash on
a file or a path continuing through a file is not a directory. Synthetic
dot entries, writes, device mounts and resolution to host paths are not
implemented. File open supports only flag
zero and no auxiliary arguments. Closing/resetting a
session drops handles but preserves its host-provided mount definitions.

An opt-in host may attach a single bounded save slot alongside the immutable
mounts. The public `sysFsWrite` import dispatches to LV2 803; only the exact
save path and one descriptor may write. The slot supports read, write,
seek, stat/fstat, create/exclusive create and truncation, but not directory
mutation or arbitrary paths. Uncommitted bytes are abandoned on faults or
session reset. See [the iOS save/relaunch probe](../../ios/README.md#original-homebrew-saverelaunch-probe).
