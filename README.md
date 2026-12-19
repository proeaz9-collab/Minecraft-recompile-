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

The translator discovers direct control flow from the entry, decodes the guest instructions at build time and emits C operations for each reachable PC. A C compiler turns that translation into native code for the chosen host (Apple clang for iOS arm64). A PC switch dispatches between **already translated** operations, not guest opcodes. Changing the ELF requires a rebuild. The host can set a finite execution budget and attach an explicit syscall callback with `ppu_guest_run`. The convenience entry `ppu_demo_run` uses no guest services.

Freestanding direct entries and three-word ELFv1 entry descriptors are accepted. The loader maps sparse PT_LOAD ranges, checks permissions, zero-fills BSS, initializes a one-MiB stack, and refuses dynamic/TLS inputs, overlapping ranges and writable executable segments. Limits: 8 MiB source file, 64 MiB mapped PT_LOAD data, 63 loadable segments, 131072 reachable instructions. A minimal host model, not a complete PS3 process ABI.

## iOS app, SPU and system library tests

- [iOS build and controls](ios/README.md): On macOS with Xcode, run `bash ios/build-ipa.sh`. Set `HB_ELF=/path/to/program.elf` to compile a different supported homebrew. The unsigned device IPA needs normal signing to install. The workflow builds the same app on macOS; see the repository Actions tab for actual run status.
- [Cell runtime](runtime/cell/README.md): `sh runtime/cell/test.sh` exercises the SPU interpreter, three LV2 queries and a CellPad report encoder. The iOS PPU host binds those three LV2 queries. SPU execution, pad import resolution, audio and RSX submission are not driven by guest code.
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
