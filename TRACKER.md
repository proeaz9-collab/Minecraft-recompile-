# Compatibility tracker

State is based on observed tests, not planned support. The target title is **not playable, tested or demonstrated**.

| Area | Implemented in this checkpoint | Open work |
|---|---|---|
| PPU AOT | ELF64 BE PPC64 static direct entry or ELFv1 descriptor; offline C11 lowering; addi/addis, add/subf, basic logical ops, comparisons/CR fields, direct and conditional branches with link and CTR, blr, LR/CTR transfer, basic scalar loads/stores and an sc callback | Indexed/update addressing, general indirect branches, XER arithmetic/overflow/reservation state, atomics, FPU/VMX, complete calling convention, PRX/TLS and imports |
| Guest memory | Sparse 32-bit PT_LOAD address space with permission checks and BSS; stack; big-endian 1/2/4/8-byte accesses and bounded instruction execution | Kernel page allocator, shared mappings, physical aliases, end-to-end MMIO, alignment/exception model |
| SPU | Standalone interpreter, 21 operations, 128 vector registers, 256 KiB local store, mailboxes and execution budget | PPU scheduling and loading, MFC/DMA, full ISA |
| LV2 / Cell | PPU syscall adapter for 3 synthetic process/timebase queries; standalone big-endian digital/analog CellPad report encoder | Guest module/PRX imports, threads, synchronization, filesystem; no guest-to-host pad/audio/RSX submission |
| RSX to Metal | Two synthetic RSX methods: set packed clear color and clear a fixed target; native Metal clear and blit demo | Guest FIFO mapping, rendering/shaders, textures, GPU synchronization |
| Audio / touch / gamepad | Native iOS diagnostic touch and GameController marker, AVAudioEngine PCM beep | Guest-driven CellAudio, controller imports and end-to-end device verification |
| Native iOS / IPA | Compiles generated C offline, links native iOS arm64 app; macOS unsigned packaging script and GitHub Actions recipe | Normal signing for physical devices, physical iPhone execution; inspect Actions for actual build results |
| Retail Minecraft compatibility | Not verified; no retail files used | No game compatibility claim. All bring-up uses original homebrew and synthetic tests. |

## Checks

1. `python3 -B -m unittest discover -s tests -v`: 15 regression cases cover native host execution, LR/CTR control flow, signed CR conditions, big endian data and BSS, syscall hooks, limits, permissions and malformed inputs.
2. Execute the README example and check `status=0 r3=42`. This is an observable result from translated code, not a canned success value.
3. iPhone installation and real device execution require separate testing and normal Apple signing. No unsigned archive can establish device behavior by itself.

4. Seven Cell/SPU/LV2/report test groups: `sh runtime/cell/test.sh`.
5. Portable RSX/input/framebuffer/audio suite: `bash ios/test-host.sh`.
6. Native PPU → sc → LV2 dispatch cross-module regression is included with the PPU suite.
