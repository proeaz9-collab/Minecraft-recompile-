# Minimal Cell runtime for homebrew
Run `sh runtime/cell/test.sh` from the project root. The core is standard C11, no JIT or platform dependencies. This directory is not a PS3 firmware or a complete Cell library.

## SPU
Allocate a `Spu` on the heap or in static storage. Call `spu_reset`, then `spu_load` for your own big-endian raw SPU instructions and data. Set the public `pc` to the aligned entry address if it is not zero. `spu_run(s, n)` grants at most n instructions before yielding. This loader is **not** an SPU ELF linker; the embedding host must arrange the local-store image. No PPU-side thread manager is implemented here.

Implemented: 128 × 128-bit registers; preferred scalar slot (word 0); 256 KiB byte-addressable local store; big-endian fetch and quadword transfers; aligned/wrapped architectural local-store addresses; explicit mailbox backpressure. Mnemonics: **stop, lnop, nop, il, ilhu, iohl, a, ai, sf, and, or, xor, ceq, lqd, stqd, brz, brnz, br, rdch, wrch, rchcnt**. No floating point, byte shuffles, interrupts, signal channels, MFC/DMA or full SPU ISA. Instructions outside the subset return an error instead of silently succeeding.

For IN mailbox channel 29, `spu_send` queues up to four host words. For OUT channel 28, `spu_receive` removes one guest word. Waiting operations leave the PC in place; resume after the host services the queue. Host and guest use a cooperative, single-threaded schedule. Register words are numeric host integers; data and instruction memory are big-endian bytes.

The tests include a fixed instruction-byte stream (inbound number minus one sent twice), FIFO wrap, stalled restart, 128-bit moves, lane-wise integer comparisons and overflow, PC wrap, negative branch offsets, execution budget, malformed input, and unsupported channels/opcodes.

## LV2 query profile
`cell_lv2_call(syscall_no, gpr)` accepts synthetic single-process homebrew queries: getpid (1, returns virtual PID 1), getppid (18, no parent), and timebase frequency (147, 79,800,000 ticks/sec). Returns 0 when handled, storing the result in guest r3; unknown syscall numbers return 1 to the host without modifying any register. The PPU AOT host can pass `ppu_lv2_dispatch` (see `ppu_lv2.h`) as its syscall callback; it reads the ID from guest r11 and reports `PPU_SYSCALL` on unknown calls. There is no live clock/process scheduler, filesystem, PRX resolver, or retail sysmodule implementation.

Architecture references: [IBM SPU ISA](https://arcb.csc.ncsu.edu/~mueller/cluster/ps3/SDK3.0/docs/arch/SPU_ISA_v1.2_27Jan2007_pub.pdf), [GNU assembler opcode identifiers](https://gnu.googlesource.com/binutils-gdb/+/refs/heads/master/include/opcode/spu-insns.h), and [LV2 syscall numbering](https://github.com/RPCS3/rpcs3/blob/master/rpcs3/Emu/Cell/lv2/lv2.cpp). Fixtures and implementation are original.

## CellPad normal-mode report encoder

An embedding host can supply a six-byte physical or synthetic sample to `hb_cell_pad_poll` and receive a 132-byte big-endian [CellPadData](https://github.com/ps3dev/PSL1GHT/blob/master/ppu/include/io/pad.h) record. Its `len` is 8 on first connection or change, and 0 for unchanged samples. The tests verify report bytes, disconnect/reconnect, buffer bounds and change detection. This host-side component is not automatically linked to guest imports or the iOS controller snapshot. Pressure, sensors, vibration, and full `sys_io` are not implemented.
