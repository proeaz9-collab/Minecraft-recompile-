# Compatibility tracker

State is based on observed tests, not planned support. The target title is **not playable, tested or demonstrated**.

| Area | Implemented in this checkpoint | Open work |
|---|---|---|
| PPU AOT | ELF64 BE PPC64 static direct entry or ELFv1 descriptor; offline C11 lowering; addi/addis, add/subf, basic logical ops, comparisons/CR fields, direct and conditional branches with link and CTR, blr, LR/CTR transfer, basic scalar loads/stores and an sc callback | Indexed/update addressing, general indirect branches, XER arithmetic/overflow/reservation state, atomics, FPU/VMX, complete calling convention, PRX/TLS and imports |
| Guest memory | Sparse 32-bit PT_LOAD address space with permission checks and BSS; stack; big-endian 1/2/4/8-byte accesses and bounded instruction execution | Kernel page allocator, shared mappings, physical aliases, end-to-end MMIO, alignment/exception model |
| SPU and LV2 | Tracked separately when integrated; PPU can call a host-supplied explicit service callback | Complete SPU/MFC/scheduling, process, thread, synchronization and module services |
| Native iOS, graphics, audio and input | Portable generated C contains no JIT. Integration status below when verified. | Full RSX commands/shaders, Cell audio/input, iOS device testing |
| Retail Minecraft compatibility | Not verified; no retail files used | No game compatibility claim. All bring-up uses original homebrew and synthetic tests. |

## Checks

1. `python3 -B -m unittest discover -s tests -v`: 14 regression cases cover native host execution, LR/CTR control flow, signed CR conditions, big endian data and BSS, syscall hooks, limits, permissions and malformed inputs.
2. Execute the README example and check `status=0 r3=42`. This is an observable result from translated code, not a canned success value.
3. iPhone installation and real device execution require separate testing and normal Apple signing. No unsigned archive can establish device behavior by itself.
