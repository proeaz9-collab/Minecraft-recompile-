"""Package only our original homebrew marker palette and input provenance."""
import hashlib
import json
import sys
from pathlib import Path

PALETTE=bytes.fromhex("42 2e 16 ff 71 e6 48 ff 9c 43 fa ff")

def digest(data):
    return hashlib.sha256(data).hexdigest()

def main():
    elf=Path(sys.argv[1]);out=Path(sys.argv[2])
    if not elf.is_file() or elf.stat().st_size>8*1024*1024:
        raise SystemExit("expected the original bounded homebrew ELF")
    data=elf.read_bytes()
    if not data.startswith(b'\x7fELF\x02\x02\x01'):
        raise SystemExit("expected a readable big-endian ELF64")
    (out/'marker.rgb').write_bytes(PALETTE)
    manifest={'profile':'original-psl1ght-marker','input_elf_sha256':digest(data),
              'palette_sha256':digest(PALETTE),'palette_bytes':len(PALETTE)}
    (out/'marker-manifest.json').write_text(json.dumps(manifest,indent=2)+'\n')

if __name__=='__main__':main()
