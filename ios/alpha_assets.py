"""Gate the original positive alpha-cutout fixture for the native iOS profile."""
import argparse
import hashlib
import json
from pathlib import Path

PROFILE = "original-psl1ght-gcm-alpha"
MANIFEST = "alpha-manifest.json"
SIZE = 134440
SHA256 = "5d9a13b6e01fdfddbb1e95f72fa7d4f42a801110295ae9c01b43aacd15a639da"


def original(path):
    with path.open("rb") as source:
        data = source.read(SIZE + 1)
    if len(data) != SIZE or hashlib.sha256(data).hexdigest() != SHA256:
        raise ValueError("expected the verified original nine-frame alpha ELF")
    return data


def manifest():
    return {"profile": PROFILE, "guest_sha256": SHA256, "guest_bytes": SIZE,
            "frame_count": 9, "frame_width": 16, "frame_height": 9,
            "execution": "ahead-of-time translated C",
            "preview": "opaque RGB; raw ARGB captured separately"}


def main():
    p = argparse.ArgumentParser(description=__doc__)
    sub = p.add_subparsers(dest="mode", required=True)
    prep = sub.add_parser("prepare")
    prep.add_argument("elf", type=Path)
    prep.add_argument("staging", type=Path)
    prep.add_argument("app", type=Path)
    sub.add_parser("verify-manifest").add_argument("path", type=Path)
    a = p.parse_args()
    try:
        if a.mode == "prepare":
            data = original(a.elf)
            (a.staging / "alpha.elf").write_bytes(data)
            (a.app / MANIFEST).write_text(json.dumps(manifest(), indent=2) + "\n", encoding="utf-8")
        elif json.loads(a.path.read_text(encoding="utf-8")) != manifest():
            raise ValueError("manifest is not the original alpha-cutout profile")
    except (OSError, ValueError) as exc:
        p.exit(2, f"GCM alpha assets: {exc}\n")


if __name__ == "__main__":
    main()
