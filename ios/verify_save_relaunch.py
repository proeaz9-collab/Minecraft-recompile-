#!/usr/bin/env python3
"""Check one process's save proof against the exact guest and persisted bytes."""
import argparse
import hashlib
import json
from pathlib import Path
import struct

def verify(proof, state, elf, pid, mode, initial, expected):
    digest=hashlib.sha256(elf.read_bytes()).hexdigest()
    required={"app_pid":pid, "mode":mode, "guest_initial":initial,
              "guest_result":expected,"guest_failure":0,"guest_open":False,
              "slot_exists":bool(expected),"slot_size":16 if expected else 0,
              "identity":{"profile":"homebrew-save-relaunch","elf_sha256":digest}}
    actual=json.loads(proof.read_text())
    if actual != required:
        raise ValueError(f"unexpected fresh-process evidence: {actual}")
    if expected:
        reference=struct.pack(">IIII",0x48534231,expected,0,0xffffffff ^ expected)
        if state.read_bytes() != reference:
            raise ValueError("on-disk record does not match the independent oracle")
    elif state.exists() or state.is_symlink():
        raise ValueError("a read of the empty slot created a backing file")

def main():
    parser=argparse.ArgumentParser(description=__doc__)
    parser.add_argument("proof",type=Path)
    parser.add_argument("state",type=Path)
    parser.add_argument("elf",type=Path)
    parser.add_argument("pid",type=int)
    parser.add_argument("mode",choices=("read","write"))
    parser.add_argument("initial",type=int)
    parser.add_argument("expected",type=int)
    a=parser.parse_args()
    if a.pid<=0 or not 0<=a.initial<=a.expected<=2 or a.expected-a.initial!=(a.mode=="write"):
        parser.error("invalid expected restart transition")
    verify(a.proof,a.state,a.elf,a.pid,a.mode,a.initial,a.expected)

if __name__=="__main__":
    main()
