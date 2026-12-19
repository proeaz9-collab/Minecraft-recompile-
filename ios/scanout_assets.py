"""Stage the original PSL1GHT scanout ELF and record the AOT build input."""
import argparse
import hashlib
import json
from pathlib import Path

PROFILE = "original-psl1ght-gcm-scanout"
MANIFEST = "scanout-manifest.json"
ELF_PREFIX = bytes.fromhex("7f454c46020201")
PPC64_EXEC = bytes.fromhex("0002001500000001")
MAX_BYTES = 4 * 1024 * 1024


def read_guest(path):
    with path.open("rb") as source:
        data = source.read(MAX_BYTES + 1)
    if not 64 <= len(data) <= MAX_BYTES or not data.startswith(ELF_PREFIX) or data[16:24] != PPC64_EXEC:
        raise ValueError("expected the original big-endian executable PPC64 scanout ELF")
    return data


def identity(data):
    return {"profile": PROFILE, "guest_sha256": hashlib.sha256(data).hexdigest(),
            "guest_bytes": len(data), "frame_count": 8, "frame_width": 16, "frame_height": 9}


def verify(path, elf):
    expected = identity(read_guest(elf))
    if json.loads(path.read_text(encoding="utf-8")) != expected:
        raise ValueError("scanout build manifest does not match the supplied ELF")
    return expected


def main():
    p = argparse.ArgumentParser(description=__doc__)
    sub = p.add_subparsers(dest="mode", required=True)
    prep = sub.add_parser("prepare")
    prep.add_argument("elf", type=Path)
    prep.add_argument("staging", type=Path)
    prep.add_argument("app", type=Path)
    check = sub.add_parser("verify")
    check.add_argument("manifest", type=Path)
    check.add_argument("elf", type=Path)
    a = p.parse_args()
    try:
        if a.mode == "prepare":
            data = read_guest(a.elf)
            (a.staging / "scanout.elf").write_bytes(data)
            (a.app / MANIFEST).write_text(json.dumps(identity(data), indent=2) + "\n", encoding="utf-8")
        else:
            verify(a.manifest, a.elf)
    except (OSError, ValueError) as exc:
        p.exit(2, f"GCM scanout: {exc}\n")


if __name__ == "__main__":
    main()
