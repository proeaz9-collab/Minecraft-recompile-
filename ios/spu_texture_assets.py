"""Package exactly the two original SPU texture fixture ELFs verified on Linux."""
import argparse
import hashlib
import json
from pathlib import Path

PROFILE = "original-psl1ght-spu-list-stall-texture"
PPU_ELF = "spu_texture.elf"
WORKER_ELF = "texture_worker.elf"
PALETTE_FILE = "texture.argb"
MANIFEST = "spu-texture-manifest.json"
PALETTE = bytes.fromhex("ff8a1e33 ff298345 ff24517e ff875d22")
# The unchanged original PPU program and the list-stall worker. Verify both.
INPUTS = {
    PPU_ELF: (135568, "090c72222879d986adde837ced220d4936b45c388744c239e0d05901ec31530e"),
    WORKER_ELF: (484, "2dffcd740ff41b61bf7782f91c0f53ce3fe5131a0f8e692912d8055f7c179f43"),
}


def digest(data):
    return hashlib.sha256(data).hexdigest()


def load_input(path, name):
    length, sha = INPUTS[name]
    if not path.is_file() or path.stat().st_size != length:
        raise ValueError(f"{name}: expected the verified original {length}-byte fixture")
    with path.open("rb") as source:
        data = source.read(length + 1)
    if len(data) != length or digest(data) != sha:
        raise ValueError(f"{name}: content differs from the verified original fixture")
    return data


def manifest():
    return {
        "profile": PROFILE, "frame_count": 3, "frame_width": 16, "frame_height": 9,
        "changed_texels_per_pass": 32,
        "assets": {name: {"bytes": length, "sha256": sha} for name, (length, sha) in
                   {**INPUTS, PALETTE_FILE: (len(PALETTE), digest(PALETTE))}.items()},
    }


def prepare(source, staging, bundle):
    ppu = load_input(source / PPU_ELF, PPU_ELF)
    worker = load_input(source / WORKER_ELF, WORKER_ELF)
    (staging / PPU_ELF).write_bytes(ppu)
    (bundle / WORKER_ELF).write_bytes(worker)
    (bundle / PALETTE_FILE).write_bytes(PALETTE)
    (bundle / MANIFEST).write_text(json.dumps(manifest(), indent=2) + "\n", encoding="utf-8")


def require_bundle(ppu, bundle):
    load_input(ppu, PPU_ELF)
    load_input(bundle / WORKER_ELF, WORKER_ELF)
    with (bundle / PALETTE_FILE).open("rb") as f:
        if f.read(len(PALETTE) + 1) != PALETTE:
            raise ValueError("incorrect original palette")
    if json.loads((bundle / MANIFEST).read_text(encoding="utf-8")) != manifest():
        raise ValueError("incorrect original SPU texture bundle manifest")


def main():
    p = argparse.ArgumentParser(description=__doc__)
    sub = p.add_subparsers(dest="mode", required=True)
    for mode in ("prepare", "verify"):
        cmd = sub.add_parser(mode)
        cmd.add_argument("source", type=Path)
        if mode == "prepare":
            cmd.add_argument("staging", type=Path)
        cmd.add_argument("bundle", type=Path)
    args = p.parse_args()
    try:
        if args.mode == "prepare":
            prepare(args.source, args.staging, args.bundle)
        else:
            require_bundle(args.source, args.bundle)
    except (OSError, ValueError) as exc:
        p.exit(2, f"SPU texture assets: {exc}\n")


if __name__ == "__main__":
    main()
