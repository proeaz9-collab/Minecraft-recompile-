import json
from pathlib import Path
import sys
import tempfile
import unittest

sys.path.insert(0, str(Path(__file__).resolve().parents[1] / "ios"))
from scanout_assets import ELF_PREFIX, PPC64_EXEC, identity, read_guest, verify
from check_scanout_sequence import check


class ScanoutBuildIdentity(unittest.TestCase):
    def test_manifest_rejects_another_elf(self):
        # Minimal header test data only; not a runnable ELF or Simulator evidence.
        data = ELF_PREFIX + bytes(16 - len(ELF_PREFIX)) + PPC64_EXEC + bytes(40)
        with tempfile.TemporaryDirectory() as work:
            root = Path(work)
            elf = root / "test.elf"
            manifest = root / "scanout-manifest.json"
            elf.write_bytes(data)
            want = identity(data)
            manifest.write_text(json.dumps(want), encoding="utf-8")
            self.assertEqual(verify(manifest, elf), want)

            elf.write_bytes(data + b"changed")
            with self.assertRaisesRegex(ValueError, "does not match"):
                verify(manifest, elf)
            elf.write_bytes(b"not-an-elf")
            with self.assertRaisesRegex(ValueError, "PPC64"):
                read_guest(elf)

    def test_simulator_proof_cannot_supply_its_own_build_identity(self):
        with self.assertRaisesRegex(ValueError, "missing verified build identity"):
            check([], 123, "iOS Simulator")
        with self.assertRaisesRegex(ValueError, "expected proofs for flips"):
            check([], 123, "iOS Simulator", "a" * 64)
