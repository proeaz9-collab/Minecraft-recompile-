import hashlib
import json
from pathlib import Path
import struct
import tempfile
import unittest

from ios.verify_save_relaunch import verify

class SaveRelaunchEvidence(unittest.TestCase):
    def test_independent_counts(self):
        with tempfile.TemporaryDirectory() as tmp:
            p=Path(tmp)
            elf=p/"guest"; proof=p/"proof.json"; state=p/"state.bin"
            elf.write_bytes(b"independent synthetic identity input")
            identity={"profile":"homebrew-save-relaunch",
                      "elf_sha256":hashlib.sha256(elf.read_bytes()).hexdigest()}
            for pid, mode, before, after in ((100,"read",0,0),(102,"write",0,1),
                    (104,"read",1,1),(108,"write",1,2),(110,"read",2,2)):
                with self.subTest(mode=mode,before=before,after=after):
                    observed={"app_pid":pid,"mode":mode,"guest_initial":before,"guest_result":after,
                              "guest_failure":0,"guest_open":False,"slot_exists":bool(after),
                              "slot_size":16 if after else 0,"identity":identity}
                    proof.write_text(json.dumps(observed))
                    if after:
                        record=struct.pack(">IIII",0x48534231,after,0,0xffffffff ^ after)
                        state.write_bytes(record)
                    verify(proof,state,elf,pid,mode,before,after)
                    with self.assertRaisesRegex(ValueError,"fresh-process"):
                        verify(proof,state,elf,pid+1,mode,before,after)
                    if after:
                        state.write_bytes(record[:-1]+bytes([record[-1]^1]))
                        with self.assertRaisesRegex(ValueError,"on-disk"):
                            verify(proof,state,elf,pid,mode,before,after)
                        state.write_bytes(record)
                    else:
                        state.touch()
                        with self.assertRaisesRegex(ValueError,"empty slot"):
                            verify(proof,state,elf,pid,mode,before,after)
                        state.unlink()
                    other=p/"other";other.write_bytes(b"not the approved original guest")
                    with self.assertRaisesRegex(ValueError,"fresh-process"):
                        verify(proof,state,other,pid,mode,before,after)
