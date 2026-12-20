"""Prepare and validate the specific original pad/PCM/scanout fixture."""
import argparse
import hashlib
import json
from pathlib import Path

PROFILE = "original-psl1ght-pad-av"
MANIFEST = "pad-av-manifest.json"
ELF_BYTES = 135840
ELF_SHA = "87874d0cec82effb6622cb025a20d451e910c330fbb00ce62e46a77109eb2fee"
EXPECTED = {"profile": PROFILE, "guest_sha256": ELF_SHA, "guest_bytes": ELF_BYTES,
            "frame_count": 10, "frame_width": 16, "frame_height": 9,
            "sample_rate": 48000, "pcm_frames": 256, "channels": 2}


def source(elf):
    with elf.open("rb") as stream:
        data = stream.read(ELF_BYTES + 1)
    if len(data) != ELF_BYTES or hashlib.sha256(data).hexdigest() != ELF_SHA:
        raise ValueError("not the byte-exact original, pinned pad A/V ELF")
    return data


def main():
    p = argparse.ArgumentParser(description=__doc__)
    cmd = p.add_subparsers(dest="mode", required=True)
    stage = cmd.add_parser("prepare")
    stage.add_argument("elf", type=Path)
    stage.add_argument("staging", type=Path)
    stage.add_argument("bundle", type=Path)
    check = cmd.add_parser("verify")
    check.add_argument("elf", type=Path)
    check.add_argument("manifest", type=Path)
    a = p.parse_args()
    try:
        data = source(a.elf)
        if a.mode == "prepare":
            (a.staging / "pad_av.elf").write_bytes(data)
            (a.bundle / MANIFEST).write_text(json.dumps(EXPECTED, indent=2)+"\n", encoding="utf-8")
        elif json.loads(a.manifest.read_text(encoding="utf-8")) != EXPECTED:
            raise ValueError("installed manifest differs from the original fixture")
    except (OSError, ValueError) as exc:
        p.exit(2, f"Pad A/V identity: {exc}\n")


if __name__ == "__main__":
    main()
