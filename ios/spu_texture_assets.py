"""Build the original indexed texture pack and verify the iOS preparation inputs."""
import argparse
import hashlib
import json
import struct
from pathlib import Path

PROFILE = "original-psl1ght-spu-indexed-texture"
PPU_ELF = "spu_texture.elf"
WORKER_ELF = "texture_worker.elf"
PACK_FILE = "texture.hbpack"
MANIFEST = "spu-texture-manifest.json"
PACK = (struct.pack(">4sIII", b"TXP1", 2, 20, 44) +
        bytes.fromhex("ac038b11 ff8a1e33 ff298345 ff24517e ff875d22"
                      " 91ac37e2 546b08fa ff1c668c ffb44f40 ff507340 ff472b86 72b055fa"))
# Pin the compiled fixture and the list-stall worker along with the exact pack.
INPUTS = {
    PPU_ELF: (135720, "38de5600ecd2283a2337f0ce2771d3bff14e9b21bde24d1837ca3237b1e81415"),
    WORKER_ELF: (484, "2dffcd740ff41b61bf7782f91c0f53ce3fe5131a0f8e692912d8055f7c179f43"),
    PACK_FILE: (len(PACK), hashlib.sha256(PACK).hexdigest()),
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
        "changed_texels_per_pass": 32, "palette_count": 2,
        "assets": {name: {"bytes": length, "sha256": sha} for name, (length, sha) in
                   INPUTS.items()},
    }


def prepare(source, staging, bundle):
    ppu = load_input(source / PPU_ELF, PPU_ELF)
    worker = load_input(source / WORKER_ELF, WORKER_ELF)
    pack = load_input(source / PACK_FILE, PACK_FILE)
    (staging / PPU_ELF).write_bytes(ppu)
    (bundle / WORKER_ELF).write_bytes(worker)
    (bundle / PACK_FILE).write_bytes(pack)
    (bundle / MANIFEST).write_text(json.dumps(manifest(), indent=2) + "\n", encoding="utf-8")


def require_bundle(ppu, bundle):
    load_input(ppu, PPU_ELF)
    load_input(bundle / WORKER_ELF, WORKER_ELF)
    load_input(bundle / PACK_FILE, PACK_FILE)
    if json.loads((bundle / MANIFEST).read_text(encoding="utf-8")) != manifest():
        raise ValueError("incorrect original SPU texture bundle manifest")


def main():
    p = argparse.ArgumentParser(description=__doc__)
    sub = p.add_subparsers(dest="mode", required=True)
    sub.add_parser("make-pack").add_argument("output", type=Path)
    for mode in ("prepare", "verify"):
        cmd = sub.add_parser(mode)
        cmd.add_argument("source", type=Path)
        if mode == "prepare":
            cmd.add_argument("staging", type=Path)
        cmd.add_argument("bundle", type=Path)
    args = p.parse_args()
    try:
        if args.mode == "make-pack":
            args.output.write_bytes(PACK)
        elif args.mode == "prepare":
            prepare(args.source, args.staging, args.bundle)
        else:
            require_bundle(args.source, args.bundle)
    except (OSError, ValueError) as exc:
        p.exit(2, f"SPU texture assets: {exc}\n")


if __name__ == "__main__":
    main()
